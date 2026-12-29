//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/BackendModule.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/Internal/PersistenceLock.h>
#include <Oxygen/Host/RunHost.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

using oxygen::AsyncEngine;
using oxygen::PathFinder;
using oxygen::PathFinderConfig;
using oxygen::WorkspaceFolder;
using oxygen::commands::ExecutionStatus;
using oxygen::host::HostConfig;
using oxygen::host::HostContext;
using oxygen::host::PersistenceLock;
using oxygen::host::RunHost;
using oxygen::testing::ScopedLogCapture;

constexpr auto kFrameRate = std::string_view { "ngin.target_fps" };

//! A module that does not start.
class BrokenModule final : public oxygen::engine::EngineModule {
  OXYGEN_TYPED(BrokenModule)

public:
  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "Broken";
  }
  [[nodiscard]] auto GetPriority() const noexcept
    -> oxygen::engine::ModulePriority override
  {
    return oxygen::engine::kModulePriorityHighest;
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> oxygen::engine::ModulePhaseMask override
  {
    return 0U;
  }
  [[nodiscard]] auto OnAttached(
    oxygen::observer_ptr<oxygen::IAsyncEngine> /*engine*/) noexcept
    -> bool override
  {
    return false;
  }
};

//! Runs whole programs of one frame, without a window, for a user whose data
//! folder is the test's directory.
class RunHostTest : public oxygen::testing::TempDirTest {
protected:
  //! A program, before it runs.
  struct Program {
    PathFinder path_finder;
    HostConfig config;
  };

  //! What the calls of `HostLifetime` have told, in their order.
  class Diary {
  public:
    //! Follows the program from now on.
    auto Follow(Program& program) -> void
    {
      auto& lifetime = program.config.lifetime;
      lifetime.stop = stop_.get_token();
      lifetime.on_started = [this] -> void { Write("started"); };
      lifetime.on_stopping = [this] -> void { Write("stopping"); };
      lifetime.on_failed = [this](const std::string_view reason) -> void {
        Write("failed: " + std::string(reason));
      };
    }

    auto Write(std::string entry) -> void
    {
      entries_.push_back(std::move(entry));
    }
    auto Stop() -> void { stop_.request_stop(); }
    [[nodiscard]] auto Entries() const -> const std::vector<std::string>&
    {
      return entries_;
    }

  private:
    std::stop_source stop_;
    std::vector<std::string> entries_;
  };

  [[nodiscard]] auto Harbour() const -> Program
  {
    return HarbourIn(PathFinderConfig::DefaultWorkspace("Harbour"));
  }

  [[nodiscard]] auto HarbourIn(const std::filesystem::path& workspace) const
    -> Program
  {
    auto config = HostConfig {};
    config.platform.headless = true;
    config.backend = oxygen::graphics::BackendType::kHeadless;
    config.engine.application.name = "Harbour";
    config.engine.frame_count = 1U;
    return {
      .path_finder = PathFinder {
        PathFinderConfig::Create()
          .WithUserDataFolder(TempDir())
          .WithWorkspace(workspace)
          .BuildShared(),
        TempDir(),
      },
      .config = std::move(config),
    };
  }

  //! Runs the program; `use` is what happens in it.
  static auto Run(Program program, const std::function<void(AsyncEngine&)>& use)
    -> void
  {
    auto was_used = false;
    const auto exit_code
      = RunHost(program.path_finder, std::move(program.config),
        [&](AsyncEngine& engine, HostContext&) -> void {
          was_used = true;
          use(engine);
        });
    EXPECT_EQ(exit_code, EXIT_SUCCESS);
    EXPECT_TRUE(was_used);
  }

  //! The exit code of the program with these modules.
  static auto ExitCodeWith(Program program,
    const oxygen::host::RegisterModules& register_modules) -> int
  {
    return RunHost(
      program.path_finder, std::move(program.config), register_modules);
  }

  static auto SetFrameRate(AsyncEngine& engine, const std::int64_t rate) -> void
  {
    EXPECT_EQ(engine.GetConsole()
                .Execute(std::string(kFrameRate) + " " + std::to_string(rate))
                .status,
      ExecutionStatus::kOk);
  }

  static auto ExpectFrameRate(
    const AsyncEngine& engine, const std::int64_t rate) -> void
  {
    auto value = std::int64_t { -1 };
    EXPECT_TRUE(engine.GetConsole().TryGetCVarValue(kFrameRate, value));
    EXPECT_EQ(value, rate);
  }

  //! What a run of the program finds when it starts.
  static auto ExpectSavedFrameRate(Program program, const std::int64_t rate)
    -> void
  {
    Run(std::move(program), [rate](const AsyncEngine& engine) -> void {
      ExpectFrameRate(engine, rate);
    });
  }
};

//! The engine has the workspace that the program has named.
NOLINT_TEST_F(RunHostTest, TheEngineHasTheWorkspaceOfTheProgram)
{
  Run(HarbourIn("Fight Club Studio/Harbour"),
    [this](const AsyncEngine& engine) -> void {
      EXPECT_EQ(engine.GetPathFinder().Workspace().Root(),
        TempDir() / "Fight Club Studio" / "Harbour");
    });
}

NOLINT_TEST_F(RunHostTest, WhatSomebodyChangesIsThereTheNextTime)
{
  Run(Harbour(), [](AsyncEngine& engine) -> void { SetFrameRate(engine, 30); });

  ExpectSavedFrameRate(Harbour(), 30);
}

//! A run in another workspace starts with the usual values, and leaves the
//! usual workspace as it is.
NOLINT_TEST_F(RunHostTest, AnotherWorkspaceIsSeparate)
{
  const auto other = TempDir() / "run-17";
  Run(Harbour(), [](AsyncEngine& engine) -> void { SetFrameRate(engine, 30); });

  Run(HarbourIn(other), [](AsyncEngine& engine) -> void {
    ExpectFrameRate(engine, 0);
    SetFrameRate(engine, 60);
  });

  ExpectSavedFrameRate(Harbour(), 30);
  ExpectSavedFrameRate(HarbourIn(other), 60);
}

//! A variable that is set at the start counts for this run, and is not saved.
NOLINT_TEST_F(RunHostTest, AStartupVariableCountsForOneRun)
{
  Run(Harbour(), [](AsyncEngine& engine) -> void { SetFrameRate(engine, 30); });

  auto benchmark = Harbour();
  benchmark.config.startup_cvars.Set(std::string(kFrameRate), "120");
  Run(std::move(benchmark),
    [](const AsyncEngine& engine) -> void { ExpectFrameRate(engine, 120); });

  ExpectSavedFrameRate(Harbour(), 30);
}

NOLINT_TEST_F(RunHostTest, TheSettingsAreLockedWhileAProgramRuns)
{
  auto settings = std::filesystem::path {};
  Run(Harbour(), [&settings](const AsyncEngine& engine) -> void {
    settings
      = engine.GetPathFinder().Workspace().Folder(WorkspaceFolder::kSettings);
    EXPECT_FALSE(PersistenceLock(settings).IsOwner());
  });

  EXPECT_TRUE(PersistenceLock(settings).IsOwner());
}

//! A second copy has the settings of the first, and does not save its own.
NOLINT_TEST_F(RunHostTest, ASecondCopyReadsTheSettingsAndSavesNone)
{
  auto settings = std::filesystem::path {};
  Run(Harbour(), [&settings](AsyncEngine& engine) -> void {
    settings
      = engine.GetPathFinder().Workspace().Folder(WorkspaceFolder::kSettings);
    SetFrameRate(engine, 30);
  });

  {
    const auto first_copy = PersistenceLock(settings);
    ASSERT_TRUE(first_copy.IsOwner());
    Run(Harbour(), [](AsyncEngine& engine) -> void {
      ExpectFrameRate(engine, 30);
      SetFrameRate(engine, 60);
    });
  }

  ExpectSavedFrameRate(Harbour(), 30);
}

NOLINT_TEST_F(RunHostTest, ADeletedWorkspaceStartsWithTheUsualValues)
{
  Run(Harbour(), [](AsyncEngine& engine) -> void { SetFrameRate(engine, 30); });
  std::filesystem::remove_all(TempDir() / "Oxygen");

  ExpectSavedFrameRate(Harbour(), 0);
}

//! A program runs, and says that it ended well, although it cannot save.
NOLINT_TEST_F(RunHostTest, AProgramRunsWithoutAFolderToWriteIn)
{
  const auto file = TempPath("a-file");
  std::ofstream(file) << "not a folder";

  Run(HarbourIn(file / "Harbour"),
    [](AsyncEngine& engine) -> void { SetFrameRate(engine, 30); });
}

//! What the host has of its own is there before the modules of the program.
NOLINT_TEST_F(RunHostTest, TheModulesFindEverythingInPlace)
{
  const auto exit_code = ExitCodeWith(
    Harbour(), [](AsyncEngine& engine, const HostContext& host) -> void {
      EXPECT_EQ(host.engine.get(), &engine);
      EXPECT_NE(host.platform, nullptr);
      EXPECT_FALSE(host.gfx_weak.expired());
      EXPECT_NE(host.input_system, nullptr);
      EXPECT_NE(host.commands, nullptr);
      EXPECT_NE(host.events, nullptr);
      EXPECT_NE(host.nursery, nullptr);
    });

  EXPECT_EQ(exit_code, EXIT_SUCCESS);
}

//! A program that fails says so with its exit code. All of it is brought down,
//! so another one can start.
NOLINT_TEST_F(RunHostTest, AFailureIsAnExitCode)
{
  {
    const auto errors
      = ScopedLogCapture { "AFailureIsAnExitCode", loguru::Verbosity_ERROR };
    EXPECT_EQ(ExitCodeWith(Harbour(),
                [](AsyncEngine&, HostContext&) -> void {
                  throw std::runtime_error("no harbour");
                }),
      EXIT_FAILURE);
    EXPECT_FALSE(errors.Messages().empty());
  }

  Run(Harbour(), [](const AsyncEngine&) -> void { });
}

//! The same for a module that the program needs, and that does not start.
NOLINT_TEST_F(RunHostTest, ARequiredModuleThatDoesNotStartEndsTheProgram)
{
  {
    const auto errors
      = ScopedLogCapture { "ARequiredModule", loguru::Verbosity_ERROR };
    EXPECT_EQ(ExitCodeWith(Harbour(),
                [](AsyncEngine& engine, HostContext&) -> void {
                  oxygen::host::RegisterRequiredModule(
                    engine, std::make_unique<BrokenModule>());
                }),
      EXIT_FAILURE);
    EXPECT_FALSE(errors.Messages().empty());
  }

  Run(Harbour(), [](const AsyncEngine&) -> void { });
}

//! Who runs a program on a thread of its own is told when it has started and
//! when it ends, and ends it from another thread.
NOLINT_TEST_F(RunHostTest, AnotherThreadEndsTheProgram)
{
  auto program = Harbour();
  program.config.engine.frame_count = 0U;
  auto diary = Diary {};
  diary.Follow(program);
  auto other = std::jthread {};
  program.config.lifetime.on_started = [&] -> void {
    diary.Write("started");
    other = std::jthread([&diary] -> void { diary.Stop(); });
  };

  const auto exit_code = ExitCodeWith(std::move(program),
    [&diary](AsyncEngine&, HostContext&) -> void { diary.Write("modules"); });

  EXPECT_EQ(exit_code, EXIT_SUCCESS);
  EXPECT_EQ(diary.Entries(),
    (std::vector<std::string> { "modules", "started", "stopping" }));
}

//! A program that is stopped before its start is over has never started, and
//! that is no failure.
NOLINT_TEST_F(RunHostTest, AStopWhileItStartsIsNoFailure)
{
  auto early = Harbour();
  auto before = Diary {};
  before.Follow(early);
  before.Stop();
  EXPECT_EQ(ExitCodeWith(std::move(early),
              [&before](AsyncEngine&, HostContext&) -> void {
                before.Write("modules");
              }),
    EXIT_SUCCESS);
  EXPECT_TRUE(before.Entries().empty());

  auto late = Harbour();
  late.config.engine.frame_count = 0U;
  auto meanwhile = Diary {};
  meanwhile.Follow(late);
  EXPECT_EQ(
    ExitCodeWith(std::move(late),
      [&meanwhile](AsyncEngine&, HostContext&) -> void { meanwhile.Stop(); }),
    EXIT_SUCCESS);
  EXPECT_TRUE(meanwhile.Entries().empty());

  Run(Harbour(), [](const AsyncEngine&) -> void { });
}

//! A failure tells its reason, when everything is released: another program can
//! start right there.
NOLINT_TEST_F(RunHostTest, AFailureTellsItsReason)
{
  auto program = Harbour();
  auto diary = Diary {};
  diary.Follow(program);
  program.config.lifetime.on_failed
    = [&](const std::string_view reason) -> void {
    diary.Write(std::string(reason));
    Run(Harbour(), [](const AsyncEngine&) -> void { });
  };

  {
    const auto errors
      = ScopedLogCapture { "AFailureTells", loguru::Verbosity_ERROR };
    EXPECT_EQ(ExitCodeWith(std::move(program),
                [](AsyncEngine&, HostContext&) -> void {
                  throw std::runtime_error("no harbour");
                }),
      EXIT_FAILURE);
  }

  EXPECT_EQ(diary.Entries(), std::vector<std::string> { "no harbour" });
}

//! Nobody can come into a program that has not asked for remote control.
NOLINT_TEST_F(RunHostTest, WithoutControlThereIsNoDoor)
{
  const auto exit_code = ExitCodeWith(
    Harbour(), [](const AsyncEngine& engine, const HostContext& host) -> void {
      EXPECT_EQ(host.control_server, nullptr);
      EXPECT_FALSE(
        std::filesystem::exists(engine.GetPathFinder().ControlFolder()));
    });

  EXPECT_EQ(exit_code, EXIT_SUCCESS);
}

//! A mistyped variable does not stop the program, and does not go unnoticed.
NOLINT_TEST_F(RunHostTest, AStartupVariableThatDoesNotExistIsAWarning)
{
  auto program = Harbour();
  program.config.startup_cvars.Set("ngin.targt_fps", "120");

  const auto warnings
    = ScopedLogCapture { "AStartupVariable", loguru::Verbosity_WARNING };
  Run(std::move(program), [](const AsyncEngine&) -> void { });

  EXPECT_FALSE(warnings.Messages().empty());
}

//! A capture of the graphics card is saved in the workspace, unless it has a
//! place already.
NOLINT_TEST_F(RunHostTest, GpuCapturesGoToTheWorkspace)
{
  const auto capture_file = [](const Program& program) -> std::string {
    auto file = std::string {};
    Run(program, [&file](const AsyncEngine& engine) -> void {
      file
        = engine.GetEngineConfig().graphics.frame_capture.capture_file_template;
    });
    return file;
  };
  auto program = Harbour();
  auto& capture = program.config.engine.graphics.frame_capture;
  capture.provider = oxygen::FrameCaptureProvider::kRenderDoc;

  EXPECT_EQ(std::filesystem::path(capture_file(program)).parent_path(),
    TempDir() / "Oxygen" / "games" / "Harbour" / "captures");

  capture.capture_file_template = "elsewhere/frame";
  EXPECT_EQ(capture_file(program), "elsewhere/frame");
}

} // namespace
