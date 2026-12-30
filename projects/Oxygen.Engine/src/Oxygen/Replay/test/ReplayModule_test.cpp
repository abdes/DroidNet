//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Engine/test/HeadlessEngine.h>
#include <Oxygen/Engine/test/TicksOfFrames.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Replay/ReplayModule.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::observer_ptr;
using oxygen::Result;
using oxygen::Workspace;
using oxygen::WorkspaceFolder;
using oxygen::commands::ExecutionStatus;
using oxygen::core::PhaseId;
using oxygen::engine::EngineModule;
using oxygen::engine::FrameContext;
using oxygen::engine::test::HeadlessEngine;
using oxygen::engine::test::kTicksAt144;
using oxygen::engine::test::kTicksAt25;
using oxygen::engine::test::kTicksAt60;
using oxygen::engine::test::TickSchedule;
using oxygen::engine::test::TicksOfFrames;
using oxygen::input::ActionInput;
using oxygen::input::InputSnapshot;
using oxygen::input::MouseState;
using oxygen::replay::ReplayModule;
using oxygen::replay::SceneStart;
using oxygen::scene::Scene;
using Mode = ReplayModule::Mode;

//! What the rules get in a tick: the seed for their dice, and the input.
struct TickRecord {
  std::uint64_t number { 0U };
  std::uint64_t random_seed { 0U };
  //! Where the hand of the player was.
  float hand { 0.0F };

  auto operator==(const TickRecord&) const -> bool = default;
};
//! From the first tick of a scene to its last.
using GameRecord = std::vector<TickRecord>;

auto HandIn(const FrameContext& context) -> float
{
  const auto input
    = std::static_pointer_cast<const InputSnapshot>(context.GetInputSnapshot());
  return input != nullptr && input->GetMouse().position
    ? input->GetMouse().position->x
    : 0.0F;
}

//! The player at the machine. Their hand is somewhere else in each tick, for as
//! long as the program runs. It comes before the replay, as real input does.
class Hand final : public EngineModule {
  OXYGEN_TYPED(Hand)

public:
  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "Hand";
  }
  [[nodiscard]] auto GetPriority() const noexcept
    -> oxygen::engine::ModulePriority override
  {
    return oxygen::engine::kModulePriorityHighest;
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> oxygen::engine::ModulePhaseMask override
  {
    return oxygen::engine::MakeModuleMask<PhaseId::kFixedSimulation>();
  }
  auto OnFixedSimulation(const observer_ptr<FrameContext> context)
    -> oxygen::co::Co<> override
  {
    x_ += 1.0F;
    context->SetTickInputSnapshot(
      std::make_shared<const InputSnapshot>(std::vector<ActionInput> {},
        MouseState {
          .position = oxygen::SubPixelPosition { .x = x_, .y = 0.0F } }));
    co_return;
  }

private:
  float x_ { 0.0F };
};

//! A game whose scene is played in sessions. A test says what is done in the
//! gameplay after the ticks, as a script or a button would.
class Game final : public EngineModule {
  OXYGEN_TYPED(Game)

public:
  using Doing = std::function<void(const FrameContext&, Game&)>;

  Game(const TicksOfFrames ticks,
    const observer_ptr<std::vector<GameRecord>> games,
    const observer_ptr<std::string> present_scene,
    const observer_ptr<bool> is_same_game, Doing in_gameplay)
    : schedule_(ticks)
    , games_(games)
    , present_scene_(present_scene)
    , in_gameplay_(std::move(in_gameplay))
    , is_same_game_(is_same_game)
  {
  }

  [[nodiscard]] auto Games() const -> const std::vector<GameRecord>&
  {
    return *games_;
  }
  [[nodiscard]] auto Replay() const -> ReplayModule&
  {
    return engine_->GetModule<ReplayModule>()->get();
  }

  auto Stop() const -> void { engine_->Stop(); }

  //! The rules go through these scenes, and stay in each for so many ticks.
  static constexpr auto kTicksInScene = 40U;
  static constexpr auto kWay = std::array<std::string_view, 4> {
    "/Content/Level.oscene",
    "/Content/Black.oscene",
    "/Content/Cave.oscene",
    "/Content/City.oscene",
  };
  auto Travels() -> void { travels_ = true; }

  //! The next scene comes in a session of its own, as in the player.
  auto GoOnIn(const std::string_view scene) -> void
  {
    *present_scene_ = std::string { scene };
    *is_same_game_ = true;
    EndSession();
  }

  auto SwitchRecordingOff() const -> void
  {
    static_cast<void>(
      engine_->GetConsole().Execute("replay.record_sessions false"));
  }
  //! Ends the session, and has the scene played anew.
  auto EndSession() -> void
  {
    engine_->EndSession();
    begins_anew_ = true;
  }

  auto Run(const std::string_view command,
    const nlohmann::json& args = nlohmann::json::object()) const
    -> ExecutionStatus
  {
    auto& registry = engine_->GetCommands();
    const auto invocation = registry.BindJson(command, args);
    CHECK_F(invocation.has_value(), "there is a command '{}'", command);
    return registry.Execute(*invocation, {}).status;
  }

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "Game";
  }
  [[nodiscard]] auto GetPriority() const noexcept
    -> oxygen::engine::ModulePriority override
  {
    return oxygen::engine::ModulePriority { 100U };
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> oxygen::engine::ModulePhaseMask override
  {
    return oxygen::engine::MakeModuleMask<PhaseId::kFrameStart,
      PhaseId::kFixedSimulation, PhaseId::kGameplay>();
  }
  auto OnAttached(const observer_ptr<oxygen::IAsyncEngine> engine) noexcept
    -> bool override
  {
    engine_ = engine;
    return engine->BeginSession();
  }

  auto OnSessionBegin(observer_ptr<oxygen::IAsyncEngine> /*engine*/) noexcept
    -> bool override
  {
    scene_ = std::make_shared<Scene>("game");
    if (!std::exchange(*is_same_game_, false)) {
      games_->emplace_back();
    }
    return true;
  }
  auto OnSessionEnd(observer_ptr<oxygen::IAsyncEngine> /*engine*/) noexcept
    -> void override
  {
    scene_.reset();
  }

  auto OnFrameStart(const observer_ptr<FrameContext> context) -> void override
  {
    if (begins_anew_
      && engine_->GetSessionState()
        == oxygen::IAsyncEngine::SessionState::kNone) {
      begins_anew_ = false;
      EXPECT_TRUE(engine_->BeginSession());
    }
    // The engine has one scene. At the start of a frame it is another one.
    if (std::exchange(goes_on_, false)) {
      *present_scene_ = std::string { *std::next(
        std::ranges::find(kWay, std::string_view { *present_scene_ })) };
      scene_ = std::make_shared<Scene>("next");
    }
    context->SetScene(observer_ptr { scene_.get() });
    // Frames without a scene would be over long before the disk has answered.
    if (scene_ == nullptr) {
      std::this_thread::sleep_for(std::chrono::milliseconds { 1 });
    }
    schedule_.PlanNextFrame(
      static_cast<oxygen::AsyncEngine&>(*engine_).GetSimulationClock());
  }
  auto OnFixedSimulation(const observer_ptr<FrameContext> context)
    -> oxygen::co::Co<> override
  {
    if (scene_ != nullptr) {
      games_->back().push_back({
        .number = context->GetTick().number,
        .random_seed = context->GetTick().random_seed,
        .hand = HandIn(*context),
      });
      if (travels_ && context->GetTick().number == kTicksInScene
        && *present_scene_ != kWay.back()) {
        goes_on_ = true;
      }
    }
    co_return;
  }
  auto OnGameplay(const observer_ptr<FrameContext> context)
    -> oxygen::co::Co<> override
  {
    if (scene_ != nullptr) {
      in_gameplay_(*context, *this);
    }
    co_return;
  }

private:
  TickSchedule schedule_;
  //! The engine destroys its modules at the end, and a test looks afterwards.
  observer_ptr<std::vector<GameRecord>> games_;
  Doing in_gameplay_;
  observer_ptr<oxygen::IAsyncEngine> engine_;
  std::shared_ptr<Scene> scene_;
  bool begins_anew_ { false };
  observer_ptr<std::string> present_scene_;
  bool travels_ { false };
  //! The rules have decided to go to the next scene.
  bool goes_on_ { false };
  observer_ptr<bool> is_same_game_;
};

class ReplayModuleTest : public ::testing::Test {
protected:
  //! How the host goes to another scene.
  enum class Host : std::uint8_t {
    //! The rules do it, in the session that there is.
    kOneSession,
    //! The host does it, as the player.
    kSessionForEachScene,
  };
  ReplayModuleTest()
    : folder_(std::filesystem::temp_directory_path() / "oxygen-replay-test"
        / ::testing::UnitTest::GetInstance()->current_test_info()->name())
  {
    std::filesystem::remove_all(folder_);
  }
  ~ReplayModuleTest() override
  {
    auto ignored = std::error_code {};
    std::filesystem::remove_all(folder_, ignored);
  }
  OXYGEN_MAKE_NON_COPYABLE(ReplayModuleTest)
  OXYGEN_MAKE_NON_MOVABLE(ReplayModuleTest)

  //! Plays until `in_gameplay` stops the game. One that never does ends too,
  //! and the test fails.
  auto Play(const TicksOfFrames ticks, Game::Doing in_gameplay,
    const Host host = Host::kOneSession) const -> std::vector<GameRecord>
  {
    constexpr auto kFarTooMany = 100'000U;
    auto games = std::vector<GameRecord> {};
    auto present = std::string { Game::kWay.front() };
    auto is_same_game = false;
    auto game = observer_ptr<Game> {};
    auto engine = HeadlessEngine {};
    engine.AddModule(std::make_unique<Hand>());
    engine.AddModule(std::make_unique<ReplayModule>(ReplayModule::Config {
      .workspace = Workspace { folder_ },
      .present_scene = [&present] -> SceneStart {
        return { .path = present, .given = "given to " + present };
      },
      .goes_on = host == Host::kSessionForEachScene
      ? [&is_same_game] -> bool { return is_same_game; }
      : std::function<bool()> {},
      .go_on = host == Host::kSessionForEachScene
      ? [&game](const SceneStart& scene) -> void {
        EXPECT_EQ(scene.given, "given to " + scene.path);
        game->GoOnIn(scene.path);
      }
      : std::function<void(const SceneStart&)> {},
      .play = [&engine, &present](
                const SceneStart& scene) -> Result<void, std::string> {
        EXPECT_EQ(scene.given, "given to " + scene.path);
        present = scene.path;
        EXPECT_TRUE(engine.Engine().BeginSession());
        return Result<void, std::string>::Ok();
      },
    }));
    auto module = std::make_unique<Game>(ticks, observer_ptr { &games },
      observer_ptr { &present }, observer_ptr { &is_same_game },
      std::move(in_gameplay));
    game = observer_ptr { module.get() };
    engine.AddModule(std::move(module));
    EXPECT_EQ(
      engine.Run(TickSchedule { ticks }.MakeConfig(kFarTooMany)), EXIT_SUCCESS);

    engine.DestroyEngine();
    return games;
  }

  [[nodiscard]] auto CountFiles(const WorkspaceFolder folder) const -> int
  {
    auto error = std::error_code {};
    return static_cast<int>(std::distance(
      std::filesystem::directory_iterator {
        Workspace { folder_ }.Folder(folder), error },
      std::filesystem::directory_iterator {}));
  }

  //! Whether the second game begins with all ticks of the first.
  static auto ExpectSameUpTo(const GameRecord& first, const GameRecord& second,
    const std::size_t ticks) -> void
  {
    ASSERT_GE(first.size(), ticks);
    ASSERT_GE(second.size(), ticks);
    for (auto i = std::size_t { 0U }; i < ticks; ++i) {
      EXPECT_EQ(first[i], second[i]) << "tick " << i + 1U;
    }
  }

private:
  std::filesystem::path folder_;
};

//! Nobody has asked for a recording. The rules get the same dice and the same
//! input again, at any number of pictures. After the last recorded tick, the
//! game goes on with the real input.
NOLINT_TEST_F(ReplayModuleTest, WatchedGameIsTheSame)
{
  constexpr auto kWatchFrom = 100U;
  for (const auto ticks : { TicksOfFrames { kTicksAt25 },
         TicksOfFrames { kTicksAt60 }, TicksOfFrames { kTicksAt144 } }) {
    auto modes = std::vector<Mode> {};
    const auto games
      = Play(ticks, [&modes](const FrameContext& context, Game& game) -> void {
          if (game.Games().size() == 1U) {
            if (context.GetTick().number >= kWatchFrom
              && !game.Replay().IsPreparing()) {
              EXPECT_EQ(game.Run("replay.watch"), ExecutionStatus::kOk);
            }
            return;
          }
          if (modes.empty() || modes.back() != game.Replay().GetMode()) {
            modes.push_back(game.Replay().GetMode());
          }
          if (game.Games()[1].size() > game.Games()[0].size() + 5U) {
            game.Stop();
          }
        });

    ASSERT_EQ(games.size(), 2U);
    ExpectSameUpTo(games[0], games[1], games[0].size());
    ASSERT_GT(games[1].size(), games[0].size());
    EXPECT_GT(games[1][games[0].size()].hand, games[0].back().hand);
    EXPECT_EQ(modes, (std::vector { Mode::kWatching, Mode::kRecording }));
  }
}

//! Somebody plays from the level through the black into the cave and on to the
//! city, and watches all of it. The rules find the way again.
NOLINT_TEST_F(ReplayModuleTest, WatchesASessionOverAllItsScenes)
{
  constexpr auto kAll = Game::kTicksInScene * Game::kWay.size();
  for (const auto ticks :
    { TicksOfFrames { kTicksAt60 }, TicksOfFrames { kTicksAt144 } }) {
    const auto games
      = Play(ticks, [](const FrameContext& /*context*/, Game& game) -> void {
          const auto& played = game.Games().back();
          game.Travels();
          if (game.Games().size() == 1U) {
            if (played.size() >= kAll && !game.Replay().IsPreparing()) {
              EXPECT_EQ(game.Run("replay.watch"), ExecutionStatus::kOk);
            }
            return;
          }
          if (game.Replay().GetMode() == Mode::kRecording) {
            game.Stop();
          }
        });

    ASSERT_EQ(games.size(), 2U);
    ExpectSameUpTo(games[0], games[1], kAll);
    EXPECT_EQ(games[1][Game::kTicksInScene].number, 1U) << "it is dark";
    EXPECT_NE(
      games[1][0].random_seed, games[1][Game::kTicksInScene].random_seed);
  }
  EXPECT_EQ(CountFiles(WorkspaceFolder::kRecordings), 4)
    << "one for each session, whatever its scenes";
}

//! In the player, each level has a session of the engine for itself, and
//! somebody goes on to the next one. For who plays, it is one game all the
//! same. In the replay, nobody has to do anything. A later level begins at
//! once: it has its dice, and what was given to it.
NOLINT_TEST_F(ReplayModuleTest, GoesThroughTheLevelsAndStraightToOne)
{
  constexpr auto kNextAt = std::array<std::size_t, 2> { 47U, 110U };
  constexpr auto kEnd = 150U;
  constexpr auto kSeekAt = 60U;
  constexpr auto kSeekTo = 130U;
  auto shown_at = std::size_t { 0U };
  const auto games = Play(
    kTicksAt60,
    [&](const FrameContext& /*context*/, Game& game) -> void {
      const auto played = game.Games().back().size();
      auto& replay = game.Replay();
      switch (game.Games().size()) {
      case 1U:
        if (played == kNextAt[0]) {
          game.GoOnIn(Game::kWay[2]);
        } else if (played == kNextAt[1]) {
          game.GoOnIn(Game::kWay[3]);
        } else if (played == kEnd) {
          EXPECT_EQ(game.Run("replay.watch"), ExecutionStatus::kOk);
        }
        return;
      case 2U:
        if (played == kSeekAt && !replay.IsPreparing()) {
          EXPECT_EQ(replay.SeekTo(kSeekTo).status, ExecutionStatus::kOk);
        }
        return;
      default:
        if (shown_at == 0U && !replay.IsPreparing()) {
          shown_at = replay.GetTicks();
        }
        if (replay.GetMode() == Mode::kRecording) {
          game.Stop();
        }
      }
    },
    Host::kSessionForEachScene);

  ASSERT_EQ(games.size(), 3U);
  ExpectSameUpTo(games[0], games[1], kSeekAt);
  EXPECT_EQ(games[1][kNextAt[0]].number, 1U) << "the next level begins";
  // It has not played the levels before.
  const auto last_level
    = GameRecord { games[0].begin() + kNextAt[1], games[0].end() };
  ExpectSameUpTo(last_level, games[2], kEnd - kNextAt[1]);
  EXPECT_GE(shown_at, kSeekTo);
  EXPECT_LE(shown_at, kSeekTo + 1U);
}

//! Whoever watches can take over. The game that goes on is recorded with all
//! that was watched, so it can be watched from its beginning again.
NOLINT_TEST_F(ReplayModuleTest, SomebodyTakesOver)
{
  constexpr auto kWatchFrom = 100U;
  constexpr auto kTakeOverAt = 70U;
  const auto games
    = Play(kTicksAt60, [](const FrameContext& context, Game& game) -> void {
        const auto tick = context.GetTick().number;
        switch (game.Games().size()) {
        case 1U:
        case 2U:
          if (game.Replay().GetMode() == Mode::kWatching) {
            if (tick == kTakeOverAt) {
              EXPECT_EQ(game.Run("replay.take_over"), ExecutionStatus::kOk);
              EXPECT_EQ(game.Replay().GetMode(), Mode::kRecording);
            }
          } else if (tick == kWatchFrom) {
            EXPECT_EQ(game.Run("replay.watch"), ExecutionStatus::kOk);
          }
          return;
        default:
          if (tick == kWatchFrom) {
            game.Stop();
          }
        }
      });

  ASSERT_EQ(games.size(), 3U);
  ExpectSameUpTo(games[0], games[1], kTakeOverAt);
  // The dice are still those of the game, and only the input is another one.
  EXPECT_EQ(
    games[0][kTakeOverAt].random_seed, games[1][kTakeOverAt].random_seed);
  EXPECT_NE(games[0][kTakeOverAt].hand, games[1][kTakeOverAt].hand);
  ExpectSameUpTo(games[1], games[2], kWatchFrom);
}

//! Before the first tick there is no game that could go on. Who is too early
//! is told so, and the replay plays as if nobody had asked.
NOLINT_TEST_F(ReplayModuleTest, NobodyTakesOverBeforeTheFirstTick)
{
  constexpr auto kWatchFrom = 50U;
  auto was_too_early = false;
  const auto games
    = Play(kTicksAt144, [&](const FrameContext& context, Game& game) -> void {
        auto& replay = game.Replay();
        if (game.Games().size() == 1U) {
          if (context.GetTick().number == kWatchFrom && !replay.IsPreparing()) {
            EXPECT_EQ(game.Run("replay.watch"), ExecutionStatus::kOk);
          }
          return;
        }
        if (replay.GetMode() == Mode::kWatching && replay.GetTicks() == 0U) {
          was_too_early = true;
          EXPECT_TRUE(replay.IsPreparing());
          EXPECT_EQ(game.Run("replay.take_over"), ExecutionStatus::kError);
          EXPECT_EQ(replay.GetMode(), Mode::kWatching);
        } else if (replay.GetMode() == Mode::kRecording) {
          game.Stop();
        }
      });

  EXPECT_TRUE(was_too_early) << "no frame came before the first tick";
  ASSERT_EQ(games.size(), 2U);
  ExpectSameUpTo(games[0], games[1], kWatchFrom);
}

//! What somebody has kept is played by its name, whatever has been recorded
//! since.
NOLINT_TEST_F(ReplayModuleTest, PlaysARecordingThatWasKept)
{
  constexpr auto kLength = 80U;
  const auto games
    = Play(kTicksAt60, [this](const FrameContext& context, Game& game) -> void {
        const auto tick = context.GetTick().number;
        if (game.Games().size() == 1U) {
          if (tick == 40U) {
            EXPECT_EQ(game.Run("replay.keep", { { "name", "best" } }),
              ExecutionStatus::kOk);
          } else if (tick == kLength) {
            game.EndSession();
          }
          return;
        }
        if (game.Games().size() == 2U) {
          if (tick == 30U) {
            // It is moved beside the game, when nobody writes it any more.
            while (CountFiles(WorkspaceFolder::kKeptRecordings) == 0) {
              std::this_thread::yield();
            }
            EXPECT_EQ(game.Run("replay.keep", { { "name", "best" } }),
              ExecutionStatus::kError)
              << "there is one already";
            EXPECT_EQ(game.Run("replay.watch", { { "file", "best" } }),
              ExecutionStatus::kOk);
          }
          return;
        }
        if (game.Replay().GetMode() == Mode::kRecording) {
          game.Stop();
        }
      });

  ASSERT_EQ(games.size(), 3U);
  ExpectSameUpTo(games[0], games[2], kLength);
  EXPECT_NE(games[1][0].random_seed, games[2][0].random_seed);
}

//! Forward, the game runs up to the moment. Backward, it begins anew first.
NOLINT_TEST_F(ReplayModuleTest, GoesToAMoment)
{
  constexpr auto kLength = 300U;
  constexpr auto kForward = 200U;
  constexpr auto kBack = 50U;
  auto seen = std::vector<std::uint64_t> {};
  const auto games
    = Play(kTicksAt60, [&](const FrameContext& context, Game& game) -> void {
        auto& replay = game.Replay();
        if (game.Games().size() == 1U) {
          if (context.GetTick().number == kLength) {
            EXPECT_EQ(game.Run("replay.watch"), ExecutionStatus::kOk);
          }
          return;
        }
        if (replay.IsPreparing()) {
          return;
        }
        switch (seen.size()) {
        case 0U:
          EXPECT_EQ(replay.SeekTo(kForward).status, ExecutionStatus::kOk);
          break;
        case 1U:
          EXPECT_EQ(replay.SeekTo(kBack).status, ExecutionStatus::kOk);
          break;
        default:
          game.Stop();
        }
        seen.push_back(context.GetTick().number);
      });

  ASSERT_EQ(games.size(), 3U);
  ASSERT_EQ(seen.size(), 3U);
  EXPECT_GE(seen[1], kForward);
  EXPECT_LE(seen[1], kForward + 1U);
  EXPECT_GE(seen[2], kBack);
  EXPECT_LE(seen[2], kBack + 1U);
  // Nothing was left out on the way.
  ExpectSameUpTo(games[0], games[1], kForward);
  ExpectSameUpTo(games[0], games[2], kBack);
}

//! The game wants it, but the person at the machine does not.
NOLINT_TEST_F(ReplayModuleTest, RecordsNothingWhenItIsSwitchedOff)
{
  const auto games
    = Play(kTicksAt60, [](const FrameContext& context, Game& game) -> void {
        if (game.Games().size() == 1U) {
          if (context.GetTick().number == 1U) {
            EXPECT_EQ(game.Replay().GetMode(), Mode::kRecording);
            game.SwitchRecordingOff();
            game.EndSession();
          }
          return;
        }
        if (context.GetTick().number == 10U) {
          EXPECT_EQ(game.Replay().GetMode(), Mode::kIdle);
          EXPECT_EQ(game.Run("replay.take_over"), ExecutionStatus::kDisabled);
          game.Stop();
        }
      });

  EXPECT_EQ(games.size(), 2U);
  EXPECT_EQ(CountFiles(WorkspaceFolder::kRecordings), 1);
}

} // namespace
