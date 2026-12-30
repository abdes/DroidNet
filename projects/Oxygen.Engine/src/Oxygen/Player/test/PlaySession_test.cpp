//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <ios>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/BackendModule.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/RunHost.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/Player/LaunchFile.h>
#include <Oxygen/Player/PlayerModule.h>
#include <Oxygen/Player/Protocol/EventPublisher.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>
#include <Oxygen/Testing/TempDirTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace {

using oxygen::AsyncEngine;
using oxygen::observer_ptr;
using oxygen::commands::CommandResult;
using oxygen::commands::ExecutionStatus;
using oxygen::host::HostConfig;
using oxygen::host::HostContext;
using oxygen::player::EventPublisher;
using oxygen::player::LaunchFile;
using oxygen::player::PlayerModule;
using oxygen::testing::ScopedLogCapture;

namespace co = oxygen::co;

using StateNames = std::vector<std::string>;

//! What a launcher does with a player that runs.
class Launcher final {
public:
  explicit Launcher(HostContext& host)
    : host_(&host)
  {
  }

  [[nodiscard]] auto Play() const -> co::Co<CommandResult>
  {
    return Run("ngin.session.begin");
  }
  [[nodiscard]] auto Stop() const -> co::Co<CommandResult>
  {
    return Run("ngin.session.end");
  }

  //! The states of the `lifecycle` events, oldest first.
  [[nodiscard]] auto States() const -> StateNames
  {
    auto states = StateNames {};
    const auto topics = std::vector<std::string> { "lifecycle" };
    for (const auto& event : host_->events->Since({}, topics).events) {
      states.push_back(event.data["state"].get<std::string>());
    }
    return states;
  }

  //! Waits until as many sessions have ended.
  [[nodiscard]] auto SessionsEnded(const std::ptrdiff_t count) const -> co::Co<>
  {
    while (std::ranges::count(States(), "session_ended") < count) {
      co_await host_->commands->NextFrame();
    }
  }

private:
  [[nodiscard]] auto Run(const std::string_view command) const
    -> co::Co<CommandResult>
  {
    auto invocation = host_->engine->GetCommands().BindJson(
      command, nlohmann::json::object());
    return host_->commands->Run(std::move(invocation).value(), {});
  }

  observer_ptr<HostContext> host_;
};

using Story = std::function<co::Co<>(Launcher)>;

//! Runs whole players without a window. Their launch file names content that
//! does not exist, so each session that begins fails.
class PlaySessionTest : public oxygen::testing::TempDirTest {
protected:
  void SetUp() override { WriteLaunchFile(kLaunchFile); }

  auto WriteLaunchFile(const std::string_view text) const -> void
  {
    std::ofstream(TempDir() / "launch.json", std::ios::binary) << text;
  }

  //! Starts a player, and ends it when `story` is over.
  auto Run(const Story& story) const -> void
  {
    // The failures are what the tests are about.
    const auto errors
      = ScopedLogCapture { "PlaySessionTest", loguru::Verbosity_WARNING };
    auto config = HostConfig {};
    config.platform.headless = true;
    config.backend = oxygen::graphics::BackendType::kHeadless;
    config.engine.application.name = "Player";
    config.engine.enable_asset_loader = true;
    // A story that does not end is over after a while.
    config.engine.frame_count = kMaxFrames;
    config.startup_cvars.Set("ngin.target_fps", "1000");

    auto is_over = false;
    const auto exit_code
      = RunHost(oxygen::testing::MakeTestPathFinder(TempDir()),
        std::move(config), [&](AsyncEngine& engine, HostContext& host) -> void {
          AddModules(engine, host);
          host.nursery->Start([&] -> co::Co<> {
            co_await story(Launcher(host));
            is_over = true;
            engine.Stop();
          });
        });

    EXPECT_EQ(exit_code, EXIT_SUCCESS);
    EXPECT_TRUE(is_over);
  }

  static constexpr auto kLaunchFile = std::string_view { R"({
    "schema_version": 5,
    "mounts": ["cooked"],
    "scene": "/Scenes/Harbour.oscene"
  })" };

private:
  static constexpr std::uint32_t kMaxFrames = 20'000U;

  auto AddModules(AsyncEngine& engine, HostContext& host) const -> void
  {
    oxygen::host::RegisterRequiredModule(engine,
      std::make_unique<oxygen::scripting::ScriptingModule>(
        oxygen::engine::kScriptingModulePriority));
    oxygen::host::RegisterRequiredModule(engine,
      std::make_unique<oxygen::physics::PhysicsModule>(
        oxygen::engine::kPhysicsModulePriority));
    oxygen::host::RegisterRequiredModule(engine,
      std::make_unique<PlayerModule>(host,
        LaunchFile(TempDir() / "launch.json"), "Player",
        std::make_shared<EventPublisher>(observer_ptr { host.events.get() })));
  }
};

//! The start is a "play" like any other. The player stays when it fails.
NOLINT_TEST_F(PlaySessionTest, ThePlayerPlaysWhenItStarts)
{
  Run([](const Launcher launcher) -> co::Co<> {
    co_await launcher.SessionsEnded(1);

    EXPECT_EQ(launcher.States(),
      (StateNames { "session_started", "scene_failed", "session_ended" }));
  });
}

//! Whoever plays is told why the scene cannot be seen, and told it once.
NOLINT_TEST_F(PlaySessionTest, PlayIsAnsweredWithTheFailure)
{
  Run([](const Launcher launcher) -> co::Co<> {
    co_await launcher.SessionsEnded(1);

    const auto answer = co_await launcher.Play();

    EXPECT_EQ(answer.status, ExecutionStatus::kError);
    EXPECT_FALSE(answer.error.empty());
    EXPECT_EQ(answer.data["state"], "scene_failed");
    EXPECT_EQ(answer.data["code"], "player.launch.content_missing");
    EXPECT_FALSE(answer.data.contains("message"));
  });
}

//! A player can be used all day: each session is told from its start to its
//! end, also after one that has failed.
NOLINT_TEST_F(PlaySessionTest, ItPlaysAgainAfterAFailure)
{
  Run([](const Launcher launcher) -> co::Co<> {
    co_await launcher.SessionsEnded(1);
    static_cast<void>(co_await launcher.Play());
    co_await launcher.SessionsEnded(2);

    EXPECT_EQ(launcher.States(),
      (StateNames { "session_started", "scene_failed", "session_ended",
        "session_started", "scene_failed", "session_ended" }));
  });
}

//! "Stop" can come before the session has begun. "Play" is answered all the
//! same, and nobody is told of a session that never was.
NOLINT_TEST_F(PlaySessionTest, PlayIsAnsweredWhenItIsStoppedAtOnce)
{
  Run([](const Launcher launcher) -> co::Co<> {
    co_await launcher.SessionsEnded(1);
    const auto before = launcher.States();

    const auto [played, stopped]
      = co_await co::AllOf(launcher.Play(), launcher.Stop());

    EXPECT_EQ(played.status, ExecutionStatus::kCancelled);
    EXPECT_EQ(stopped.status, ExecutionStatus::kOk);
    EXPECT_EQ(launcher.States(), before);
  });
}

//! The second "play" is refused, and does not disturb the first.
NOLINT_TEST_F(PlaySessionTest, OnlyOneSessionAtATime)
{
  Run([](const Launcher launcher) -> co::Co<> {
    co_await launcher.SessionsEnded(1);

    const auto [first, second]
      = co_await co::AllOf(launcher.Play(), launcher.Play());

    EXPECT_EQ(first.data["state"], "scene_failed");
    EXPECT_EQ(second.status, ExecutionStatus::kError);
    EXPECT_TRUE(second.data.is_null());
  });
}

//! The launch file is read for each "play". One that is wrong is refused before
//! a session begins, and can be corrected.
NOLINT_TEST_F(PlaySessionTest, AWrongLaunchFileCanBeCorrected)
{
  Run([this](const Launcher launcher) -> co::Co<> {
    co_await launcher.SessionsEnded(1);
    const auto before = launcher.States();

    WriteLaunchFile("{ not json");
    const auto refused = co_await launcher.Play();
    EXPECT_EQ(refused.status, ExecutionStatus::kError);
    EXPECT_TRUE(refused.data.is_null());
    EXPECT_EQ(launcher.States(), before);

    WriteLaunchFile(kLaunchFile);
    const auto played = co_await launcher.Play();
    EXPECT_EQ(played.data["state"], "scene_failed");
  });
}

} // namespace
