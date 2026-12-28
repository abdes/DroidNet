//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "TestEngine.h"
#include <asio/buffer.hpp>
#include <asio/io_context.hpp>
#include <asio/ip/address_v4.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/read_until.hpp>
#include <asio/steady_timer.hpp>
#include <asio/write.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/ControlServer.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/asio.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>
#include <Oxygen/Testing/TempDirTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace {

using namespace std::chrono_literals;
using asio::ip::tcp;
using nlohmann::json;
using oxygen::observer_ptr;
using oxygen::co::Co;
using oxygen::commands::CommandArgs;
using oxygen::commands::CommandAvailability;
using oxygen::commands::CommandContext;
using oxygen::commands::CommandDefinition;
using oxygen::commands::CommandFlags;
using oxygen::commands::CommandResult;
using oxygen::commands::CommandSource;
using oxygen::commands::ExecutionStatus;
using oxygen::control::CommandDispatcher;
using oxygen::control::ControlServer;
using oxygen::control::ControlServerConfig;
using oxygen::control::EventLog;
using oxygen::control::EventNumber;
using oxygen::control::testing::TestEngine;
using oxygen::frame::SequenceNumber;
using oxygen::testing::ScopedLogCapture;
using testing::HasSubstr;

//! A line-based JSON client over the test's I/O context.
class Client {
public:
  explicit Client(asio::io_context& io)
    : socket_(io)
  {
  }

  auto Connect(const uint16_t port) -> Co<>
  {
    co_await socket_.async_connect(
      tcp::endpoint(asio::ip::address_v4::loopback(), port),
      oxygen::co::asio_awaitable);
  }

  auto Send(const json& message) -> Co<> { co_await SendLine(message.dump()); }

  //! Sends text as it is, for messages that no JSON library would write.
  auto SendLine(std::string line) -> Co<>
  {
    line += '\n';
    co_await asio::async_write(
      socket_, asio::buffer(line), oxygen::co::asio_awaitable);
  }

  //! The next message, or null when the server closed the connection.
  auto Receive() -> Co<json>
  {
    const auto [error, length] = co_await asio::async_read_until(socket_,
      asio::dynamic_buffer(pending_), '\n', oxygen::co::asio_nothrow_awaitable);
    if (error) {
      co_return json {};
    }
    auto message = json::parse(pending_.substr(0U, length));
    pending_.erase(0U, length);
    co_return message;
  }

  auto Close() -> void
  {
    auto error = std::error_code {};
    EXPECT_FALSE(socket_.close(error)) << error.message();
  }

  //! Sends a request and returns its reply, skipping notifications.
  auto Call(const int id, const std::string& method,
    const json& params = json::object()) -> Co<json>
  {
    co_await Send({
      { "jsonrpc", "2.0" },
      { "id", id },
      { "method", method },
      { "params", params },
    });
    for (;;) {
      auto message = co_await Receive();
      if (message.is_null() || message.value("id", -1) == id) {
        co_return message;
      }
    }
  }

private:
  tcp::socket socket_;
  std::string pending_;
};

//! A dispatcher and a server over a real loopback socket; a ticker plays
//! the engine's frame starts.
class ControlServerTest : public oxygen::testing::TempDirTest {
protected:
  ControlServerTest() { dispatcher_.RegisterCommands(engine_.GetCommands()); }

  //! Serves with `config_` while `body` runs.
  template <typename Body> auto RunServing(Body body) -> void
  {
    server_ = std::make_unique<ControlServer>(
      observer_ptr<oxygen::IAsyncEngine> { &engine_ },
      observer_ptr { &dispatcher_ }, observer_ptr { &events_ }, io_, config_);
    oxygen::co::Run(io_, [&] -> Co<> {
      OXCO_WITH_NURSERY(n)
      {
        co_await n.Start(&CommandDispatcher::ActivateAsync, &dispatcher_);
        co_await n.Start(&ControlServer::ActivateAsync, server_.get());
        server_->Run();
        n.Start([&] -> Co<> {
          for (auto frame = SequenceNumber { 1U };; ++frame) {
            dispatcher_.OnFrameStart(frame, true);
            auto timer = asio::steady_timer(io_, 1ms);
            co_await timer.async_wait(oxygen::co::asio_awaitable);
          }
        });
        // A body that never finishes fails the test instead of hanging it.
        auto limit = asio::steady_timer(io_, 5s);
        const auto ended = co_await oxygen::co::AnyOf(
          body(), limit.async_wait(oxygen::co::asio_awaitable));
        EXPECT_TRUE(std::get<0>(ended)) << "the test body did not finish";
        co_return oxygen::co::kCancel;
      };
    });
  }

  [[nodiscard]] auto Token() const -> std::string
  {
    auto file = std::ifstream(server_->DiscoveryFile());
    const auto text = std::string(
      std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char> {});
    return json::parse(text).at("token").get<std::string>();
  }

  //! Connects and says hello; returns the answer.
  auto Enter(Client& client, json params = json::object()) -> Co<json>
  {
    params["token"] = Token();
    co_await client.Connect(server_->Port());
    co_return co_await client.Call(1, "rpc.hello", params);
  }

  //! Waits for `condition`; the limit of `RunServing` ends it.
  auto Until(std::function<bool()> condition) -> Co<>
  {
    while (!condition()) {
      auto timer = asio::steady_timer(io_, 1ms);
      co_await timer.async_wait(oxygen::co::asio_awaitable);
    }
  }

  //! Adds `test.wait`, which ends when `release_` is triggered.
  auto AddWait() -> void
  {
    static_cast<void>(engine_.GetCommands().Register(CommandDefinition {
      .name = "test.wait",
      .label = "Wait",
      .help = "Waits for the test",
      .async_handler
      = [this](CommandArgs, CommandContext) -> Co<CommandResult> {
        co_await release_;
        co_return CommandResult::Success("released");
      },
    }));
  }

  oxygen::co::Event release_;
  asio::io_context io_;
  TestEngine engine_ { oxygen::testing::MakeTestPathFinder(TempDir()) };
  EventLog events_;
  CommandDispatcher dispatcher_ {
    observer_ptr<oxygen::IAsyncEngine> { &engine_ }, observer_ptr { &events_ }
  };
  ControlServerConfig config_ { .application = "ControlServerTest" };
  std::unique_ptr<ControlServer> server_;
};

//! A client says hello with the token, runs a command, and catches up on the
//! events it produced.
NOLINT_TEST_F(ControlServerTest, RunsCommandsForAnAuthenticatedClient)
{
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    co_await client.Connect(server_->Port());

    const auto hello = co_await client.Call(
      1, "rpc.hello", { { "token", Token() }, { "client", "test" } });
    const auto pause = co_await client.Call(2, "ngin.pause");
    const auto bad = co_await client.Call(3, "ngin.step", { { "frames", 0 } });
    const auto unknown = co_await client.Call(4, "no.such.command");
    const auto events
      = co_await client.Call(5, "rpc.events", { { "since", 0 } });

    EXPECT_EQ(hello["result"]["application"], "ControlServerTest");
    EXPECT_TRUE(pause.contains("result"));
    EXPECT_TRUE(engine_.paused);
    EXPECT_EQ(bad["error"]["code"], -32602);
    EXPECT_EQ(unknown["error"]["code"], -32601);
    // ASSERT_* cannot return from a coroutine.
    const auto& published = events["result"]["events"];
    EXPECT_FALSE(published.empty());
    if (!published.empty()) {
      EXPECT_EQ(published.back()["topic"], "command");
      EXPECT_EQ(published.back()["data"]["source"], "remote");
    }
  });
}

//! Without the right token the server refuses and closes the connection.
NOLINT_TEST_F(ControlServerTest, RefusesAWrongToken)
{
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    co_await client.Connect(server_->Port());

    const auto refusal
      = co_await client.Call(1, "rpc.hello", { { "token", "wrong" } });
    const auto closed = co_await client.Receive();

    EXPECT_EQ(refusal["error"]["code"], -32600);
    EXPECT_TRUE(closed.is_null());
  });
}

//! Whatever a program sends before it has shown the token costs it the
//! connection and nothing else: the next client is served.
NOLINT_TEST_F(ControlServerTest, SurvivesMalformedMessagesBeforeTheHello)
{
  // Far deeper than any request; reading or writing it must not recurse.
  constexpr auto kDepth = 200'000U;
  const auto lines = std::vector<std::string> {
    R"({"jsonrpc":"2.0","id":1,"method":5})",
    R"({"jsonrpc":"2.0","id":1,"method":"rpc.hello","params":5})",
    R"({"jsonrpc":"2.0","id":1,"method":"rpc.hello","params":{"token":5}})",
    R"({"jsonrpc":"2.0","id":{"a":1},"method":"rpc.hello"})",
    R"({"id":)" + std::string(kDepth, '[') + std::string(kDepth, ']') + "}",
    "not json",
  };
  RunServing([&] -> Co<> {
    for (const auto& line : lines) {
      auto intruder = Client(io_);
      co_await intruder.Connect(server_->Port());
      co_await intruder.SendLine(line);
      const auto refusal = co_await intruder.Receive();
      const auto closed = co_await intruder.Receive();

      EXPECT_EQ(refusal["error"]["code"], -32600) << line.substr(0U, 80U);
      EXPECT_TRUE(closed.is_null());
    }

    auto client = Client(io_);
    co_await client.Connect(server_->Port());
    const auto hello
      = co_await client.Call(1, "rpc.hello", { { "token", Token() } });
    EXPECT_TRUE(hello.contains("result"));
  });
}

//! The client's name and claim must have their types; the connection ends.
NOLINT_TEST_F(ControlServerTest, RefusesAHelloWithWrongTypes)
{
  RunServing([&] -> Co<> {
    for (const auto& wrong :
      { json { { "client", 5 } }, json { { "owner", "yes" } } }) {
      auto params = wrong;
      params["token"] = Token();
      auto client = Client(io_);
      co_await client.Connect(server_->Port());

      const auto refusal = co_await client.Call(1, "rpc.hello", params);
      const auto closed = co_await client.Receive();

      EXPECT_EQ(refusal["error"]["code"], -32600);
      EXPECT_TRUE(closed.is_null());
    }
  });
}

//! A request with values of the wrong type gets its error, and the connection
//! goes on.
NOLINT_TEST_F(ControlServerTest, AnswersMalformedRequestsAndGoesOn)
{
  struct Case {
    std::string line;
    int code;
  };
  const auto cases = std::vector<Case> {
    {
      .line = R"({"jsonrpc":2,"id":7,"method":"ngin.pause"})",
      .code = -32600,
    },
    {
      .line = R"({"jsonrpc":"2.0","id":7,"method":5})",
      .code = -32600,
    },
    {
      .line = R"({"jsonrpc":"2.0","id":[7],"method":"ngin.pause"})",
      .code = -32600,
    },
    {
      .line
      = R"({"jsonrpc":"2.0","id":7,"method":"rpc.events","params":{"since":"a"}})",
      .code = -32602,
    },
    {
      .line
      = R"({"jsonrpc":"2.0","id":7,"method":"rpc.events","params":{"since":-1}})",
      .code = -32602,
    },
    {
      .line
      = R"({"jsonrpc":"2.0","id":7,"method":"rpc.events","params":{"limit":"a"}})",
      .code = -32602,
    },
    {
      .line = R"({"jsonrpc":"2.0","id":7,"method":"rpc.events","params":5})",
      .code = -32602,
    },
    {
      .line
      = R"({"jsonrpc":"2.0","id":7,"method":"rpc.subscribe","params":{"topics":"log"}})",
      .code = -32602,
    },
    {
      .line
      = R"({"jsonrpc":"2.0","id":7,"method":"rpc.subscribe","params":{"topics":[5]}})",
      .code = -32602,
    },
    {
      .line
      = R"({"jsonrpc":"2.0","id":7,"method":"rpc.cancel","params":{"id":[1]}})",
      .code = -32602,
    },
  };
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));

    for (const auto& [line, code] : cases) {
      co_await client.SendLine(line);
      const auto reply = co_await client.Receive();
      EXPECT_EQ(reply["error"]["code"], code) << line;
    }

    const auto pause = co_await client.Call(8, "ngin.pause");
    EXPECT_TRUE(pause.contains("result"));
  });
}

//! A client that asks for JSON gets the values, any other the text. Nobody gets
//! both.
NOLINT_TEST_F(ControlServerTest, AnswersInTheFormatThatTheClientAsksFor)
{
  static_cast<void>(engine_.GetCommands().Register(CommandDefinition {
    .name = "test.count",
    .label = "Count",
    .help = "Counts to three",
    .handler = [](const CommandArgs&, const CommandContext&) -> CommandResult {
      return CommandResult::Success("three", json { { "count", 3 } });
    },
  }));
  RunServing([&] -> Co<> {
    auto person = Client(io_);
    static_cast<void>(co_await Enter(person));
    auto program = Client(io_);
    static_cast<void>(co_await Enter(program, { { "json", true } }));

    const auto text = co_await person.Call(2, "test.count");
    const auto values = co_await program.Call(2, "test.count");

    EXPECT_EQ(text["result"], (json { { "output", "three" } }));
    EXPECT_EQ(values["result"], (json { { "data", { { "count", 3 } } } }));
    // Nothing to tell, so nothing is said.
    EXPECT_EQ(
      (co_await person.Call(3, "ngin.pause"))["result"], json::object());
    EXPECT_EQ(
      (co_await program.Call(3, "ngin.pause"))["result"], json::object());
  });
}

//! A command may fail and still return data that is a list.
NOLINT_TEST_F(ControlServerTest, ReportsAFailureWhoseDataIsAList)
{
  static_cast<void>(engine_.GetCommands().Register(CommandDefinition {
    .name = "test.fail",
    .label = "Fail",
    .help = "Fails with a list",
    .handler = [](const CommandArgs&, const CommandContext&) -> CommandResult {
      auto result = CommandResult::Failure(
        ExecutionStatus::kError, "two things are wrong");
      result.data = json::array({ "one", "two" });
      return result;
    },
  }));
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client, { { "json", true } }));

    const auto reply = co_await client.Call(2, "test.fail");

    EXPECT_EQ(reply["error"]["code"], -32000);
    EXPECT_EQ(reply["error"]["message"], "two things are wrong");
    EXPECT_EQ(reply["error"]["data"]["details"], json::array({ "one", "two" }));
  });
}

//! Subscribed topics are pushed as `rpc.event` notifications.
NOLINT_TEST_F(ControlServerTest, PushesSubscribedEvents)
{
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));
    static_cast<void>(
      co_await client.Call(2, "rpc.subscribe", { { "topics", { "custom" } } }));

    events_.Publish("custom", json { { "value", 42 } });
    const auto event = co_await client.Receive();

    EXPECT_EQ(event["method"], "rpc.event");
    EXPECT_EQ(event["params"]["topic"], "custom");
    EXPECT_EQ(event["params"]["data"]["value"], 42);
    EXPECT_TRUE(events_.HasInterest("custom"));
  });
}

//! An event published as the host stops reaches the client before the server
//! closes its connection.
NOLINT_TEST_F(ControlServerTest, FlushSendsTheLastEventsBeforeStopping)
{
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));
    static_cast<void>(
      co_await client.Call(2, "rpc.subscribe", { { "topics", { "custom" } } }));

    events_.Publish("custom", json { { "state", "stopping" } });
    co_await server_->FlushAsync();
    server_->Stop();
    const auto last = co_await client.Receive();
    const auto closed = co_await client.Receive();

    EXPECT_EQ(last["params"]["data"]["state"], "stopping");
    EXPECT_TRUE(closed.is_null());
  });
}

//! `rpc.cancel` cancels a command in flight, which replies `kCancelled`.
NOLINT_TEST_F(ControlServerTest, RpcCancelCancelsARequestInFlight)
{
  AddWait();
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));

    co_await client.Send(
      { { "jsonrpc", "2.0" }, { "id", 2 }, { "method", "test.wait" } });
    co_await client.Send({
      { "jsonrpc", "2.0" },
      { "id", 3 },
      { "method", "rpc.cancel" },
      { "params", { { "id", 2 } } },
    });
    auto replies = std::map<int, json> {};
    while (replies.size() < 2U) {
      auto message = co_await client.Receive();
      if (message.is_null()) {
        break;
      }
      if (message.contains("id")) {
        // Read the id first: json's assignment takes its operand by value.
        const auto id = message["id"].get<int>();
        replies[id] = std::move(message);
      }
    }

    EXPECT_EQ(replies[3]["result"]["cancelled"], true);
    // Compared as json: a missing reply is null and fails without throwing.
    EXPECT_EQ(replies[2]["error"]["code"], json(-32003));
  });
}

//! A ninth connection is refused and closed.
NOLINT_TEST_F(ControlServerTest, RefusesConnectionsBeyondTheLimit)
{
  const ScopedLogCapture warnings("Refused", loguru::Verbosity_WARNING);
  RunServing([&] -> Co<> {
    auto clients = std::vector<std::unique_ptr<Client>> {};
    for (int i = 0; i < 8; ++i) {
      clients.push_back(std::make_unique<Client>(io_));
      co_await clients.back()->Connect(server_->Port());
    }
    auto extra = Client(io_);
    co_await extra.Connect(server_->Port());

    const auto refusal = co_await extra.Receive();
    const auto closed = co_await extra.Receive();

    EXPECT_EQ(refusal["error"]["code"], -32000);
    EXPECT_TRUE(closed.is_null());
    EXPECT_FALSE(warnings.Messages().empty());
  });
}

//! With `exit_when_owner_leaves`, the owner's disconnect posts `ngin.quit`
//! through the dispatcher, attributed to the owner.
NOLINT_TEST_F(ControlServerTest, OwnerLeavingPostsQuit)
{
  config_.exit_when_owner_leaves = true;
  RunServing([&] -> Co<> {
    {
      auto owner = Client(io_);
      co_await owner.Connect(server_->Port());
      const auto hello = co_await owner.Call(1, "rpc.hello",
        { { "token", Token() }, { "client", "editor" }, { "owner", true } });
      EXPECT_EQ(hello["result"]["owner"], true);
      owner.Close();
    }
    co_await Until([&] -> bool { return engine_.stopped; });

    const auto batch
      = events_.Since(EventNumber {}, std::vector<std::string> { "command" });
    EXPECT_FALSE(batch.events.empty());
    if (!batch.events.empty()) {
      const auto& quit = batch.events.back().data;
      EXPECT_EQ(quit["commands"][0]["command"], "ngin.quit");
      EXPECT_EQ(quit["client"], "editor");
    }
  });
}

//! The discovery file exists while the server runs and goes with it.
NOLINT_TEST_F(ControlServerTest, DiscoveryFileLivesWithTheServer)
{
  auto path = std::filesystem::path {};
  RunServing([&] -> Co<> {
    path = server_->DiscoveryFile();
    EXPECT_TRUE(std::filesystem::exists(path));
    co_return;
  });
  server_.reset();

  EXPECT_FALSE(path.empty());
  EXPECT_FALSE(std::filesystem::exists(path));
}

//! Starting a server removes the discovery files of processes that are gone,
//! and its own file names the instance.
NOLINT_TEST_F(ControlServerTest, RemovesStaleFilesAndNamesTheInstance)
{
  const auto folder = engine_.GetPathFinder().ControlFolder();
  std::filesystem::create_directories(folder);
  // No process has this id; the file is what a killed application leaves.
  const auto stale = folder / "999999990.json";
  std::ofstream(stale) << "{}";
  ASSERT_TRUE(std::filesystem::exists(stale));
  config_.name = "left";

  RunServing([&] -> Co<> {
    EXPECT_FALSE(std::filesystem::exists(stale));
    auto file = std::ifstream(server_->DiscoveryFile());
    const auto discovery = json::parse(file);
    EXPECT_EQ(discovery.at("application"), "ControlServerTest");
    EXPECT_EQ(discovery.at("name"), "left");
    EXPECT_EQ(discovery.at("workspace"),
      engine_.GetPathFinder().Workspace().Root().string());
    EXPECT_FALSE(discovery.at("started").get<std::string>().empty());
    // The file is published whole: every key is there and no pending sibling
    // remains.
    for (const auto* key :
      { "protocol", "pid", "command_line", "port", "token" }) {
      EXPECT_TRUE(discovery.contains(key)) << key;
    }
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
      EXPECT_NE(entry.path().extension(), ".tmp") << entry.path();
    }
    co_return;
  });
}

//! Each run has a secret of its own.
NOLINT_TEST_F(ControlServerTest, EveryRunHasANewToken)
{
  auto tokens = std::vector<std::string> {};
  for (int run = 0; run < 2; ++run) {
    RunServing([&] -> Co<> {
      tokens.push_back(Token());
      co_return;
    });
  }

  EXPECT_NE(tokens[0], tokens[1]);
}

//! Requests do not wait for each other: each is answered when it is done.
NOLINT_TEST_F(ControlServerTest, AnswersEachRequestWhenItIsDone)
{
  AddWait();
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));

    co_await client.Send(
      { { "jsonrpc", "2.0" }, { "id", 2 }, { "method", "test.wait" } });
    static_cast<void>(co_await client.Call(3, "ngin.pause"));
    release_.Trigger();
    const auto last = co_await client.Receive();

    EXPECT_EQ(last["id"], 2);
    EXPECT_EQ(last["result"]["output"], "released");
  });
}

//! A request without an id gets no answer, also when it is wrong.
NOLINT_TEST_F(ControlServerTest, DoesNotAnswerARequestWithoutAnId)
{
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));

    for (const auto* line :
      {
        R"({"jsonrpc":"2.0","method":"ngin.pause"})",
        R"({"jsonrpc":"2.0","method":"no.such.command"})",
        R"({"jsonrpc":"2.0","method":"ngin.step","params":{"frames":"a"}})",
        R"({"jsonrpc":"2.0","method":"rpc.subscribe","params":{"topics":5}})",
      }) {
      co_await client.SendLine(line);
    }
    co_await client.Send(
      { { "jsonrpc", "2.0" }, { "id", 9 }, { "method", "cmd.jobs" } });
    const auto first = co_await client.Receive();

    EXPECT_EQ(first["id"], 9);
    EXPECT_TRUE(engine_.paused);
  });
}

//! The number of an error says how the request has failed.
NOLINT_TEST_F(ControlServerTest, TheErrorSaysHowItFailed)
{
  auto& commands = engine_.GetCommands();
  const auto succeed
    = [](const CommandArgs&, const CommandContext&) -> CommandResult {
    return CommandResult::Success();
  };
  static_cast<void>(commands.Register({
    .name = "test.disabled",
    .label = "Disabled",
    .help = "Cannot run now",
    .availability = [](const CommandContext&) -> CommandAvailability {
      return { .enabled = false, .reason = "no game is running" };
    },
    .handler = succeed,
  }));
  static_cast<void>(commands.Register({
    .name = "test.denied",
    .label = "Denied",
    .help = "Not for remote clients",
    .flags = CommandFlags::kDevOnly,
    .handler = succeed,
  }));
  commands.SetSourcePolicy(CommandSource::kRemote, { .allow_dev_only = false });
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));

    const auto disabled = co_await client.Call(2, "test.disabled");
    const auto denied = co_await client.Call(3, "test.denied");
    co_await client.SendLine("not json");
    const auto unreadable = co_await client.Receive();

    EXPECT_EQ(disabled["error"]["code"], -32001);
    EXPECT_EQ(disabled["error"]["message"], "no game is running");
    EXPECT_EQ(denied["error"]["code"], -32002);
    EXPECT_EQ(unreadable["error"]["code"], -32700);
  });
}

//! An answer to wrong values has all that is wrong with them.
NOLINT_TEST_F(ControlServerTest, WrongValuesAreAllNamed)
{
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));

    const auto reply = co_await client.Call(
      2, "rpc.events", { { "since", "a" }, { "limit", "b" } });

    EXPECT_EQ(reply["error"]["code"], -32602);
    const auto message = reply["error"]["message"].get<std::string>();
    EXPECT_THAT(message, HasSubstr("since: "));
    EXPECT_THAT(message, HasSubstr("limit: "));
  });
}

//! A request of over 1 MiB is refused with a message, and costs its sender the
//! connection. Others go on.
NOLINT_TEST_F(ControlServerTest, RefusesARequestThatIsTooLong)
{
  constexpr auto kTooLong = (std::size_t { 1024 } * 1024) + 1;
  const ScopedLogCapture warnings("TooLong", loguru::Verbosity_WARNING);
  RunServing([&] -> Co<> {
    auto other = Client(io_);
    static_cast<void>(co_await Enter(other));
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));

    co_await client.SendLine(std::string(kTooLong, 'x'));
    const auto refusal = co_await client.Receive();
    const auto closed = co_await client.Receive();
    const auto pause = co_await other.Call(2, "ngin.pause");

    EXPECT_EQ(refusal["error"]["code"], -32600);
    EXPECT_TRUE(closed.is_null());
    EXPECT_TRUE(pause.contains("result"));
    EXPECT_FALSE(warnings.Messages().empty());
  });
}

//! From the hello on, a client can ask for all that has happened since, piece
//! by piece, and misses nothing.
NOLINT_TEST_F(ControlServerTest, CatchesUpWithoutAGap)
{
  events_.Publish("custom", 0);
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    const auto hello = co_await Enter(client);
    auto since = hello["result"]["event_seq"];
    auto seen = std::vector<int> {};
    const auto read = [&]() -> Co<> {
      const auto reply = co_await client.Call(2, "rpc.events",
        { { "since", since }, { "topics", { "custom" } }, { "limit", 1 } });
      for (const auto& event : reply["result"]["events"]) {
        seen.push_back(event["data"].get<int>());
      }
      since = reply["result"]["next_seq"];
    };

    events_.Publish("custom", 1);
    events_.Publish("custom", 2);
    co_await read();
    co_await read();
    co_await read();
    events_.Publish("custom", 3);
    co_await read();

    EXPECT_EQ(seen, (std::vector { 1, 2, 3 }));
  });
}

//! A client that names no limit gets 100 events, and is told where to go on.
//! One that wants more says so.
NOLINT_TEST_F(ControlServerTest, GivesAHundredEventsUnlessAskedForMore)
{
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    const auto hello = co_await Enter(client);
    for (int i = 0; i < 150; ++i) {
      events_.Publish("custom", i);
    }
    auto params = json {
      { "since", hello["result"]["event_seq"] },
      { "topics", { "custom" } },
    };

    const auto usual = co_await client.Call(2, "rpc.events", params);
    params["limit"] = 150;
    const auto more = co_await client.Call(3, "rpc.events", params);
    params.erase("limit");
    params["since"] = usual["result"]["next_seq"];
    const auto rest = co_await client.Call(4, "rpc.events", params);

    EXPECT_EQ(usual["result"]["events"].size(), 100U);
    EXPECT_EQ(more["result"]["events"].size(), 150U);
    EXPECT_EQ(rest["result"]["events"].size(), 50U);
  });
}

//! After `rpc.unsubscribe`, the events of the topic no longer come, and nobody
//! has to produce them.
NOLINT_TEST_F(ControlServerTest, UnsubscribingEndsATopic)
{
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));
    static_cast<void>(co_await client.Call(
      2, "rpc.subscribe", { { "topics", { "crane", "ship" } } }));

    const auto reply = co_await client.Call(
      3, "rpc.unsubscribe", { { "topics", { "crane" } } });
    events_.Publish("crane", 1);
    events_.Publish("ship", 2);
    const auto event = co_await client.Receive();

    EXPECT_EQ(reply["result"]["topics"], json::array({ "ship" }));
    EXPECT_FALSE(events_.HasInterest("crane"));
    EXPECT_EQ(event["params"]["topic"], "ship");
  });
}

//! The log of the program is on topic `log` while the server runs.
NOLINT_TEST_F(ControlServerTest, TheLogIsATopic)
{
  const ScopedLogCapture expected("TheLogIsATopic");
  const auto lines = [&] -> std::size_t {
    return events_.Since(EventNumber {}, std::vector<std::string> { "log" })
      .events.size();
  };
  auto while_serving = std::size_t { 0U };
  RunServing([&] -> Co<> {
    LOG_F(WARNING, "the crane stops");
    while_serving = lines();
    co_return;
  });
  server_.reset();
  LOG_F(WARNING, "nobody listens");

  EXPECT_EQ(while_serving, 1U);
  EXPECT_EQ(lines(), while_serving);
}

//! A command goes on when its client leaves, and its outcome is an event. The
//! topics of the client are no longer produced.
NOLINT_TEST_F(ControlServerTest, ACommandOutlivesItsClient)
{
  AddWait();
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));
    static_cast<void>(
      co_await client.Call(2, "rpc.subscribe", { { "topics", { "ship" } } }));
    co_await client.Send(
      { { "jsonrpc", "2.0" }, { "id", 3 }, { "method", "test.wait" } });
    static_cast<void>(co_await client.Call(4, "ngin.pause"));

    client.Close();
    co_await Until([&] -> bool { return !events_.HasInterest("ship"); });
    release_.Trigger();
    auto outcome = json {};
    co_await Until([&] -> bool {
      const auto batch
        = events_.Since(EventNumber {}, std::vector<std::string> { "command" });
      outcome = batch.events.back().data;
      return outcome["commands"][0]["command"] == "test.wait";
    });

    EXPECT_EQ(outcome["status"], to_string(ExecutionStatus::kOk));
  });
}

//! An application has at most one owner, and unless it was asked to, it does
//! not end with it.
NOLINT_TEST_F(ControlServerTest, GoesOnWithoutItsOwner)
{
  RunServing([&] -> Co<> {
    auto owner = Client(io_);
    auto other = Client(io_);
    const auto first = co_await Enter(owner, { { "owner", true } });
    const auto second = co_await Enter(other, { { "owner", true } });
    static_cast<void>(
      co_await owner.Call(2, "rpc.subscribe", { { "topics", { "ship" } } }));

    owner.Close();
    co_await Until([&] -> bool { return !events_.HasInterest("ship"); });
    const auto pause = co_await other.Call(2, "ngin.pause");

    EXPECT_EQ(first["result"]["owner"], true);
    EXPECT_EQ(second["result"]["owner"], false);
    EXPECT_TRUE(pause.contains("result"));
    EXPECT_FALSE(engine_.stopped);
  });
}

//! An owner that never comes ends the application too: whoever has started it
//! may have crashed before it could connect.
NOLINT_TEST_F(ControlServerTest, QuitsWhenNoOwnerComes)
{
  config_.exit_when_owner_leaves = true;
  config_.owner_grace = 5ms;
  const ScopedLogCapture warnings("NoOwner", loguru::Verbosity_WARNING);
  RunServing(
    [&] -> Co<> { co_await Until([&] -> bool { return engine_.stopped; }); });

  EXPECT_FALSE(warnings.Messages().empty());
}

//! A client that no longer reads does not keep the application from ending.
NOLINT_TEST_F(ControlServerTest, FlushDoesNotWaitForAStalledClient)
{
  // More than a socket takes when nobody reads it.
  constexpr auto kEvents = 16;
  const auto text = std::string(std::size_t { 1024 } * 1024, 'x');
  RunServing([&] -> Co<> {
    auto client = Client(io_);
    static_cast<void>(co_await Enter(client));
    static_cast<void>(
      co_await client.Call(2, "rpc.subscribe", { { "topics", { "ship" } } }));
    for (int i = 0; i < kEvents; ++i) {
      events_.Publish("ship", text);
    }

    // `RunServing` fails the test when this does not end.
    co_await server_->FlushAsync();
  });
}

} // namespace
