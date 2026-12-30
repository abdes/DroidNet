//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "ScriptingModule_slot_helpers.h"

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/test/ScriptingModule_test_fixture.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>

namespace oxygen::scripting::test {

namespace {

  using commands::CommandResult;
  using commands::ExecutionStatus;
  using ::testing::AllOf;
  using ::testing::HasSubstr;
  using ::testing::StartsWith;

  auto CountOf(const std::string_view text, const std::string_view part)
    -> std::size_t
  {
    auto count = std::size_t { 0 };
    for (auto at = text.find(part); at != std::string_view::npos;
      at = text.find(part, at + part.size())) {
      ++count;
    }
    return count;
  }

  //! Runs console lines while the frames go on, as the dispatcher does.
  class ScriptCommandsTest : public ScriptingModuleTest {
  protected:
    auto SetUp() -> void override
    {
      ASSERT_TRUE(AttachModuleThatEmits(module_));
      module_.RegisterCommands(observer_ptr { &FakeEngine().GetCommands() });
      module_.RegisterConsoleBindings(
        observer_ptr { &FakeEngine().GetConsole() });
    }

    //! Runs \p source on a node with the name `script-node`.
    auto UseScript(const std::string_view source) -> void
    {
      const auto executable = CompileSlotExecutable(source, SlotTestHash(1));
      ASSERT_NE(executable, nullptr);
      scene_ = MakeSceneWithExecutableSlot("commands", executable);
      ASSERT_NE(scene_, nullptr);
      frame_.SetScene(observer_ptr { scene_.get() });
    }

    auto SetTimeLimit(const std::chrono::milliseconds limit) -> void
    {
      auto& console = FakeEngine().GetConsole();
      const auto set = console.Execute(
        "scripting.time_limit_ms " + std::to_string(limit.count()));
      ASSERT_EQ(set.status, ExecutionStatus::kOk) << set.error;
      module_.ApplyConsoleCVars(observer_ptr { &console });
    }

    auto RunFrames(int count) -> co::Co<>
    {
      const auto frame = observer_ptr { &frame_ };
      while (count-- > 0) {
        module_.OnFrameStart(frame);
        co_await module_.OnFixedSimulation(frame);
        co_await module_.OnGameplay(frame);
        co_await module_.OnSceneMutation(frame);
        module_.OnFrameEnd(frame);
      }
    }

    auto Run(const std::string_view line, const int frames = 2) -> CommandResult
    {
      auto parsed = FakeEngine().GetConsole().Parse(line);
      if (!parsed) {
        return parsed.error();
      }
      auto result = std::optional<CommandResult> {};
      auto loop = co::testing::TestEventLoop {};
      co::Run(loop, [&]() -> co::Co<> {
        co_await co::AllOf(
          [&]() -> co::Co<> {
            result = co_await FakeEngine().GetCommands().Run(
              parsed.value().front(), {});
          },
          [&]() -> co::Co<> {
            // The command starts before the frames.
            co_await loop.Sleep(std::chrono::milliseconds { 1 });
            co_await RunFrames(frames);
          });
      });
      // The loop ends when there is one.
      // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
      return result.value();
    }

    auto Module() -> ScriptingModule& { return module_; }
    auto Frame() -> engine::FrameContext& { return frame_; }

  private:
    std::shared_ptr<scene::Scene> scene_;
    engine::FrameContext frame_;
    ScriptingModule module_ { kDefaultTestPriority };
  };

} // namespace

//! A value is shown without `return`, and quotes and semicolons arrive.
NOLINT_TEST_F(ScriptCommandsTest, RunShowsValuesAndKeepsWhatItDefines)
{
  EXPECT_EQ(Run("scripting.run 1 + 2").output, "3");
  EXPECT_EQ(Run(R"(scripting.run "a;b" .. 'c' -- # text)").output, "\"a;bc\"");
  EXPECT_EQ(Run("scripting.run count = 5; other = { 1, x = 2 }").output, "");
  EXPECT_EQ(Run("scripting.run count, other").output, "5, { 1, x = 2 }");
  EXPECT_EQ(
    Run("scripting.run vector.create(1, 2.5, 3)").output, "(1, 2.5, 3)");

  EXPECT_EQ(
    Run("scripting.run local =").status, ExecutionStatus::kInvalidArguments);
  const auto failed = Run("scripting.run oxygen.math.normalize_angle_deg('x')");
  EXPECT_EQ(failed.status, ExecutionStatus::kError);
  EXPECT_THAT(failed.error, HasSubstr("oxygen.math.normalize_angle_deg"));
}

//! An endless loop ends with an error, also one that catches errors, and the
//! machine can still be used.
NOLINT_TEST_F(ScriptCommandsTest, EndlessTextIsStopped)
{
  SetTimeLimit(std::chrono::milliseconds { 40 });
  for (const auto* const text : {
         "scripting.run while true do end",
         "scripting.run while true do pcall(function() while true do end end) "
         "end",
         "scripting.run local co = coroutine.wrap(function() while true do end "
         "end) co()",
       }) {
    const auto stopped = Run(text);
    EXPECT_EQ(stopped.status, ExecutionStatus::kError) << text;
    EXPECT_THAT(stopped.error,
      AllOf(
        HasSubstr("console:1:"), HasSubstr("did not come back within 40 ms")));
  }
  EXPECT_EQ(Run("scripting.run 1").output, "1");
}

//! A script of the scene that is stuck is stopped like after another error, and
//! runs again when it is restarted.
NOLINT_TEST_F(ScriptCommandsTest, EndlessHookStopsItsInstanceOnly)
{
  SetTimeLimit(std::chrono::milliseconds { 40 });
  UseScript(R"lua(
local script = oxygen.script {}
function script.on_gameplay(self)
  while not _G.may_go do end
  self.ran = true
end
return script
)lua");
  auto loop = co::testing::TestEventLoop {};
  co::Run(loop, RunFrames(2));

  EXPECT_THAT(Run("scripting.list 1").output, HasSubstr("stopped by an error"));

  const auto freed = Module().ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { "_G.may_go = true" },
  });
  ASSERT_TRUE(freed.ok) << freed.message;
  const auto restarted = Run("scripting.restart script-node");
  EXPECT_EQ(restarted.output, "Restarted node \"script-node\", slot 1");
  ASSERT_EQ(restarted.data.size(), 1U);
  EXPECT_EQ(restarted.data[0]["node"], "script-node");
  EXPECT_THAT(
    Run("scripting.inspect script-node").output, HasSubstr("ran = true"));
}

//! The variables of the file are shown too: that is where most scripts keep
//! their state.
NOLINT_TEST_F(ScriptCommandsTest, InspectShowsFieldsAndVariables)
{
  UseScript(R"lua(
local script = oxygen.script {}
local angle = 0
local turns = { 1, 2 }
function script.on_start(self)
  self.speed = 2.5
  self.itself = { self }
end
function script.on_gameplay(self)
  angle += 1
  turns[1] = angle
end
return script
)lua");
  static_cast<void>(Run("scripting.run 1", 3));

  // The name of a node may be only a part, and in other letters.
  const auto shown = Run("scripting.inspect SCRIPT", 0);

  EXPECT_EQ(shown.status, ExecutionStatus::kOk) << shown.error;
  EXPECT_THAT(shown.output,
    AllOf(HasSubstr("self.speed = 2.5"), HasSubstr("self.itself = { {...} }"),
      HasSubstr("self.node = "), HasSubstr("local angle = 3"),
      HasSubstr("local turns = { 3, 2 }")));

  const auto unknown = Run("scripting.inspect scrpt-node", 0);
  EXPECT_EQ(unknown.status, ExecutionStatus::kError);
  EXPECT_THAT(unknown.error, HasSubstr("Did you mean 'script-node'?"));
}

//! Measuring ends by itself, and only one command can measure.
NOLINT_TEST_F(ScriptCommandsTest, MeasuresForSomeFrames)
{
  UseScript(R"lua(
local script = oxygen.script {}
function script.on_gameplay(self)
  local sum = 0
  for i = 1, 2000 do
    sum += oxygen.math.normalize_angle_deg(i)
  end
  self.sum = sum
end
return script
)lua");

  const auto list = Run("scripting.list 3", 4);
  EXPECT_THAT(list.output,
    AllOf(HasSubstr("1 script(s)"), HasSubstr("node \"script-node\", slot 1"),
      HasSubstr("running")));

  EXPECT_EQ(list.data["count"], 1);
  EXPECT_EQ(list.data["scripts"][0]["node"], "script-node");
  EXPECT_EQ(list.data["scripts"][0]["state"], "running");

  const auto profile = Run("scripting.profile 3", 4);
  EXPECT_THAT(profile.output,
    AllOf(HasSubstr("in on_gameplay"),
      HasSubstr("2000.0  oxygen.math.normalize_angle_deg")));
  EXPECT_EQ(profile.data["lines"][0]["function"], "on_gameplay");
  EXPECT_EQ(profile.data["api_calls"][0]["function"],
    "oxygen.math.normalize_angle_deg");
  EXPECT_EQ(profile.data["api_calls"][0]["calls_per_frame"], 2000.0);

  static_cast<void>(Run("scripting.run text = 'kept'"));
  const auto memory = Run("scripting.memory true", 0);
  EXPECT_THAT(memory.output,
    AllOf(
      HasSubstr("KiB in all"), HasSubstr("(shared)"), HasSubstr("(console)")));
  EXPECT_GT(memory.data["bytes"], 0);
  EXPECT_FALSE(memory.data["scripts"].empty());
}

//! What a session leaves unfinished ends with it.
NOLINT_TEST_F(ScriptCommandsTest, WaitingCommandsEndWithTheSession)
{
  auto& registry = FakeEngine().GetCommands();
  auto parsed = FakeEngine().GetConsole().Parse("scripting.list 100");
  ASSERT_TRUE(parsed.has_value());
  auto result = std::optional<CommandResult> {};
  auto loop = co::testing::TestEventLoop {};
  co::Run(loop, [&]() -> co::Co<> {
    co_await co::AllOf(
      [&]() -> co::Co<> {
        result = co_await registry.Run(parsed.value().front(), {});
      },
      [&]() -> co::Co<> {
        co_await loop.Sleep(std::chrono::milliseconds { 1 });
        co_await RunFrames(1);
        Module().OnSessionEnd(observer_ptr<IAsyncEngine> { &FakeEngine() });
      });
  });
  if (!result) {
    FAIL() << "the command has no result";
  }
  EXPECT_EQ(result->status, ExecutionStatus::kCancelled);
  EXPECT_EQ(Run("scripting.list 1").status, ExecutionStatus::kOk);
}

//! A trace shows who calls and with what. A loop cannot flood it, and to write
//! an object does not call what is traced.
NOLINT_TEST_F(ScriptCommandsTest, TraceIsShortWhateverScriptsDo)
{
  // Tests log only warnings, and a trace is information.
  const auto usual_verbosity
    = std::exchange(loguru::g_global_verbosity, loguru::Verbosity_INFO);
  const ScopeGuard restore([usual_verbosity]() noexcept -> void {
    loguru::g_global_verbosity = usual_verbosity;
  });
  const auto log = oxygen::testing::ScopedLogCapture {};

  EXPECT_EQ(Run("scripting.trace oxygen. 60 5").status, ExecutionStatus::kOk);
  static_cast<void>(
    Run("scripting.run local q = oxygen.math.quat(0, 0, 0, 1) "
        "for i = 1, 5000 do oxygen.math.normalize_angle_deg(i) "
        "oxygen.math.quat_normalize(q) oxygen.math.is_finite(q) end"));

  const auto text = log.Text();
  EXPECT_THAT(
    text, HasSubstr("oxygen.math.normalize_angle_deg(1) at console:1"));
  EXPECT_THAT(text, HasSubstr("oxygen.math.quat_normalize(Quat)"));
  EXPECT_EQ(CountOf(text, "oxygen.math.normalize_angle_deg(4)"), 0U);
  // The calls, the end, and how often each place called.
  EXPECT_LE(CountOf(text, "[trace]"), 11U);
  EXPECT_THAT(text, HasSubstr("[trace] ended"));
}

//! The API describes itself, and events show who listens.
NOLINT_TEST_F(ScriptCommandsTest, ShowsTheApiAndTheEvents)
{
  const auto clamp = Run("scripting.api normalize_angle_deg", 0);
  EXPECT_THAT(clamp.output, StartsWith("oxygen.math.normalize_angle_deg: ("));
  EXPECT_EQ(clamp.data["found"][0]["name"], "oxygen.math.normalize_angle_deg");
  EXPECT_FALSE(clamp.data["found"][0]["comment"].empty());
  EXPECT_THAT(Run("scripting.api Light.range", 0).output,
    HasSubstr("Light.range: number"));
  EXPECT_EQ(Run("scripting.api xyzzy", 0).status, ExecutionStatus::kError);

  UseScript(R"lua(
local script = oxygen.script {}
function script.on_start(_self)
  oxygen.events.on("app.crate_landed", function() end)
  oxygen.events.test_emit("app.crate_landed")
  oxygen.events.test_emit("app.crate_lnded")
end
return script
)lua");
  auto loop = co::testing::TestEventLoop {};
  co::Run(loop, RunFrames(2));
  const auto events = Run("scripting.events crate", 0).output;
  EXPECT_THAT(events,
    StartsWith("app.crate_landed: heard 1 time(s), failed 0\n"
               "    node \"script-node\", slot 1  "));
  EXPECT_THAT(events,
    HasSubstr("app.crate_lnded: heard 0 time(s), failed 0\n"
              "    nobody listens\n"));
}

//! A mistake in a listener that the console makes ends only the listeners of
//! the console. It does not count as a failure of the module, which the engine
//! would remove.
NOLINT_TEST_F(ScriptCommandsTest, FailingConsoleListenerHarmsNobody)
{
  static_cast<void>(
    Run("scripting.run oxygen.events.on('frame.start', "
        "function() error('typo') end, { phase = 'frame_start' })",
      1));
  EXPECT_THAT(Run("scripting.events frame.start", 0).output,
    HasSubstr("the console, only in frame_start\n"));

  static_cast<void>(Run("scripting.run 1"));

  const auto errors = Frame().GetErrors();
  ASSERT_EQ(errors.size(), 1U);
  EXPECT_EQ(errors.front().kind, engine::FrameErrorKind::kContentFailure);
  EXPECT_THAT(errors.front().message, HasSubstr("typo"));

  // The console can make listeners again.
  EXPECT_EQ(Run("scripting.run oxygen.events.on('app.again', function() end)"
                ".connected")
              .output,
    "true");
}

} // namespace oxygen::scripting::test
