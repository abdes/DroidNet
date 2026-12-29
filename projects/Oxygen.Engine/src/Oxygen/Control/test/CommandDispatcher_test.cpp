//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "TestEngine.h"
#include <gmock/gmock-matchers.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>
#include <Oxygen/Testing/TempDirTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace {

using namespace std::chrono_literals;
using nlohmann::json;
using oxygen::observer_ptr;
using oxygen::co::Co;
using oxygen::co::Nursery;
using oxygen::co::testing::TestEventLoop;
using oxygen::commands::CommandArgs;
using oxygen::commands::CommandContext;
using oxygen::commands::CommandDefinition;
using oxygen::commands::CommandResult;
using oxygen::commands::CommandSource;
using oxygen::commands::ExecutionStatus;
using oxygen::control::CommandDispatcher;
using oxygen::control::EventLog;
using oxygen::control::EventNumber;
using oxygen::control::testing::TestEngine;
using oxygen::frame::SequenceNumber;
using oxygen::testing::ScopedLogCapture;

//! A dispatcher over a test engine, activated in a test loop's nursery.
class CommandDispatcherTest : public oxygen::testing::TempDirTest {
protected:
  CommandDispatcherTest()
  {
    dispatcher_.RegisterCommands(engine_.GetCommands());
  }

  //! Runs `body` with the dispatcher active; frames are driven by `Frame`.
  template <typename Body> auto RunActive(Body body) -> void
  {
    oxygen::co::Run(loop_, [&]() -> Co<> {
      OXCO_WITH_NURSERY(n)
      {
        co_await n.Start(&CommandDispatcher::ActivateAsync, &dispatcher_);
        // A body that never finishes fails the test instead of hanging it.
        auto [done, timed_out]
          = co_await oxygen::co::AnyOf(body(), loop_.Sleep(5s));
        if (timed_out) {
          ADD_FAILURE() << "the test body did not finish";
        }
        co_return oxygen::co::kCancel;
      };
    });
  }

  //! One frame start, then a loop turn so started jobs advance.
  auto Frame(const bool simulating = true) -> Co<>
  {
    const bool step_frame = engine_.BeginFrame();
    dispatcher_.OnFrameStart(frame_, simulating && step_frame);
    ++frame_;
    co_await loop_.Sleep(1ms);
  }

  auto Bind(const std::string& name, const json& args = json::object())
    -> oxygen::commands::CommandInvocation
  {
    return engine_.GetCommands().BindJson(name, args).value();
  }

  //! Adds `test.forever`, which only ends when it is cancelled.
  auto AddForever() -> void
  {
    static_cast<void>(engine_.GetCommands().Register(CommandDefinition {
      .name = "test.forever",
      .label = "Forever",
      .help = "Never finishes",
      .async_handler = [](CommandArgs, CommandContext) -> Co<CommandResult> {
        oxygen::co::Event never;
        co_await never;
        co_return CommandResult::Success("unreachable");
      },
    }));
  }

  //! The data of the `command` events so far.
  [[nodiscard]] auto Finished() const -> std::vector<json>
  {
    auto finished = std::vector<json> {};
    for (const auto& event :
      events_.Since(EventNumber {}, std::vector<std::string> { "command" })
        .events) {
      finished.push_back(event.data);
    }
    return finished;
  }

  TestEventLoop loop_;
  TestEngine engine_ { oxygen::testing::MakeTestPathFinder(TempDir()) };
  EventLog events_;
  CommandDispatcher dispatcher_ {
    observer_ptr<oxygen::IAsyncEngine> { &engine_ }, observer_ptr { &events_ }
  };
  SequenceNumber frame_ { 1U };
};

//! Posted commands wait for the next frame start, then run in order; each
//! finished job is a `command` event.
NOLINT_TEST_F(CommandDispatcherTest, PostedCommandsRunAtFrameStart)
{
  RunActive([&]() -> Co<> {
    dispatcher_.Post(Bind("ngin.pause"), CommandContext {});
    EXPECT_FALSE(engine_.paused);

    co_await Frame();

    EXPECT_TRUE(engine_.paused);
    const auto batch
      = events_.Since(EventNumber {}, std::vector<std::string> { "command" });
    EXPECT_EQ(batch.events.size(), 1U);
  });
}

//! A console line runs through the dispatcher and its outcome is recorded
//! in the console's output; a line that does not parse is recorded at once.
NOLINT_TEST_F(CommandDispatcherTest, PostedLinesAreRecordedInTheConsole)
{
  RunActive([&]() -> Co<> {
    dispatcher_.PostLine(
      "no.such.command", CommandContext { .source = CommandSource::kUi });
    dispatcher_.PostLine(
      "ngin.pause", CommandContext { .source = CommandSource::kLocalConsole });
    const auto& records = engine_.GetConsole().GetExecutionRecords();
    EXPECT_EQ(records.size(), 1U);

    co_await Frame();

    // ASSERT_* cannot return from a coroutine.
    EXPECT_EQ(records.size(), 2U);
    if (records.size() == 2U) {
      EXPECT_EQ(records[1].line, "ngin.pause");
      EXPECT_EQ(records[1].result.status, ExecutionStatus::kOk);
    }
    EXPECT_EQ(engine_.GetConsole().GetHistory().size(), 1U);
  });
}

//! A command run from a console line ranks first in completion, as when the
//! console runs the line itself.
NOLINT_TEST_F(CommandDispatcherTest, PostedLinesRankCompletion)
{
  RunActive([&]() -> Co<> {
    dispatcher_.PostLine(
      "ngin.resume", CommandContext { .source = CommandSource::kLocalConsole });
    co_await Frame();

    const auto candidates = engine_.GetConsole().Complete("ngin.");
    EXPECT_FALSE(candidates.empty());
    if (!candidates.empty()) {
      EXPECT_EQ(candidates.front().token, "ngin.resume");
    }
  });
}

//! `ngin.step 2` replies once its two step frames have run.
NOLINT_TEST_F(CommandDispatcherTest, StepRepliesAfterItsFrames)
{
  auto result = std::optional<CommandResult> {};
  RunActive([&]() -> Co<> {
    OXCO_WITH_NURSERY(n)
    {
      n.Start([&]() -> Co<> {
        result = co_await dispatcher_.Run(
          Bind("ngin.step", json { { "frames", 2 } }), CommandContext {});
      });
      co_await Frame(); // the awaiter posts the job during this frame
      co_await Frame(); // starts the job; the request applies next frame
      co_await Frame(); // first step frame
      EXPECT_FALSE(result.has_value());
      co_await Frame(); // second step frame
      EXPECT_FALSE(result.has_value());
      co_await Frame(); // the second step frame has run
      co_return oxygen::co::kJoin;
    };
  });

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->status, ExecutionStatus::kOk);
  EXPECT_EQ(result->data["frames"], 2);
  EXPECT_EQ(result->data["ran"], 2);
}

//! `ngin.resume` posted after `ngin.step` in the same frame acts after it,
//! cancelling every step: jobs take effect in arrival order.
NOLINT_TEST_F(CommandDispatcherTest, ResumeCancelsStep)
{
  auto result = std::optional<CommandResult> {};
  RunActive([&]() -> Co<> {
    OXCO_WITH_NURSERY(n)
    {
      n.Start([&]() -> Co<> {
        result = co_await dispatcher_.Run(
          Bind("ngin.step", json { { "frames", 5 } }), CommandContext {});
      });
      co_await Frame();
      dispatcher_.Post(Bind("ngin.resume"), CommandContext {});
      co_await Frame();
      co_await Frame();
      co_await Frame();
      co_return oxygen::co::kJoin;
    };
  });

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->status, ExecutionStatus::kCancelled);
  EXPECT_EQ(result->data["ran"], 0);
}

//! Pausing again in the frame the steps were cancelled still ends the wait:
//! the engine's pending step count, not the pause state, decides.
NOLINT_TEST_F(CommandDispatcherTest, StepEndsWhenResumedAndPausedAgain)
{
  auto result = std::optional<CommandResult> {};
  RunActive([&]() -> Co<> {
    OXCO_WITH_NURSERY(n)
    {
      n.Start([&]() -> Co<> {
        result = co_await dispatcher_.Run(
          Bind("ngin.step", json { { "frames", 5 } }), CommandContext {});
      });
      co_await Frame();
      dispatcher_.Post(Bind("ngin.resume"), CommandContext {});
      dispatcher_.Post(Bind("ngin.pause"), CommandContext {});
      for (int i = 0; i < 4; ++i) {
        co_await Frame();
      }
      co_return oxygen::co::kJoin;
    };
  });

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->status, ExecutionStatus::kCancelled);
}

//! `cmd.cancel` cancels a running job, whose awaiter gets `kCancelled`.
NOLINT_TEST_F(CommandDispatcherTest, CancelStopsARunningJob)
{
  AddForever();
  auto result = std::optional<CommandResult> {};
  RunActive([&]() -> Co<> {
    OXCO_WITH_NURSERY(n)
    {
      n.Start([&]() -> Co<> {
        result = co_await dispatcher_.Run(Bind("test.forever"), {});
      });
      co_await Frame();
      dispatcher_.Post(Bind("cmd.cancel", json { { "job", 1 } }), {});
      co_await Frame();
      co_await Frame();
      co_return oxygen::co::kJoin;
    };
  });

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->status, ExecutionStatus::kCancelled);
}

//! A command that has not begun yet never does.
NOLINT_TEST_F(CommandDispatcherTest, CancelRemovesAQueuedJob)
{
  RunActive([&]() -> Co<> {
    const auto job = dispatcher_.Post(Bind("ngin.pause"), {});

    EXPECT_TRUE(dispatcher_.Cancel(job));
    co_await Frame();

    EXPECT_FALSE(engine_.paused);
    EXPECT_FALSE(dispatcher_.Cancel(job));
  });
}

NOLINT_TEST_F(CommandDispatcherTest, CancellingNoJobIsNotFound)
{
  auto result = std::optional<CommandResult> {};
  RunActive([&]() -> Co<> {
    OXCO_WITH_NURSERY(n)
    {
      n.Start([&]() -> Co<> {
        result = co_await dispatcher_.Run(
          Bind("cmd.cancel", json { { "job", 99 } }), {});
      });
      co_await Frame();
      co_await Frame();
      co_return oxygen::co::kJoin;
    };
  });

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->status, ExecutionStatus::kNotFound);
}

//! Who stops waiting for a command stops the command.
NOLINT_TEST_F(CommandDispatcherTest, CancellingTheAwaiterCancelsTheJob)
{
  AddForever();
  RunActive([&]() -> Co<> {
    static_cast<void>(co_await oxygen::co::AnyOf(
      dispatcher_.Run(Bind("test.forever"), {}), [&]() -> Co<> {
        co_await Frame();
        co_await Frame();
      }));
    co_await Frame();

    const auto finished = Finished();
    EXPECT_EQ(finished.size(), 1U);
    for (const auto& job : finished) {
      EXPECT_EQ(job["status"], to_string(ExecutionStatus::kCancelled));
    }
  });
}

//! The commands of a line run in order, and stop at the first failure.
NOLINT_TEST_F(CommandDispatcherTest, ALineStopsAtTheFirstFailure)
{
  RunActive([&]() -> Co<> {
    dispatcher_.PostLine("ngin.pause; cmd.cancel 99; ngin.resume", {});
    co_await Frame();

    EXPECT_TRUE(engine_.paused);
  });
}

//! A `command` event says what has run, for whom, and how it ended.
NOLINT_TEST_F(CommandDispatcherTest, TheCommandEventSaysWhatHasHappened)
{
  RunActive([&]() -> Co<> {
    const auto job = dispatcher_.Post(Bind("cmd.cancel", { { "job", 99 } }),
      { .source = CommandSource::kRemote, .client = "agent" });
    dispatcher_.PostLine("ngin.pause", { .source = CommandSource::kUi });
    co_await Frame();

    const auto finished = Finished();
    EXPECT_EQ(finished.size(), 2U);
    if (finished.size() != 2U) {
      co_return;
    }
    const auto& failed = finished[0];
    EXPECT_EQ(failed["job"], job.get());
    EXPECT_EQ(failed["commands"][0]["command"], "cmd.cancel");
    EXPECT_EQ(failed["commands"][0]["args"]["job"], 99);
    EXPECT_EQ(failed["source"], to_string(CommandSource::kRemote));
    EXPECT_EQ(failed["client"], "agent");
    EXPECT_EQ(failed["status"], to_string(ExecutionStatus::kNotFound));
    EXPECT_EQ(failed["start_frame"], 1);
    EXPECT_TRUE(failed.contains("error"));

    const auto& line = finished[1];
    EXPECT_EQ(line["line"], "ngin.pause");
    EXPECT_EQ(line["status"], to_string(ExecutionStatus::kOk));
    EXPECT_FALSE(line.contains("client"));
    EXPECT_FALSE(line.contains("error"));
  });
}

//! `cmd.jobs` lists what is running, and not itself.
NOLINT_TEST_F(CommandDispatcherTest, JobsListsWhatIsRunning)
{
  AddForever();
  auto result = std::optional<CommandResult> {};
  RunActive([&]() -> Co<> {
    const auto job = dispatcher_.Post(Bind("test.forever"),
      { .source = CommandSource::kRemote, .client = "agent" });
    OXCO_WITH_NURSERY(n)
    {
      n.Start([&]() -> Co<> {
        result = co_await dispatcher_.Run(Bind("cmd.jobs"), {});
      });
      co_await Frame();
      co_await Frame();
      co_return oxygen::co::kJoin;
    };

    EXPECT_TRUE(result.has_value());
    if (result) {
      EXPECT_EQ(result->data,
        json::array({
          {
            { "job", job.get() },
            { "command", "test.forever" },
            { "source", to_string(CommandSource::kRemote) },
            { "client", "agent" },
            { "start_frame", 1 },
          },
        }));
    }
  });
}

//! `ngin.session.end` replies once the session has ended.
NOLINT_TEST_F(CommandDispatcherTest, SessionEndWaitsForTheEnd)
{
  engine_.ends_session = false;
  auto result = std::optional<CommandResult> {};
  RunActive([&]() -> Co<> {
    OXCO_WITH_NURSERY(n)
    {
      n.Start([&]() -> Co<> {
        result = co_await dispatcher_.Run(Bind("ngin.session.end"), {});
      });
      co_await Frame();
      co_await Frame();
      co_await Frame();
      EXPECT_FALSE(result.has_value());

      engine_.session = oxygen::IAsyncEngine::SessionState::kNone;
      co_await Frame();
      co_return oxygen::co::kJoin;
    };
  });

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->status, ExecutionStatus::kOk);
}

NOLINT_TEST_F(CommandDispatcherTest, QuitStopsTheEngine)
{
  RunActive([&]() -> Co<> {
    dispatcher_.Post(Bind("ngin.quit"), {});
    co_await Frame();

    EXPECT_TRUE(engine_.stopped);
  });
}

//! A job that still runs after 600 frames is a warning, once.
NOLINT_TEST_F(CommandDispatcherTest, ASlowJobIsReportedOnce)
{
  constexpr auto kSlow = SequenceNumber { 600U };
  AddForever();
  RunActive([&]() -> Co<> {
    dispatcher_.Post(Bind("test.forever"), {});
    co_await Frame();
    const ScopedLogCapture warnings("SlowJob", loguru::Verbosity_WARNING);

    frame_ = kSlow;
    co_await Frame();
    EXPECT_TRUE(warnings.Messages().empty());

    co_await Frame();
    co_await Frame();
    EXPECT_EQ(warnings.Messages().size(), 1U);
  });
}

//! Runs files with `exec`, from the scripts of a workspace of the test, and
//! lines with `cmd.run`.
class CommandFileTest : public CommandDispatcherTest {
protected:
  auto Write(const std::filesystem::path& name,
    const std::string_view text) const -> std::filesystem::path
  {
    const auto folder = engine_.GetPathFinder().Workspace().Folder(
      oxygen::WorkspaceFolder::kScripts);
    std::filesystem::create_directories(folder);
    std::ofstream(folder / name) << text;
    return folder / name;
  }

  //! Runs a file to its end, frame by frame.
  auto Exec(const std::string& path, const CommandContext& context = {})
    -> CommandResult
  {
    return RunToEnd("exec", json { { "path", path } }, context);
  }

  //! Runs a line to its end, frame by frame.
  auto RunLine(const std::string& line, const CommandContext& context = {})
    -> CommandResult
  {
    return RunToEnd("cmd.run", json { { "line", line } }, context);
  }

  auto RunToEnd(const std::string& command, const json& args,
    const CommandContext& context) -> CommandResult
  {
    auto result = std::optional<CommandResult> {};
    RunActive([&]() -> Co<> {
      OXCO_WITH_NURSERY(n)
      {
        n.Start([&]() -> Co<> {
          result = co_await dispatcher_.Run(Bind(command, args), context);
        });
        while (!result) {
          co_await Frame();
        }
        co_return oxygen::co::kJoin;
      };
    });
    return result.value_or(CommandResult {});
  }

  //! The names and outcomes of the commands that have ended.
  [[nodiscard]] auto Outcomes() const
    -> std::vector<std::pair<std::string, std::string>>
  {
    auto outcomes = std::vector<std::pair<std::string, std::string>> {};
    for (const auto& job : Finished()) {
      outcomes.emplace_back(job["commands"][0]["command"], job["status"]);
    }
    return outcomes;
  }
};

//! Each line is a command like any other: it can take frames, the next one
//! waits for it, and it is an event that says who has asked for it.
NOLINT_TEST_F(CommandFileTest, RunsLineByLine)
{
  Write("try.txt", "# a comment\n\nngin.step 2\n// another\nngin.quit\n");

  const auto result
    = Exec("try.txt", { .source = CommandSource::kRemote, .client = "agent" });

  EXPECT_EQ(result.status, ExecutionStatus::kOk) << result.error;
  EXPECT_TRUE(engine_.stopped);
  const std::string ok = to_string(ExecutionStatus::kOk);
  EXPECT_EQ(Outcomes(),
    (std::vector<std::pair<std::string, std::string>> {
      { "ngin.step", ok },
      { "ngin.quit", ok },
      { "exec", ok },
    }));
  for (const auto& job : Finished()) {
    EXPECT_EQ(job["client"], "agent");
  }
}

//! A plain name is a file in the scripts, and a full path is that file. What is
//! neither is refused.
NOLINT_TEST_F(CommandFileTest, FindsTheFile)
{
  const auto path = Write("try.txt", "ngin.pause\n");

  EXPECT_EQ(Exec("try.txt").status, ExecutionStatus::kOk);
  EXPECT_EQ(Exec(path.string()).status, ExecutionStatus::kOk);
  EXPECT_EQ(Exec("missing.txt").status, ExecutionStatus::kNotFound);
  EXPECT_EQ(Exec("../try.txt").status, ExecutionStatus::kInvalidArguments);
}

//! The first line that fails ends the file, and the answer says which it was.
NOLINT_TEST_F(CommandFileTest, StopsAtTheFirstFailure)
{
  Write("try.txt", "ngin.pause\ncmd.cancel 99\nngin.quit\n");
  Write("typo.txt", "\nngin.pauze\n");

  const auto failed = Exec("try.txt");
  const auto typo = Exec("typo.txt");

  EXPECT_EQ(failed.status, ExecutionStatus::kNotFound);
  EXPECT_TRUE(failed.error.contains("try.txt:2"));
  EXPECT_TRUE(engine_.paused);
  EXPECT_FALSE(engine_.stopped);
  EXPECT_EQ(typo.status, ExecutionStatus::kNotFound);
  EXPECT_TRUE(typo.error.contains("typo.txt:2"));
}

//! A file can run another one, but files that run each other come to an end.
NOLINT_TEST_F(CommandFileTest, FilesCanRunFiles)
{
  Write("outer.txt", "exec inner.txt\n");
  Write("inner.txt", "ngin.pause\n");
  Write("loop.txt", "exec loop.txt\n");

  EXPECT_EQ(Exec("outer.txt").status, ExecutionStatus::kOk);
  EXPECT_TRUE(engine_.paused);
  EXPECT_EQ(Exec("loop.txt").status, ExecutionStatus::kDenied);
}

//! Who cancels a file cancels the line that is running.
NOLINT_TEST_F(CommandFileTest, CancellingAFileCancelsItsLine)
{
  AddForever();
  Write("try.txt", "test.forever\nngin.quit\n");
  RunActive([&]() -> Co<> {
    const auto job
      = dispatcher_.Post(Bind("exec", json { { "path", "try.txt" } }), {});
    co_await Frame();

    EXPECT_TRUE(dispatcher_.Cancel(job));
    co_await Frame();
  });

  const std::string cancelled = to_string(ExecutionStatus::kCancelled);
  EXPECT_THAT(Outcomes(),
    testing::UnorderedElementsAre(testing::Pair("test.forever", cancelled),
      testing::Pair("exec", cancelled)));
  EXPECT_FALSE(engine_.stopped);
}

//! A program can send a line as somebody types it. Each command waits for the
//! one before, is an event of its own, and has its part in the answer.
NOLINT_TEST_F(CommandFileTest, ALineRunsAsInTheConsole)
{
  const auto result = RunLine("ngin.step 2; cmd.jobs",
    { .source = CommandSource::kRemote, .client = "agent" });

  EXPECT_EQ(result.status, ExecutionStatus::kOk) << result.error;
  const std::string ok = to_string(ExecutionStatus::kOk);
  EXPECT_EQ(Outcomes(),
    (std::vector<std::pair<std::string, std::string>> {
      { "ngin.step", ok },
      { "cmd.jobs", ok },
      { "cmd.run", ok },
    }));
  for (const auto& job : Finished()) {
    EXPECT_EQ(job["client"], "agent");
  }
  const auto& told = result.data["commands"];
  ASSERT_EQ(told.size(), 2U);
  EXPECT_EQ(told[0]["command"], "ngin.step");
  EXPECT_EQ(told[0]["status"], ok);
  EXPECT_EQ(told[0]["data"]["ran"], 2);
  EXPECT_EQ(told[1]["command"], "cmd.jobs");
  // As text, the answer is what the console would print.
  EXPECT_EQ(result.output,
    told[0]["output"].get<std::string>() + "\n"
      + told[1]["output"].get<std::string>());
}

//! Nothing of a line runs when a name in it is wrong. When a command fails,
//! what stood before it has run, and the answer has both.
NOLINT_TEST_F(CommandFileTest, ALineEndsWithItsFirstFailure)
{
  const auto typo = RunLine("ngin.pause; ngin.pauze");
  EXPECT_EQ(typo.status, ExecutionStatus::kNotFound);
  EXPECT_FALSE(typo.error.empty());
  EXPECT_FALSE(engine_.paused);

  const auto failed = RunLine("ngin.pause; cmd.cancel 99; ngin.quit");
  EXPECT_EQ(failed.status, ExecutionStatus::kNotFound);
  EXPECT_FALSE(failed.error.empty());
  EXPECT_TRUE(engine_.paused);
  EXPECT_FALSE(engine_.stopped);
  ASSERT_EQ(failed.data["commands"].size(), 2U);
  EXPECT_EQ(failed.data["commands"][1]["error"], failed.error);
}

//! Who calls a line off calls off the command that is running.
NOLINT_TEST_F(CommandFileTest, CancellingALineCancelsItsCommand)
{
  AddForever();
  RunActive([&]() -> Co<> {
    const auto job = dispatcher_.Post(
      Bind("cmd.run", json { { "line", "test.forever; ngin.quit" } }), {});
    co_await Frame();

    EXPECT_TRUE(dispatcher_.Cancel(job));
    co_await Frame();
  });

  const std::string cancelled = to_string(ExecutionStatus::kCancelled);
  EXPECT_THAT(Outcomes(),
    testing::UnorderedElementsAre(testing::Pair("test.forever", cancelled),
      testing::Pair("cmd.run", cancelled)));
  EXPECT_FALSE(engine_.stopped);
}

//! A file that runs itself through a line comes to an end as well.
NOLINT_TEST_F(CommandFileTest, AFileInALineCountsAsAFile)
{
  Write("loop.txt", "cmd.run exec loop.txt\n");

  EXPECT_EQ(Exec("loop.txt").status, ExecutionStatus::kDenied);
}

} // namespace
