//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <asio/io_context.hpp>
#include <asio/ip/address_v4.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/post.hpp>
#include <asio/steady_timer.hpp>
#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/ControlServer.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Control/Internal/Connection.h>
#include <Oxygen/Control/Internal/DiscoveryFile.h>
#include <Oxygen/Control/Internal/JsonRpc.h>
#include <Oxygen/Control/Internal/ParamsReader.h>
#include <Oxygen/Control/Internal/Session.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/ParkingLot.h>
#include <Oxygen/OxCo/asio.h>

namespace oxygen::control {

using asio::ip::tcp;
using internal::Connection;
using internal::Session;
namespace rpc = internal::rpc;
using nlohmann::json;

namespace {

  constexpr std::size_t kTokenBytes = 32U;
  constexpr std::size_t kMaxConnections = 8U;

  auto MakeToken() -> std::string
  {
    auto device = std::random_device {};
    auto token = std::string {};
    token.reserve(kTokenBytes * 2U);
    for (std::size_t i = 0; i < kTokenBytes; ++i) {
      token += fmt::format("{:02x}", device() & 0xFFU);
    }
    return token;
  }

  //! What a client says about itself in its first message.
  struct Hello {
    json id;
    std::string client;
    bool claims_ownership { false };
    rpc::AnswerFormat format { rpc::AnswerFormat::kText };
  };

  //! Reads the first message, or the reply that refuses it.
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters) - a line, a token
  auto ReadHello(const std::string& line, const std::string& token)
    -> Result<Hello, json>
  {
    const auto refuse = [](const json& id) -> json {
      return rpc::Fail(id, rpc::Error::kInvalidRequest,
        "the first message must be rpc.hello with the token from the "
        "discovery file");
    };
    const auto request = rpc::Parse(line);
    if (!request) {
      return Err(refuse(request.error().id));
    }
    auto params = internal::ParamsReader(request->params);
    auto hello = Hello {
      .id = request->id,
      .client = params.Text("client", "client"),
      .claims_ownership = params.Flag("owner"),
      .format = params.Flag("json") ? rpc::AnswerFormat::kJson
                                    : rpc::AnswerFormat::kText,
    };
    const auto shown = params.Text("token", {});
    if (request->method != "rpc.hello" || !params.Errors().empty()
      || shown != token) {
      return Err(refuse(request->id));
    }
    return Ok(std::move(hello));
  }

} // namespace

//! Who may come in, and when the server ends.
struct ControlServer::Impl {
  Impl(const Session::Services& in_services, asio::io_context& in_io,
    ControlServerConfig in_config)
    : services(in_services)
    , io(in_io)
    , config(std::move(in_config))
    , acceptor(in_io)
    , token(MakeToken())
  {
  }

  auto Listen() -> void;
  auto PublishDiscoveryFile() -> void;
  auto FollowEvents() -> void;

  auto AcceptLoop() -> co::Co<>;
  auto RefuseConnection(std::shared_ptr<Connection> connection) -> co::Co<>;
  auto Serve(std::shared_ptr<Connection> connection) -> co::Co<>;
  //! Reads the hello and says what it finds here; null when it was refused.
  auto Welcome(std::shared_ptr<Connection> connection)
    -> co::Co<std::shared_ptr<Session>>;
  //! Starts a task for each request, until the client leaves.
  auto ReadRequests(std::shared_ptr<Session> session) -> co::Co<>;
  auto PushEvents(std::shared_ptr<Session> session) -> co::Co<>;
  auto RefuseLongLine(Connection& connection) -> co::Co<>;
  auto Leave(Session& session) -> void;

  auto OwnerGrace() -> co::Co<>;
  auto PostQuit(commands::CommandContext context) const -> void;
  auto DrainSessions() const -> co::Co<>;

  Session::Services services;
  asio::io_context& io;
  ControlServerConfig config;
  co::Nursery* nursery { nullptr };
  tcp::acceptor acceptor;
  std::string token;
  uint16_t port { 0U };
  internal::DiscoveryFile discovery_file;
  //! Wakes the tasks that send events, on the engine thread.
  co::ParkingLot events_ready;
  std::atomic_bool wake_pending { false };
  std::size_t connections { 0U };
  std::vector<std::shared_ptr<Session>> sessions;
  //! The session of the owner, while it is connected.
  observer_ptr<const Session> owner;
};

ControlServer::ControlServer(const observer_ptr<IAsyncEngine> engine,
  const observer_ptr<CommandDispatcher> dispatcher,
  const observer_ptr<EventLog> events, asio::io_context& io,
  ControlServerConfig config)
  : impl_(std::make_unique<Impl>(
      Session::Services {
        .engine = engine,
        .dispatcher = dispatcher,
        .events = events,
      },
      io, std::move(config)))
{
  CHECK_NOTNULL_F(engine);
  CHECK_NOTNULL_F(dispatcher);
  CHECK_NOTNULL_F(events);
}

ControlServer::~ControlServer()
{
  impl_->services.events->SetPublishedHandler({});
  impl_->services.events->StopLogCapture();
}

auto ControlServer::ActivateAsync(co::TaskStarted<> started) -> co::Co<>
{
  return OpenNursery(impl_->nursery, std::move(started));
}

auto ControlServer::Run() -> void
{
  CHECK_NOTNULL_F(
    impl_->nursery, "activate the control server before running it");
  impl_->Listen();
  impl_->PublishDiscoveryFile();
  impl_->FollowEvents();
  impl_->nursery->Start(&Impl::AcceptLoop, impl_.get());
  if (impl_->config.exit_when_owner_leaves) {
    impl_->nursery->Start(&Impl::OwnerGrace, impl_.get());
  }
}

auto ControlServer::Stop() -> void
{
  if (impl_->nursery != nullptr) {
    impl_->nursery->Cancel();
  }
}

auto ControlServer::IsRunning() const -> bool
{
  return impl_->nursery != nullptr;
}

auto ControlServer::Port() const noexcept -> uint16_t { return impl_->port; }

auto ControlServer::DiscoveryFile() const -> const std::filesystem::path&
{
  return impl_->discovery_file.Path();
}

auto ControlServer::FlushAsync() -> co::Co<>
{
  auto timer = asio::steady_timer(impl_->io, kFlushTimeout);
  static_cast<void>(co_await co::AnyOf(
    impl_->DrainSessions(), timer.async_wait(co::asio_nothrow_awaitable)));
}

auto ControlServer::Impl::Listen() -> void
{
  const auto endpoint
    = tcp::endpoint(asio::ip::address_v4::loopback(), config.port);
  acceptor.open(endpoint.protocol());
  acceptor.set_option(tcp::acceptor::reuse_address(false));
  acceptor.bind(endpoint);
  acceptor.listen();
  port = acceptor.local_endpoint().port();
}

auto ControlServer::Impl::PublishDiscoveryFile() -> void
{
  const auto& path_finder = services.engine->GetPathFinder();
  discovery_file.Publish(path_finder.ControlFolder(),
    {
      .application = config.application,
      .name = config.name,
      .workspace = path_finder.Workspace().Root(),
      .port = port,
      .token = token,
    });
  LOG_F(INFO, "control server listening on 127.0.0.1:{} ({})", port,
    discovery_file.Path().string());
}

auto ControlServer::Impl::FollowEvents() -> void
{
  // Events are published from any thread; sending them happens on the engine
  // thread, from the I/O context the host loop polls.
  services.events->SetPublishedHandler([this] -> void {
    if (!wake_pending.exchange(true)) {
      asio::post(io, [this] -> void {
        wake_pending.store(false);
        events_ready.UnParkAll();
      });
    }
  });
  services.events->StartLogCapture();
}

auto ControlServer::Impl::AcceptLoop() -> co::Co<>
{
  for (;;) {
    auto connection = std::make_shared<Connection>(io);
    const auto error = co_await acceptor.async_accept(
      connection->Socket(), co::asio_nothrow_awaitable);
    if (co::IsOperationAborted(error) || !acceptor.is_open()) {
      // Stopping aborts the pending accept; a closed acceptor would fail every
      // further accept at once.
      DLOG_F(1, "control server: stopped accepting connections");
      co_return;
    }
    if (error) {
      LOG_F(WARNING, "control server: accept failed: {}", error.message());
      continue;
    }
    if (connections >= kMaxConnections) {
      LOG_F(WARNING, "control server: refused a connection; {} are open",
        connections);
      nursery->Start(&Impl::RefuseConnection, this, std::move(connection));
      continue;
    }
    nursery->Start(&Impl::Serve, this, std::move(connection));
  }
}

auto ControlServer::Impl::RefuseConnection(
  std::shared_ptr<Connection> connection) -> co::Co<>
{
  const auto refusal = rpc::Fail(nullptr, rpc::Error::kCommandFailed,
    fmt::format("too many connections (at most {})", kMaxConnections));
  static_cast<void>(co_await co::AnyOf(
    connection->SendLast(refusal, kFlushTimeout), connection->WriteLoop()));
  connection->Close();
}

auto ControlServer::Impl::Serve(std::shared_ptr<Connection> connection)
  -> co::Co<>
{
  ++connections;
  auto session = std::shared_ptr<Session> {};
  // Also when the server stops: a session in the list keeps its socket open.
  const auto forget = ScopeGuard([this, &session] noexcept -> void {
    --connections;
    std::erase(sessions, session);
  });
  OXCO_WITH_NURSERY(n)
  {
    n.Start(&Connection::WriteLoop, connection.get());
    session = co_await Welcome(connection);
    if (session) {
      sessions.push_back(session);
      n.Start(&Impl::PushEvents, this, session);
      co_await ReadRequests(session);
    }
    co_return co::kCancel;
  };
  connection->Close();
  if (session) {
    Leave(*session);
  }
}

auto ControlServer::Impl::Welcome(std::shared_ptr<Connection> connection)
  -> co::Co<std::shared_ptr<Session>>
{
  // Nothing else is read before the hello.
  const auto line = co_await connection->ReadLine();
  if (!line) {
    if (line.error() == Connection::ReadProblem::kTooLong) {
      co_await RefuseLongLine(*connection);
    }
    co_return nullptr;
  }
  auto hello = ReadHello(*line, token);
  if (!hello) {
    co_await connection->SendLast(hello.error(), kFlushTimeout);
    co_return nullptr;
  }
  auto session = std::make_shared<Session>(
    services, connection, hello->client, hello->format);
  const auto is_owner = hello->claims_ownership && owner == nullptr;
  if (is_owner) {
    owner = observer_ptr<const Session> { session.get() };
  }
  connection->Send(rpc::Reply(hello->id,
    {
      { "protocol", internal::kProtocolVersion },
      { "application", config.application },
      { "name", config.name },
      { "pid", internal::DiscoveryFile::ProcessId() },
      { "owner", is_owner },
      { "event_seq", services.events->LatestSeq().get() },
    }));
  LOG_F(INFO, "control server: '{}' connected{}", session->Client(),
    is_owner ? " as owner" : "");
  co_return session;
}

auto ControlServer::Impl::ReadRequests(std::shared_ptr<Session> session)
  -> co::Co<>
{
  // The task holds the session: a client that leaves abandons the answer, and
  // not the command.
  const auto answer
    = [](std::shared_ptr<Session> asked, std::string line) -> co::Co<> {
    co_await asked->Answer(std::move(line));
  };
  for (;;) {
    auto line = co_await session->GetConnection().ReadLine();
    if (!line) {
      if (line.error() == Connection::ReadProblem::kTooLong) {
        co_await RefuseLongLine(session->GetConnection());
      }
      co_return;
    }
    nursery->Start(answer, session, std::move(line).value());
  }
}

auto ControlServer::Impl::RefuseLongLine(Connection& connection) -> co::Co<>
{
  LOG_F(WARNING, "control server: refused a request of over {} bytes",
    Connection::kMaxLineBytes);
  co_await connection.SendLast(
    rpc::Fail(nullptr, rpc::Error::kInvalidRequest,
      fmt::format("a request has at most {} bytes", Connection::kMaxLineBytes)),
    kFlushTimeout);
}

auto ControlServer::Impl::PushEvents(std::shared_ptr<Session> session)
  -> co::Co<>
{
  for (;;) {
    co_await events_ready.Park();
    session->PushEvents();
  }
}

auto ControlServer::Impl::Leave(Session& session) -> void
{
  session.End();
  LOG_F(INFO, "control server: '{}' disconnected", session.Client());
  if (owner.get() != &session) {
    return;
  }
  owner = nullptr;
  if (config.exit_when_owner_leaves) {
    LOG_F(INFO, "control server: the owner left; quitting");
    PostQuit({
      .source = commands::CommandSource::kRemote,
      .client = session.Client(),
    });
  }
}

auto ControlServer::Impl::OwnerGrace() -> co::Co<>
{
  auto timer = asio::steady_timer(io, config.owner_grace);
  static_cast<void>(co_await timer.async_wait(co::asio_nothrow_awaitable));
  if (owner == nullptr) {
    LOG_F(WARNING, "control server: no owner connected within {} ms; quitting",
      config.owner_grace.count());
    PostQuit({ .source = commands::CommandSource::kAutomation });
  }
}

//! Quits through the dispatcher, like the window's close button.
auto ControlServer::Impl::PostQuit(commands::CommandContext context) const
  -> void
{
  auto quit
    = services.engine->GetCommands().BindJson("ngin.quit", json::object());
  if (!quit) {
    LOG_F(ERROR, "control server: cannot post ngin.quit ({}); stopping",
      quit.error().error);
    services.engine->Stop();
    return;
  }
  static_cast<void>(
    services.dispatcher->Post(std::move(quit).value(), std::move(context)));
}

auto ControlServer::Impl::DrainSessions() const -> co::Co<>
{
  // A session that ends meanwhile leaves the list; the copy keeps the iteration
  // valid.
  const auto open = sessions;
  for (const auto& session : open) {
    session->PushEvents();
    co_await session->GetConnection().Drain();
  }
}

} // namespace oxygen::control
