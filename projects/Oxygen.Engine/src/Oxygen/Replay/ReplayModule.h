//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Replay/Recorder.h>
#include <Oxygen/Replay/Recording.h>
#include <Oxygen/Replay/RecordingFile.h>
#include <Oxygen/Replay/api_export.h>

namespace oxygen::commands {
class CommandRegistry;
} // namespace oxygen::commands

namespace oxygen::console {
class Console;
} // namespace oxygen::console

namespace oxygen::replay {

//! Records each session of a game, from its first tick to its last and over all
//! of its scenes, and plays it again for somebody to watch.
/*!
 A game that wants recordings registers this module, and one that does not has
 none of it. It stands behind the input system in the tick. While the game is
 played, it keeps the input that it finds there. While somebody watches, it puts
 the recorded input in its place. The rest of the frame gets the real input at
 all times, so whoever watches can turn the camera. Nothing else in the engine
 knows of it.

 The game goes from one scene to the next at the start of a frame, when it wants
 to, and whatever is in that scene. The recording goes on with it, and a replay
 finds the way by itself, because the rules decide as they did before.

 A `Recorder` writes the session while it goes on. There is nothing to start or
 to stop, because all of it is recorded. To see a late moment, the game runs up
 to it from the beginning of the scene in which it was, as fast as it can.

 All that can be asked of it is a command, `replay.…`.

 Register it after the input system. Both are first in their phase, and then the
 order of registration counts.
*/
class ReplayModule final : public engine::EngineModule {
  OXYGEN_TYPED(ReplayModule)

public:
  enum class Mode : std::uint8_t {
    kIdle,
    kRecording,
    kWatching,
  };

  struct Config {
    //! Where the recordings go.
    Workspace workspace;
    //! The scene that plays, and what it had when it began.
    std::function<SceneStart()> present_scene;
    //! For a host that gives each scene a session of its own; empty otherwise.
    //! Whether a session ends only because the game goes to its next scene.
    //! Then the recording, or the replay, goes on.
    std::function<bool()> goes_on;
    //! Has the game go on in this scene, with what it had then. A replay asks
    //! for it after the tick in which the game went there, whatever has moved
    //! it then.
    std::function<void(const SceneStart& scene)> go_on;
    //! Begins a session with this scene. There is none when it is called.
    //! Otherwise says why not.
    std::function<Result<void, std::string>(const SceneStart& scene)> play;
  };

  OXGN_RPLY_API explicit ReplayModule(Config config);
  OXGN_RPLY_API ~ReplayModule() override;

  OXYGEN_MAKE_NON_COPYABLE(ReplayModule)
  OXYGEN_MAKE_NON_MOVABLE(ReplayModule)

  [[nodiscard]] auto GetMode() const noexcept -> Mode { return mode_; }

  //! How many ticks this session has, or how many of them were watched.
  [[nodiscard]] auto GetTicks() const noexcept -> std::size_t { return ticks_; }

  //! What is watched. It is empty while nobody watches.
  [[nodiscard]] auto GetWatched() const noexcept -> const Recording&
  {
    return watched_;
  }

  //! Whether the file is read, the first scene is loaded, or the game runs up
  //! to the moment that somebody wants to see. The picture says so meanwhile.
  [[nodiscard]] auto IsPreparing() const noexcept -> bool
  {
    return next_ != Next::kNothing
      || (mode_ == Mode::kWatching
        && (!watched_scene_ || ticks_ < watch_from_));
  }
  //! How far that is, from 0 to 1.
  OXGN_RPLY_NDAPI auto GetPrepared() const noexcept -> float;

  //! Goes to a moment of the recording that is watched.
  OXGN_RPLY_API auto SeekTo(std::size_t tick) -> commands::CommandResult;

  //! How fast the replay goes, from 0.1 to 4; 1 is as fast as the game was.
  OXGN_RPLY_API auto SetSpeed(double speed) -> commands::CommandResult;

  //! Whether there is a session that can be watched.
  OXGN_RPLY_NDAPI auto CanWatch() const noexcept -> bool;

  //! What the person at the machine wants to know, once each.
  OXGN_RPLY_NDAPI auto TakeNews() -> std::vector<std::string>;

  //! How fast the replay goes; 1 is as fast as the game was.
  [[nodiscard]] auto GetSpeed() const noexcept -> double { return speed_; }

  //! Whether the time line is to be shown.
  OXGN_RPLY_NDAPI auto ShowsTimeline() const noexcept -> bool;

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "ReplayModule";
  }
  [[nodiscard]] auto GetPriority() const noexcept
    -> engine::ModulePriority override
  {
    return engine::kModulePriorityHighest;
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> engine::ModulePhaseMask override
  {
    return engine::MakeModuleMask<core::PhaseId::kFrameStart,
      core::PhaseId::kFixedSimulation>();
  }

  OXGN_RPLY_NDAPI auto OnAttached(observer_ptr<IAsyncEngine> engine) noexcept
    -> bool override;
  OXGN_RPLY_API auto RegisterConsoleBindings(
    observer_ptr<console::Console> console) noexcept -> void override;
  OXGN_RPLY_API auto RegisterCommands(
    observer_ptr<commands::CommandRegistry> registry) noexcept -> void override;
  OXGN_RPLY_NDAPI auto OnSessionBegin(
    observer_ptr<IAsyncEngine> engine) noexcept -> bool override;
  OXGN_RPLY_API auto OnSessionEnd(observer_ptr<IAsyncEngine> engine) noexcept
    -> void override;

  OXGN_RPLY_API auto OnFrameStart(observer_ptr<engine::FrameContext> context)
    -> void override;
  OXGN_RPLY_API auto OnFixedSimulation(
    observer_ptr<engine::FrameContext> context) -> co::Co<> override;

private:
  using ReadResult = Result<ReadRecordingResult, std::string>;

  //! What comes when the present session has ended.
  enum class Next : std::uint8_t {
    kNothing,
    //! The file is read as soon as it is whole.
    kReading,
    //! The recording is there, and the scene begins.
    kWatching,
  };

  auto Watch(const std::string& file) -> commands::CommandResult;
  auto TakeOver() -> commands::CommandResult;
  auto Seek(const std::string& time) -> commands::CommandResult;
  auto LeaveSpeed() -> void;
  auto Keep(const std::string& name) -> commands::CommandResult;
  auto Delete(const std::string& file) -> commands::CommandResult;
  auto Clean() -> commands::CommandResult;
  [[nodiscard]] auto List() const -> commands::CommandResult;
  [[nodiscard]] auto DescribeState() const -> commands::CommandResult;

  //! A plain name is a recording that was kept, or else another one.
  [[nodiscard]] auto Find(const std::string& file) const
    -> Result<std::filesystem::path, std::string>;
  auto StartReading() -> void;
  //! The game is over: its recording is closed.
  auto EndGame() -> void;
  auto StartRecording(const engine::FrameContext& context) -> void;
  auto KeepInput(engine::FrameContext& context) -> void;
  auto GiveInput(engine::FrameContext& context) -> void;
  //! The first tick of the next scene that is watched.
  auto EnterScene() -> void;
  //! The game goes on from here, and is recorded with what was watched.
  auto GoOn(const engine::FrameContext& context) -> void;
  [[nodiscard]] auto SecondsOf(std::size_t ticks) const -> double;

  Config config_;
  observer_ptr<IAsyncEngine> engine_;
  observer_ptr<console::Console> console_;
  //! That of the engine, once a tick has run.
  observer_ptr<engine::FrameContext> context_;

  Mode mode_ { Mode::kIdle };
  std::size_t ticks_ { 0U };
  //! How many actions of the rules the recording knows.
  std::size_t noted_actions_ { 0U };
  //! One scene has ended, and the next one of the same game has not begun.
  bool is_between_scenes_ { false };
  std::chrono::nanoseconds tick_length_ { 0 };

  //! That of the present session, or of the last one.
  std::unique_ptr<Recorder> recorder_;
  //! Older ones, until their files are closed.
  std::vector<std::unique_ptr<Recorder>> closing_;

  Next next_ { Next::kNothing };
  //! The file that is watched. It is empty until the present session has ended.
  std::filesystem::path file_;
  std::future<ReadResult> reading_;
  Recording watched_;
  //! The scene in which the replay begins, and the one that is played; nothing
  //! before its first tick.
  std::size_t first_scene_ { 0U };
  std::optional<std::size_t> watched_scene_;
  //! The first tick that is shown.
  std::size_t watch_from_ { 0U };

  //! It stays when somebody goes to another moment.
  double speed_ { 1.0 };
  std::vector<std::string> news_;

  //! What the player did in the frame in which they took over. The tick of that
  //! frame had the recorded input, so the next one hears of it.
  std::shared_ptr<const input::InputSnapshot> not_heard_yet_;
};

} // namespace oxygen::replay
