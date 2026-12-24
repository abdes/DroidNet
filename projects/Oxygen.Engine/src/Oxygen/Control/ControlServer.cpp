//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <memory>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include <asio/buffer.hpp>
#include <asio/io_context.hpp>
#include <asio/ip/address_v4.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/post.hpp>
#include <asio/read_until.hpp>
#include <asio/steady_timer.hpp>
#include <asio/write.hpp>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#ifdef _WIN32
#  include <process.h>
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h> // IWYU pragma: keep
#else
#  include <cerrno>
#  include <csignal>

#  include <unistd.h>
#endif

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/ControlServer.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/ParkingLot.h>
#include <Oxygen/OxCo/asio.h>
#include <Oxygen/Serio/AtomicFile.h>

namespace oxygen::control {

namespace {

  using asio::ip::tcp;
  using nlohmann::json;

  //! Close a socket that is done with; a failure leaves nothing to do.
  auto CloseSocket(tcp::socket& socket) -> void
  {
    auto error = std::error_code {};
    if (socket.close(error)) {
      DLOG_F(1, "control server: closing a socket failed: {}", error.message());
    }
  }

  constexpr int kProtocolVersion = 1;
  constexpr auto kMaxLineBytes = std::size_t { 1024U } * 1024U;
  constexpr auto kOwnerGrace = std::chrono::seconds(10);
  constexpr std::size_t kTokenBytes = 32U;
  constexpr std::size_t kMaxEventsPerRequest = 1000U;
  constexpr std::size_t kMaxConnections = 8U;

  // JSON-RPC 2.0 error codes, and the server's own for command outcomes.
  constexpr int kParseError = -32700;
  constexpr int kInvalidRequest = -32600;
  constexpr int kMethodNotFound = -32601;
  constexpr int kInvalidParams = -32602;
  constexpr int kCommandError = -32000;
  constexpr int kCommandDisabled = -32001;
  constexpr int kCommandDenied = -32002;
  constexpr int kCommandCancelled = -32003;

  auto ProcessId() -> std::int64_t
  {
#ifdef _WIN32
    return _getpid();
#else
    return getpid();
#endif
  }

  //! True while process `pid` exists.
  auto IsProcessRunning(const std::int64_t pid) -> bool
  {
#ifdef _WIN32
    auto* const process
      = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (process == nullptr) {
      // Access denied still means the process exists.
      return GetLastError() == ERROR_ACCESS_DENIED;
    }
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
#else
    return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
#endif
  }

  //! Removes the discovery files of processes that no longer run; a killed
  //! application never deletes its own.
  auto RemoveStaleDiscoveryFiles(const std::filesystem::path& folder) -> void
  {
    auto error = std::error_code {};
    for (const auto& entry :
      std::filesystem::directory_iterator(folder, error)) {
      const auto& path = entry.path();
      if (path.extension() != ".json") {
        continue;
      }
      auto pid = std::int64_t { 0 };
      try {
        pid = std::stoll(path.stem().string());
      } catch (const std::exception&) {
        continue;
      }
      if (pid != ProcessId() && !IsProcessRunning(pid)) {
        auto removed = std::error_code {};
        if (std::filesystem::remove(path, removed)) {
          LOG_F(INFO, "control server: removed the stale discovery file '{}'",
            path.string());
        }
      }
    }
  }

  //! Current UTC time as ISO 8601.
  auto UtcNow() -> std::string
  {
    return fmt::format("{:%Y-%m-%dT%H:%M:%SZ}",
      std::chrono::floor<std::chrono::seconds>(
        std::chrono::system_clock::now()));
  }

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

  //! `%LOCALAPPDATA%/Oxygen/control` on Windows, else under XDG_RUNTIME_DIR
  //! or the temporary directory.
  auto DiscoveryFolder() -> std::filesystem::path
  {
    auto root = std::string {};
#ifdef _WIN32
    char* value = nullptr;
    std::size_t length = 0U;
    // NOLINTNEXTLINE(misc-include-cleaner) - MSVC declares it in <cstdlib>
    if (_dupenv_s(&value, &length, "LOCALAPPDATA") == 0 && value != nullptr) {
      root = value;
    }
    std::free(value); // NOLINT(*-no-malloc,*-owning-memory) - _dupenv_s owns it
#else
    // NOLINTNEXTLINE(concurrency-mt-unsafe) - read once at startup
    if (const auto* const value = std::getenv("XDG_RUNTIME_DIR")) {
      root = value;
    }
#endif
    const auto base = root.empty() ? std::filesystem::temp_directory_path()
                                   : std::filesystem::path(root);
    return base / "Oxygen" / "control";
  }

  auto ErrorCodeFor(const commands::ExecutionStatus status) -> int
  {
    switch (status) {
    case commands::ExecutionStatus::kNotFound:
      return kMethodNotFound;
    case commands::ExecutionStatus::kInvalidArguments:
      return kInvalidParams;
    case commands::ExecutionStatus::kDisabled:
      return kCommandDisabled;
    case commands::ExecutionStatus::kDenied:
      return kCommandDenied;
    case commands::ExecutionStatus::kCancelled:
      return kCommandCancelled;
    case commands::ExecutionStatus::kOk:
    case commands::ExecutionStatus::kError:
    case commands::ExecutionStatus::kPending:
      break;
    }
    return kCommandError;
  }

  auto Reply(const json& id, json result) -> json
  {
    return {
      { "jsonrpc", "2.0" },
      { "id", id },
      { "result", std::move(result) },
    };
  }

  auto ErrorReply(const json& id, const int code, std::string message,
    json data = nullptr) -> json
  {
    auto error = json { { "code", code }, { "message", std::move(message) } };
    if (!data.is_null()) {
      error["data"] = std::move(data);
    }
    return {
      { "jsonrpc", "2.0" },
      { "id", id },
      { "error", std::move(error) },
    };
  }

  auto Dump(const json& message) -> std::string
  {
    return message.dump(-1, ' ', false, json::error_handler_t::replace);
  }

  auto EventJson(const ControlEvent& event) -> json
  {
    return {
      { "seq", event.seq },
      { "frame", event.frame },
      { "topic", event.topic },
      { "data", event.data },
    };
  }

  //! How deep a message may nest. JSON values are copied, written and
  //! destroyed recursively, so an endless nesting would exhaust the stack.
  constexpr std::size_t kMaxNesting = 64U;

  //! Whether no array or object in `text` lies deeper than `kMaxNesting`.
  auto IsNestingAllowed(const std::string_view text) -> bool
  {
    auto depth = std::size_t { 0U };
    bool in_string = false;
    bool escaped = false;
    for (const char c : text) {
      if (in_string) {
        if (escaped) {
          escaped = false;
        } else if (c == '\\') {
          escaped = true;
        } else if (c == '"') {
          in_string = false;
        }
      } else if (c == '"') {
        in_string = true;
      } else if (c == '[' || c == '{') {
        if (++depth > kMaxNesting) {
          return false;
        }
      } else if ((c == ']' || c == '}') && depth > 0U) {
        --depth;
      }
    }
    return true;
  }

  //! The message on a line, discarded when it is not valid JSON or nests too
  //! deep.
  auto ParseMessage(const std::string_view line) -> json
  {
    if (!IsNestingAllowed(line)) {
      return { json::value_t::discarded };
    }
    return json::parse(line, nullptr, false);
  }

  //! JSON-RPC allows a string, a number or null as the id of a request.
  auto IsRequestId(const json& id) -> bool
  {
    return id.is_string() || id.is_number() || id.is_null();
  }

  //! The id to reply to; null when the message has none that is valid.
  auto IdOf(const json& message) -> json
  {
    if (message.is_object()) {
      if (const auto it = message.find("id");
        it != message.end() && IsRequestId(*it)) {
        return *it;
      }
    }
    return nullptr;
  }

  //! Whether the message is a JSON-RPC 2.0 request.
  auto IsRequest(const json& message) -> bool
  {
    if (!message.is_object()) {
      return false;
    }
    const auto version = message.find("jsonrpc");
    const auto method = message.find("method");
    const auto id = message.find("id");
    return version != message.end() && *version == "2.0"
      && method != message.end() && method->is_string()
      && (id == message.end() || IsRequestId(*id));
  }

  //! Reads the members of a request's parameters, and collects what is wrong
  //! with them.
  class ParamsReader {
  public:
    explicit ParamsReader(const json& params)
      : params_(params.is_object() ? params : json::object())
    {
      if (!params.is_object() && !params.is_null()) {
        errors_.emplace_back("the parameters must be an object");
      }
    }

    auto Text(const std::string_view name, std::string fallback) -> std::string
    {
      const auto it = params_.find(name);
      if (it == params_.end()) {
        return fallback;
      }
      if (!it->is_string()) {
        errors_.push_back(fmt::format("{}: expected a string", name));
        return fallback;
      }
      return it->get<std::string>();
    }

    auto Flag(const std::string_view name) -> bool
    {
      const auto it = params_.find(name);
      if (it == params_.end()) {
        return false;
      }
      if (!it->is_boolean()) {
        errors_.push_back(fmt::format("{}: expected a boolean", name));
        return false;
      }
      return it->get<bool>();
    }

    auto Count(const std::string_view name, const uint64_t fallback) -> uint64_t
    {
      const auto it = params_.find(name);
      if (it == params_.end()) {
        return fallback;
      }
      if (!it->is_number_unsigned()) {
        errors_.push_back(
          fmt::format("{}: expected a whole number, not negative", name));
        return fallback;
      }
      return it->get<uint64_t>();
    }

    auto Topics() -> std::vector<std::string>
    {
      auto topics = std::vector<std::string> {};
      const auto it = params_.find("topics");
      if (it == params_.end()) {
        return topics;
      }
      const bool valid = it->is_array()
        && std::ranges::all_of(
          *it, [](const json& topic) -> bool { return topic.is_string(); });
      if (!valid) {
        errors_.emplace_back("topics: expected an array of strings");
        return topics;
      }
      for (const auto& topic : *it) {
        topics.push_back(topic.get<std::string>());
      }
      return topics;
    }

    //! The id of another request, written as it is stored.
    auto RequestId() -> std::string
    {
      const auto it = params_.find("id");
      if (it == params_.end()) {
        return {};
      }
      if (!IsRequestId(*it)) {
        errors_.emplace_back("id: expected a string or a number");
        return {};
      }
      return Dump(*it);
    }

    //! What was wrong with the values read so far.
    [[nodiscard]] auto Errors() const noexcept
      -> const std::vector<std::string>&
    {
      return errors_;
    }

  private:
    json params_;
    std::vector<std::string> errors_;
  };

  auto InvalidParamsReply(const json& id, const std::string_view method,
    const std::vector<std::string>& errors) -> json
  {
    return ErrorReply(id, kInvalidParams,
      fmt::format("{}: {}", method, fmt::join(errors, "; ")),
      { { "errors", errors } });
  }

  auto ResultReply(const json& id, const commands::CommandResult& result)
    -> json
  {
    if (result.status == commands::ExecutionStatus::kOk) {
      return Reply(
        id, { { "output", result.output }, { "data", result.data } });
    }
    auto data = json::object();
    if (result.data.is_object()) {
      data = result.data;
    } else if (!result.data.is_null()) {
      data["details"] = result.data;
    }
    data["status"] = commands::to_string(result.status);
    data["output"] = result.output;
    return ErrorReply(
      id, ErrorCodeFor(result.status), result.error, std::move(data));
  }

} // namespace

struct ControlServer::Impl {
  Impl(observer_ptr<IAsyncEngine> in_engine,
    observer_ptr<CommandDispatcher> in_dispatcher,
    observer_ptr<EventLog> in_events, asio::io_context& in_io,
    ControlServerConfig in_config)
    : engine(in_engine)
    , dispatcher(in_dispatcher)
    , events(in_events)
    , io(in_io)
    , config(std::move(in_config))
    , acceptor(in_io)
    , token(MakeToken())
  {
  }

  observer_ptr<IAsyncEngine> engine;
  observer_ptr<CommandDispatcher> dispatcher;
  observer_ptr<EventLog> events;
  asio::io_context& io;
  //! Wakes connections' event pushers on the engine thread.
  co::ParkingLot events_ready;
  std::atomic_bool wake_pending { false };
  ControlServerConfig config;
  tcp::acceptor acceptor;
  std::string token;
  std::filesystem::path discovery_file;
  uint16_t port { 0U };
  std::size_t connections { 0U };
  //! The connections being served, for `FlushAsync`.
  std::vector<std::weak_ptr<Connection>> live;
  bool owner_connected { false };

  //! Quits through the dispatcher, like the window's close button.
  auto PostQuit(commands::CommandContext context) const -> void
  {
    auto quit = engine->GetCommands().BindJson("ngin.quit", json::object());
    if (!quit) {
      LOG_F(ERROR, "control server: cannot post ngin.quit ({}); stopping",
        quit.error().error);
      engine->Stop();
      return;
    }
    static_cast<void>(
      dispatcher->Post(std::move(quit).value(), std::move(context)));
  }
};

struct ControlServer::Connection {
  explicit Connection(asio::io_context& io)
    : socket(io)
  {
  }

  tcp::socket socket;
  std::deque<std::string> outbox;
  co::ParkingLot outbox_ready;
  //! Woken when the outbox has been written, or the connection closed.
  co::ParkingLot outbox_drained;
  std::string client;
  //! Subscribed topics, and the last event sequence number pushed.
  std::vector<std::string> topics;
  uint64_t cursor { 0U };
  //! Commands in flight, by request id, for `rpc.cancel`.
  std::unordered_map<std::string, std::shared_ptr<co::Event>> in_flight;
  bool authenticated { false };
  bool owner { false };
  bool closed { false };

  auto Send(const json& message) -> void
  {
    if (closed) {
      return;
    }
    outbox.push_back(Dump(message) + "\n");
    outbox_ready.UnParkAll();
  }
};

ControlServer::ControlServer(const observer_ptr<IAsyncEngine> engine,
  const observer_ptr<CommandDispatcher> dispatcher,
  const observer_ptr<EventLog> events, asio::io_context& io,
  ControlServerConfig config)
  : impl_(
      std::make_unique<Impl>(engine, dispatcher, events, io, std::move(config)))
{
  CHECK_NOTNULL_F(engine);
  CHECK_NOTNULL_F(dispatcher);
  CHECK_NOTNULL_F(events);
}

ControlServer::~ControlServer()
{
  impl_->events->SetPublishedHandler({});
  impl_->events->StopLogCapture();
  if (!impl_->discovery_file.empty()) {
    auto error = std::error_code {};
    std::filesystem::remove(impl_->discovery_file, error);
  }
}

auto ControlServer::ActivateAsync(co::TaskStarted<> started) -> co::Co<>
{
  return OpenNursery(nursery_, std::move(started));
}

auto ControlServer::Run() -> void
{
  CHECK_NOTNULL_F(nursery_, "activate the control server before running it");
  auto& acceptor = impl_->acceptor;
  const auto endpoint
    = tcp::endpoint(asio::ip::address_v4::loopback(), impl_->config.port);
  acceptor.open(endpoint.protocol());
  acceptor.set_option(tcp::acceptor::reuse_address(false));
  acceptor.bind(endpoint);
  acceptor.listen();
  impl_->port = acceptor.local_endpoint().port();

  const auto folder = impl_->config.discovery_folder.empty()
    ? DiscoveryFolder()
    : impl_->config.discovery_folder;
  std::filesystem::create_directories(folder);
  RemoveStaleDiscoveryFiles(folder);
  impl_->discovery_file = folder / fmt::format("{}.json", ProcessId());
  // Published atomically, so a client never reads a partial file.
  const auto text = json {
    { "protocol", kProtocolVersion },
    { "pid", ProcessId() },
    { "application", impl_->config.application },
    { "name", impl_->config.name },
    { "started", UtcNow() },
    { "command_line", loguru::arguments() },
    { "port", impl_->port },
    { "token", impl_->token },
  }
                      .dump(2);
  if (const auto written = serio::WriteFileAtomically(
        impl_->discovery_file, std::as_bytes(std::span(text)));
    !written.has_value()) {
    LOG_F(ERROR, "control server cannot publish its discovery file '{}': {}",
      impl_->discovery_file.string(), written.error().message());
    throw std::system_error(written.error(),
      fmt::format("cannot publish '{}'", impl_->discovery_file.string()));
  }
  LOG_F(INFO, "control server listening on 127.0.0.1:{} ({})", impl_->port,
    impl_->discovery_file.string());

  // Events are published from any thread; pushing them happens on the
  // engine thread, from the I/O context the host loop polls.
  impl_->events->SetPublishedHandler([impl = impl_.get()] -> void {
    if (!impl->wake_pending.exchange(true)) {
      asio::post(impl->io, [impl] -> void {
        impl->wake_pending.store(false);
        impl->events_ready.UnParkAll();
      });
    }
  });
  impl_->events->StartLogCapture();

  nursery_->Start(&ControlServer::AcceptLoop, this);
  if (impl_->config.exit_when_owner_leaves) {
    nursery_->Start(&ControlServer::OwnerGrace, this);
  }
}

auto ControlServer::Stop() -> void
{
  if (nursery_ != nullptr) {
    nursery_->Cancel();
  }
}

auto ControlServer::Port() const noexcept -> uint16_t { return impl_->port; }

auto ControlServer::DiscoveryFile() const -> const std::filesystem::path&
{
  return impl_->discovery_file;
}

auto ControlServer::AcceptLoop() -> co::Co<>
{
  for (;;) {
    auto connection = std::make_shared<Connection>(impl_->io);
    const auto error = co_await impl_->acceptor.async_accept(
      connection->socket, co::asio_nothrow_awaitable);
    if (co::IsOperationAborted(error) || !impl_->acceptor.is_open()) {
      // Stopping aborts the pending accept; a closed acceptor would fail every
      // further accept at once.
      DLOG_F(1, "control server: stopped accepting connections");
      co_return;
    }
    if (error) {
      LOG_F(WARNING, "control server: accept failed: {}", error.message());
      continue;
    }
    if (impl_->connections >= kMaxConnections) {
      LOG_F(WARNING, "control server: refused a connection; {} are open",
        impl_->connections);
      const auto refusal
        = Dump(ErrorReply(nullptr, kCommandError,
            fmt::format("too many connections (at most {})", kMaxConnections)))
        + '\n';
      static_cast<void>(co_await asio::async_write(
        connection->socket, asio::buffer(refusal), co::asio_nothrow_awaitable));
      CloseSocket(connection->socket);
      continue;
    }
    nursery_->Start(&ControlServer::Serve, this, std::move(connection));
  }
}

auto ControlServer::OwnerGrace() -> co::Co<>
{
  auto timer = asio::steady_timer(impl_->io, kOwnerGrace);
  static_cast<void>(co_await timer.async_wait(co::asio_nothrow_awaitable));
  if (!impl_->owner_connected) {
    LOG_F(WARNING, "control server: no owner connected within {}s; quitting",
      kOwnerGrace.count());
    impl_->PostQuit({ .source = commands::CommandSource::kAutomation });
  }
}

auto ControlServer::Serve(std::shared_ptr<Connection> connection) -> co::Co<>
{
  ++impl_->connections;
  impl_->live.push_back(connection);
  const auto count = ScopeGuard([impl = impl_.get()] noexcept -> void {
    --impl->connections;
    std::erase_if(
      impl->live, [](const std::weak_ptr<Connection>& entry) -> bool {
        return entry.expired();
      });
  });
  OXCO_WITH_NURSERY(n)
  {
    n.Start([connection] -> co::Co<> {
      for (;;) {
        while (connection->outbox.empty()) {
          co_await connection->outbox_ready.Park();
        }
        const auto line = std::move(connection->outbox.front());
        connection->outbox.pop_front();
        const auto [error, written] = co_await asio::async_write(
          connection->socket, asio::buffer(line), co::asio_nothrow_awaitable);
        if (error) {
          co_return;
        }
        if (connection->outbox.empty()) {
          connection->outbox_drained.UnParkAll();
        }
      }
    });

    auto pending = std::string {};
    for (;;) {
      const auto [error, length] = co_await asio::async_read_until(
        connection->socket, asio::dynamic_buffer(pending, kMaxLineBytes), '\n',
        co::asio_nothrow_awaitable);
      if (error) {
        break;
      }
      auto line = pending.substr(0U, length - 1U);
      pending.erase(0U, length);
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (line.empty()) {
        continue;
      }
      if (!connection->authenticated) {
        // The handshake runs inline: nothing else may run before it.
        const auto message = ParseMessage(line);
        const auto id = IdOf(message);
        auto hello = ParamsReader(
          message.is_object() ? message.value("params", json {}) : json {});
        const auto token = hello.Text("token", {});
        const auto client = hello.Text("client", "client");
        const bool claims_ownership = hello.Flag("owner");
        if (!IsRequest(message) || message["method"] != "rpc.hello"
          || !hello.Errors().empty() || token != impl_->token) {
          const auto refusal = Dump(ErrorReply(id, kInvalidRequest,
                                 "the first message must be rpc.hello with "
                                 "the token from the discovery file"))
            + '\n';
          static_cast<void>(co_await asio::async_write(connection->socket,
            asio::buffer(refusal), co::asio_nothrow_awaitable));
          break;
        }
        connection->authenticated = true;
        connection->client = client;
        if (claims_ownership && !impl_->owner_connected) {
          connection->owner = true;
          impl_->owner_connected = true;
        }
        connection->Send(Reply(id,
          {
            { "protocol", kProtocolVersion },
            { "application", impl_->config.application },
            { "name", impl_->config.name },
            { "pid", ProcessId() },
            { "owner", connection->owner },
            { "event_seq", impl_->events->LatestSeq() },
          }));
        n.Start(&ControlServer::PushEvents, this, connection);
        LOG_F(INFO, "control server: '{}' connected{}", connection->client,
          connection->owner ? " as owner" : "");
        continue;
      }
      // Requests outlive their connection: a disconnect abandons the reply,
      // not the command.
      nursery_->Start(
        &ControlServer::Handle, this, connection, std::move(line));
    }
    co_return co::kCancel;
  };

  connection->closed = true;
  connection->outbox_drained.UnParkAll();
  for (const auto& topic : connection->topics) {
    impl_->events->RemoveInterest(topic);
  }
  connection->topics.clear();
  CloseSocket(connection->socket);
  LOG_F(INFO, "control server: '{}' disconnected", connection->client);
  if (connection->owner) {
    impl_->owner_connected = false;
    if (impl_->config.exit_when_owner_leaves) {
      LOG_F(INFO, "control server: the owner left; quitting");
      impl_->PostQuit({
        .source = commands::CommandSource::kRemote,
        .client = connection->client,
      });
    }
  }
}

auto ControlServer::Handle(
  std::shared_ptr<Connection> connection, std::string line) -> co::Co<>
{
  const auto message = ParseMessage(line);
  if (message.is_discarded()) {
    connection->Send(ErrorReply(nullptr, kParseError,
      fmt::format(
        "not valid JSON, or nested deeper than {} levels", kMaxNesting)));
    co_return;
  }
  const auto id = IdOf(message);
  if (!IsRequest(message)) {
    connection->Send(
      ErrorReply(id, kInvalidRequest, "not a JSON-RPC 2.0 request"));
    co_return;
  }
  const auto method = message["method"].get<std::string>();
  const auto params = message.value("params", json {});

  // Connection plumbing; everything else is a command.
  if (method == "rpc.subscribe") {
    auto reader = ParamsReader(params);
    auto topics = reader.Topics();
    if (!reader.Errors().empty()) {
      connection->Send(InvalidParamsReply(id, method, reader.Errors()));
      co_return;
    }
    for (auto& topic : topics) {
      if (!std::ranges::contains(connection->topics, topic)) {
        if (connection->topics.empty()) {
          connection->cursor = impl_->events->LatestSeq();
        }
        impl_->events->AddInterest(topic);
        connection->topics.push_back(std::move(topic));
      }
    }
    connection->Send(Reply(id, { { "topics", connection->topics } }));
    co_return;
  }
  if (method == "rpc.unsubscribe") {
    auto reader = ParamsReader(params);
    const auto topics = reader.Topics();
    if (!reader.Errors().empty()) {
      connection->Send(InvalidParamsReply(id, method, reader.Errors()));
      co_return;
    }
    for (const auto& topic : topics) {
      if (const auto it = std::ranges::find(connection->topics, topic);
        it != connection->topics.end()) {
        impl_->events->RemoveInterest(topic);
        connection->topics.erase(it);
      }
    }
    connection->Send(Reply(id, { { "topics", connection->topics } }));
    co_return;
  }
  if (method == "rpc.events") {
    auto reader = ParamsReader(params);
    const auto since = reader.Count("since", 0U);
    const auto limit = std::clamp<uint64_t>(
      reader.Count("limit", kMaxEventsPerRequest), 1U, kMaxEventsPerRequest);
    const auto topics = reader.Topics();
    if (!reader.Errors().empty()) {
      connection->Send(InvalidParamsReply(id, method, reader.Errors()));
      co_return;
    }
    const auto batch = impl_->events->Since(since, topics, limit);
    auto events = json::array();
    for (const auto& event : batch.events) {
      events.push_back(EventJson(event));
    }
    connection->Send(Reply(id,
      {
        { "events", std::move(events) },
        { "next_seq", batch.next_seq },
        { "dropped", batch.dropped },
      }));
    co_return;
  }

  if (method == "rpc.cancel") {
    auto reader = ParamsReader(params);
    const auto target = reader.RequestId();
    if (!reader.Errors().empty()) {
      connection->Send(InvalidParamsReply(id, method, reader.Errors()));
      co_return;
    }
    const auto it = connection->in_flight.find(target);
    const bool cancelled = it != connection->in_flight.end();
    if (cancelled) {
      it->second->Trigger();
    }
    connection->Send(Reply(id, { { "cancelled", cancelled } }));
    co_return;
  }

  auto invocation = impl_->engine->GetCommands().BindJson(method, params);
  if (!invocation) {
    connection->Send(ResultReply(id, invocation.error()));
    co_return;
  }
  auto run = impl_->dispatcher->Run(std::move(invocation).value(),
    commands::CommandContext {
      .source = commands::CommandSource::kRemote,
      .client = connection->client,
    });
  if (id.is_null()) {
    // A notification: the command runs, nothing is replied or cancellable.
    static_cast<void>(co_await std::move(run));
    co_return;
  }
  const auto key = Dump(id);
  if (connection->in_flight.contains(key)) {
    connection->Send(ErrorReply(id, kInvalidRequest,
      "a request with this id is still in flight on this connection"));
    co_return;
  }
  const auto cancel = std::make_shared<co::Event>();
  connection->in_flight.emplace(key, cancel);
  const auto forget = ScopeGuard(
    [connection, key] noexcept -> void { connection->in_flight.erase(key); });
  // Abandoning the dispatcher's awaiter cancels the job.
  const auto outcome = co_await co::AnyOf(std::move(run), *cancel);
  const auto& result = std::get<0>(outcome);
  connection->Send(ResultReply(id,
    result
      ? *result
      : commands::CommandResult::Failure(
          commands::ExecutionStatus::kCancelled, "cancelled by rpc.cancel")));
}

auto ControlServer::PushEvents(std::shared_ptr<Connection> connection)
  -> co::Co<>
{
  for (;;) {
    co_await impl_->events_ready.Park();
    PushPending(*connection);
  }
}

auto ControlServer::PushPending(Connection& connection) -> void
{
  if (connection.closed || connection.topics.empty()) {
    return;
  }
  const auto batch = impl_->events->Since(connection.cursor, connection.topics);
  connection.cursor = batch.next_seq - 1U;
  for (const auto& event : batch.events) {
    connection.Send({
      { "jsonrpc", "2.0" },
      { "method", "rpc.event" },
      { "params", EventJson(event) },
    });
  }
}

auto ControlServer::FlushAsync() -> co::Co<>
{
  auto timer = asio::steady_timer(impl_->io, kFlushTimeout);
  static_cast<void>(co_await co::AnyOf(
    DrainConnections(), timer.async_wait(co::asio_nothrow_awaitable)));
}

auto ControlServer::DrainConnections() -> co::Co<>
{
  // A connection that closes meanwhile leaves the list; the copy keeps the
  // iteration valid.
  const auto live = impl_->live;
  for (const auto& entry : live) {
    const auto connection = entry.lock();
    if (!connection) {
      continue;
    }
    PushPending(*connection);
    while (!connection->outbox.empty() && !connection->closed) {
      co_await connection->outbox_drained.Park();
    }
  }
}

} // namespace oxygen::control
