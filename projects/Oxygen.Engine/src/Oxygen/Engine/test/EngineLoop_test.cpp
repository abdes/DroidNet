//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "EngineLoop_fixture.h"
#include <asio/post.hpp>

#include <Oxygen/Base/EnumIndexedArray.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Meta/Scripting/ScriptCompileMode.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Engine/Scripting/IScriptCompilationService.h>
#include <Oxygen/Engine/Scripting/IScriptCompiler.h>
#include <Oxygen/Engine/Scripting/ScriptSourceBlob.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedTempDir.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace {

using oxygen::EngineConfig;
using oxygen::observer_ptr;
using oxygen::core::PhaseId;
using oxygen::engine::EngineModule;
using oxygen::engine::FrameContext;
using oxygen::engine::ModulePhaseMask;
using oxygen::engine::ModulePriority;
using std::chrono::microseconds;
using std::chrono::steady_clock;

using namespace std::chrono_literals;

//! Runs the given actions in the phases of a frame.
class ActionModule final : public EngineModule {
  OXYGEN_TYPED(ActionModule)

public:
  using Action = std::function<void(const FrameContext&)>;

  struct Options {
    std::string name;
    ModulePriority priority { 500U };
    Action on_frame_start;
    Action on_gameplay;
    Action on_render;
    Action on_compositing;
    std::function<void()> on_shutdown;
    //! The name of a command that the module registers when it is attached.
    std::string command;
  };

  explicit ActionModule(Options options)
    : options_(std::move(options))
  {
  }

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return options_.name;
  }
  [[nodiscard]] auto GetPriority() const noexcept -> ModulePriority override
  {
    return options_.priority;
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> ModulePhaseMask override
  {
    return oxygen::engine::MakeModuleMask<PhaseId::kFrameStart,
      PhaseId::kGameplay, PhaseId::kPreRender, PhaseId::kRender,
      PhaseId::kCompositing>();
  }

  // Registration only allocates.
  // NOLINTNEXTLINE(bugprone-exception-escape)
  auto RegisterCommands(
    const observer_ptr<oxygen::commands::CommandRegistry> registry) noexcept
    -> void override
  {
    if (options_.command.empty()) {
      return;
    }
    static_cast<void>(registry->Register(oxygen::commands::CommandDefinition {
      .name = options_.command,
      .label = "Probe",
      .help = "A command of a test module",
      .handler = [](const oxygen::commands::CommandArgs&,
                   const oxygen::commands::CommandContext&)
        -> oxygen::commands::CommandResult {
        return oxygen::commands::CommandResult::Success("");
      },
    }));
  }

  // The actions of these tests do not throw here.
  // NOLINTNEXTLINE(bugprone-exception-escape)
  auto OnShutdown() noexcept -> void override
  {
    if (options_.on_shutdown) {
      options_.on_shutdown();
    }
  }

  auto OnFrameStart(const observer_ptr<FrameContext> context) -> void override
  {
    Do(options_.on_frame_start, *context);
  }
  auto OnGameplay(const observer_ptr<FrameContext> context)
    -> oxygen::co::Co<> override
  {
    Do(options_.on_gameplay, *context);
    co_return;
  }
  auto OnRender(const observer_ptr<FrameContext> context)
    -> oxygen::co::Co<> override
  {
    Do(options_.on_render, *context);
    co_return;
  }
  auto OnCompositing(const observer_ptr<FrameContext> context)
    -> oxygen::co::Co<> override
  {
    Do(options_.on_compositing, *context);
    co_return;
  }

private:
  static auto Do(const Action& action, const FrameContext& context) -> void
  {
    if (action) {
      action(context);
    }
  }

  Options options_;
};

//! Tells when the service that holds it is destroyed.
class DepartingCompiler final : public oxygen::scripting::IScriptCompiler {
public:
  explicit DepartingCompiler(std::function<void()> on_destroyed)
    : on_destroyed_(std::move(on_destroyed))
  {
  }
  // The actions of these tests do not throw here.
  // NOLINTNEXTLINE(bugprone-exception-escape)
  ~DepartingCompiler() override { on_destroyed_(); }

  OXYGEN_MAKE_NON_COPYABLE(DepartingCompiler)
  OXYGEN_MAKE_NON_MOVABLE(DepartingCompiler)

  [[nodiscard]] auto Language() const noexcept
    -> oxygen::data::pak::scripting::ScriptLanguage override
  {
    return oxygen::data::pak::scripting::ScriptLanguage::kLuau;
  }
  [[nodiscard]] auto Compile(oxygen::scripting::ScriptSourceBlob /*source*/,
    oxygen::core::meta::scripting::ScriptCompileMode /*mode*/) const
    -> oxygen::scripting::ScriptCompileResult override
  {
    return {};
  }

private:
  std::function<void()> on_destroyed_;
};

auto FrameOf(const FrameContext& context) -> uint64_t
{
  return context.GetFrameSequenceNumber().get();
}

class EngineLoopBehaviorTest : public oxygen::engine::test::EngineLoopTest {
protected:
  auto AddAction(ActionModule::Options options) -> void
  {
    AddModule(std::make_unique<ActionModule>(std::move(options)));
  }

  //! Handed to the engine's compilation service by a test.
  std::shared_ptr<DepartingCompiler> compiler_;
};

//! A frame that is late by more than a period has used up its wait: the next
//! one begins at once.
NOLINT_TEST_F(EngineLoopBehaviorTest, LateFrameIsNotDelayedFurther)
{
  // Arrange: a period of 100 ms, and frames of 250 ms.
  constexpr auto kFramesPerSecond = 10U;
  constexpr auto kPeriod = microseconds { 100ms };
  auto longest_wait = microseconds { 0 };
  AddAction({
    .name = "slow",
    .on_frame_start = [&longest_wait](const FrameContext& context) -> void {
      // The timing in the context is that of the frame before.
      longest_wait
        = (std::max)(longest_wait, context.GetFrameTiming().pacing_duration);
    },
    .on_gameplay
    = [](const FrameContext&) -> void { std::this_thread::sleep_for(250ms); },
  });

  // Act
  Run(EngineConfig { .target_fps = kFramesPerSecond, .frame_count = 4U });

  // Assert
  EXPECT_LT(longest_wait, kPeriod / 2);
}

//! A frame that is early still waits for its period.
NOLINT_TEST_F(EngineLoopBehaviorTest, EarlyFrameWaitsForItsPeriod)
{
  // Arrange
  constexpr auto kFramesPerSecond = 20U;
  constexpr auto kPeriod = microseconds { 50ms };
  auto last_wait = microseconds { 0 };
  AddAction({
    .name = "fast",
    .on_frame_start = [&last_wait](const FrameContext& context) -> void {
      last_wait = context.GetFrameTiming().pacing_duration;
    },
  });

  // Act
  Run(EngineConfig { .target_fps = kFramesPerSecond, .frame_count = 4U });

  // Assert
  EXPECT_GT(last_wait, kPeriod / 2);
}

//! Without a limit, a frame does not wait for any time to pass.
NOLINT_TEST_F(EngineLoopBehaviorTest, FramesWithoutLimitFollowAtOnce)
{
  // Arrange
  constexpr auto kFrames = 100U;
  constexpr auto kShortestSleep = 1ms;
  auto begin = steady_clock::time_point {};
  auto end = steady_clock::time_point {};
  AddAction({
    .name = "watch",
    .on_frame_start = [&](const FrameContext& context) -> void {
      end = steady_clock::now();
      if (FrameOf(context) == 1U) {
        begin = end;
      }
    },
  });

  // Act
  Run(EngineConfig { .frame_count = kFrames });

  // Assert: far less than if each frame had slept once.
  EXPECT_LT(end - begin, kFrames * kShortestSleep / 2);
}

//! What is ready runs before the next frame, however fast the frames are.
NOLINT_TEST_F(EngineLoopBehaviorTest, OthersHaveTheirTurnBetweenTwoFrames)
{
  // Arrange
  constexpr auto kFrames = 50U;
  auto begun = 0U;
  auto done = 0U;
  auto most_waiting = 0U;
  AddAction({
    .name = "busy",
    .on_frame_start = [&](const FrameContext&) -> void {
      most_waiting = (std::max)(most_waiting, begun - done);
      ++begun;
      asio::post(
        GetPlatform().Async().IoContext(), [&done]() -> void { ++done; });
    },
  });

  // Act
  Run(EngineConfig { .frame_count = kFrames });

  // Assert
  EXPECT_EQ(begun, kFrames);
  EXPECT_EQ(most_waiting, 0U);
}

//! The time of a phase is its own: all phases together are not longer than
//! the frame.
NOLINT_TEST_F(EngineLoopBehaviorTest, PhaseTimesDoNotOverlap)
{
  // Arrange: pre-render runs only with a module at the renderer's priority.
  static constexpr auto kRenderTime = 30ms;
  static constexpr auto kCompositingTime = 20ms;
  constexpr auto kTolerance = 5ms;
  auto timing = FrameContext::FrameTiming {};
  AddAction({
    .name = "renderer",
    .priority = oxygen::engine::kRendererModulePriority,
    .on_frame_start = [&timing](const FrameContext& context) -> void {
      timing = context.GetFrameTiming();
    },
    .on_render = [](const FrameContext&) -> void {
      std::this_thread::sleep_for(kRenderTime);
    },
    .on_compositing = [](const FrameContext&) -> void {
      std::this_thread::sleep_for(kCompositingTime);
    },
  });

  // Act
  Run(EngineConfig { .frame_count = 3U });

  // Assert
  EXPECT_LT(timing.stage_timings[PhaseId::kPreRender], kCompositingTime);
  EXPECT_GE(timing.stage_timings[PhaseId::kRender], kRenderTime);
  EXPECT_GE(timing.stage_timings[PhaseId::kCompositing], kCompositingTime);
  auto all_phases = microseconds { 0 };
  for (const auto phase : enum_as_index<PhaseId>) {
    all_phases += timing.stage_timings[phase];
  }
  EXPECT_LT(all_phases, timing.frame_duration + kTolerance);
}

//! The budget of a frame is the period of the frame rate, not cut to whole
//! milliseconds.
NOLINT_TEST_F(EngineLoopBehaviorTest, BudgetIsThePeriodOfTheFrameRate)
{
  // Arrange: 144 frames a second are 6.94 ms each.
  constexpr auto kFramesPerSecond = 144U;
  auto budget = FrameContext::BudgetStats {};
  AddAction({
    .name = "probe",
    .on_frame_start = [&budget](const FrameContext& context) -> void {
      budget = context.GetBudgetStats();
    },
  });

  // Act
  Run(EngineConfig { .target_fps = kFramesPerSecond, .frame_count = 2U });

  // Assert
  EXPECT_GT(budget.cpu_budget, 6900us);
  EXPECT_LT(budget.cpu_budget, 7000us);
  EXPECT_GT(budget.gpu_budget, 6900us);
  EXPECT_LT(budget.gpu_budget, 7000us);
}

//! A module that fails is removed, and its commands go with it: a command
//! must not reach a module that is gone.
NOLINT_TEST_F(EngineLoopBehaviorTest, RemovedModuleTakesItsCommands)
{
  // Arrange
  constexpr std::string_view kCommand = "probe.hello";
  auto known_before = false;
  auto known_after = true;
  AddAction({
    .name = "failing",
    .on_gameplay = [](const FrameContext& context) -> void {
      if (FrameOf(context) == 2U) {
        throw std::runtime_error("the module fails");
      }
    },
    .command = std::string { kCommand },
  });
  AddAction({
    .name = "witness",
    .on_frame_start = [&, this](const FrameContext& context) -> void {
      const auto known = Engine().GetCommands().Find(kCommand) != nullptr;
      if (FrameOf(context) == 2U) {
        known_before = known;
      }
      if (FrameOf(context) == 3U) {
        known_after = known;
      }
    },
  });

  // Act
  Run(EngineConfig { .frame_count = 3U });

  // Assert
  EXPECT_TRUE(known_before);
  EXPECT_FALSE(known_after);
}

//! A game runs twice. The files belong to the first one, and the second one
//! says why it cannot save.
NOLINT_TEST_F(EngineLoopBehaviorTest, WhoMayNotSaveRefusesTheCommandsToo)
{
  const auto folder = oxygen::testing::ScopedTempDir {};
  const auto paths = oxygen::testing::MakeTestPathFinder(folder.Path());
  const auto variables = paths.CVarsArchivePath();
  constexpr auto kOfTheFirst = std::string_view { "of the first one" };
  std::filesystem::create_directories(variables.parent_path());
  std::ofstream(variables) << kOfTheFirst;

  auto results = std::vector<oxygen::commands::CommandResult> {};
  AddAction({
    .name = "person",
    .on_gameplay = [&](const FrameContext& context) -> void {
      if (FrameOf(context) == 1U) {
        for (const auto* const line :
          { "ngin.cvars.save", "ngin.console.history.save" }) {
          results.push_back(Engine().GetConsole().Execute(line));
        }
      }
    },
  });
  // It may not save.
  Run(EngineConfig { .frame_count = 2U }, paths);

  ASSERT_EQ(results.size(), 2U);
  for (const auto& result : results) {
    EXPECT_EQ(result.status, oxygen::commands::ExecutionStatus::kDisabled);
    EXPECT_THAT(result.error, ::testing::HasSubstr("another copy"));
  }
  auto text = std::string {};
  std::getline(std::ifstream(variables), text);
  EXPECT_EQ(text, kOfTheFirst);
  const auto files
    = std::filesystem::directory_iterator(variables.parent_path());
  EXPECT_EQ(std::ranges::distance(files), 1) << "there is no history either";
}

//! When an exception ends the loop, the engine is destroyed without an ordered
//! shutdown. Its modules still find the engine's services when they leave.
NOLINT_TEST_F(
  EngineLoopBehaviorTest, ModulesLeaveBeforeServicesAfterAnException)
{
  // Arrange
  auto departures = std::vector<std::string> {};
  AddAction({
    .name = "breaker",
    .on_frame_start = [this](const FrameContext& context) -> void {
      if (FrameOf(context) == 2U) {
        EXPECT_TRUE(Engine().GetScriptCompilationService().RegisterCompiler(
          std::move(compiler_)));
        GetPlatform().Async().Nursery().Start([] -> oxygen::co::Co<> {
          throw std::logic_error("something beside the engine has failed");
          co_return;
        });
      }
    },
    .on_shutdown = [&departures] -> void { departures.emplace_back("module"); },
  });
  compiler_ = std::make_shared<DepartingCompiler>(
    [&departures] -> void { departures.emplace_back("service"); });

  // Act
  EXPECT_THROW(Run(EngineConfig { .frame_count = 3U }), std::logic_error);
  DestroyEngine();

  // Assert
  EXPECT_EQ(departures, (std::vector<std::string> { "module", "service" }));
}

//! A server has no devices, so it has no input system. Its frames and ticks run
//! all the same, and have no input.
NOLINT_TEST_F(EngineLoopBehaviorTest, RunsWithoutAnInputSystem)
{
  auto frames_without_input = 0;
  AddAction({
    .name = "server",
    .on_frame_start = [this](const FrameContext& context) -> void {
      if (FrameOf(context) == 1U) {
        Engine().UnregisterModule("InputSystem");
      }
    },
    .on_gameplay = [&](const FrameContext& context) -> void {
      frames_without_input += context.GetInputSnapshot() == nullptr ? 1 : 0;
    },
  });

  Run(EngineConfig { .frame_count = 3U });

  EXPECT_EQ(frames_without_input, 3);
}

} // namespace
