//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Engine/IAsyncEngine.h>

namespace oxygen::control::testing {

//! An engine with a real command registry and console, and a run state
//! (pause, steps, session, stop) the tests drive.
/*!
 A plain fake: the dispatcher and the server use only the registry, the
 console, the path finder and the run state. Services they never touch (script
 compilation) abort when called, so a new dependency fails loudly.
*/
class TestEngine final : public IAsyncEngine {
public:
  explicit TestEngine(PathFinder path_finder)
    : path_finder_(std::move(path_finder))
  {
  }
  ~TestEngine() override = default;

  OXYGEN_MAKE_NON_COPYABLE(TestEngine)
  OXYGEN_MAKE_NON_MOVABLE(TestEngine)

  //! Plays the engine's frame start: true when this frame simulates.
  auto BeginFrame() -> bool
  {
    if (!paused) {
      return true;
    }
    if (pending_steps > frame::Count { 0U }) {
      pending_steps -= frame::Count { 1U };
      return true;
    }
    return false;
  }

  [[nodiscard]] auto GetAssetLoader() const noexcept
    -> observer_ptr<content::IAssetLoader> override
  {
    return {};
  }

  auto GetScriptCompilationService() noexcept
    -> scripting::IScriptCompilationService& override
  {
    ABORT_F("TestEngine has no script compilation service");
  }

  [[nodiscard]] auto GetScriptCompilationService() const noexcept
    -> const scripting::IScriptCompilationService& override
  {
    ABORT_F("TestEngine has no script compilation service");
  }

  [[nodiscard]] auto GetPathFinder() const noexcept
    -> const PathFinder& override
  {
    return path_finder_;
  }

  [[nodiscard]] auto GetGraphics() const noexcept
    -> std::weak_ptr<Graphics> override
  {
    return {};
  }

  [[nodiscard]] auto GetPlatformShared() const noexcept
    -> std::shared_ptr<Platform> override
  {
    return {};
  }

  [[nodiscard]] auto GetEngineConfig() const noexcept
    -> const EngineConfig& override
  {
    return config_;
  }

  auto GetConsole() noexcept -> console::Console& override { return console_; }

  [[nodiscard]] auto GetConsole() const noexcept
    -> const console::Console& override
  {
    return console_;
  }

  auto GetCommands() noexcept -> commands::CommandRegistry& override
  {
    return commands_;
  }

  [[nodiscard]] auto IsRunning() const -> bool override { return !stopped; }

  auto Stop() -> void override { stopped = true; }

  auto Pause() -> void override { paused = true; }

  auto Resume() -> void override
  {
    paused = false;
    pending_steps = frame::Count { 0U };
  }

  [[nodiscard]] auto IsPaused() const -> bool override { return paused; }

  auto Step(const frame::Count frames) -> void override
  {
    paused = true;
    pending_steps += frames;
  }

  [[nodiscard]] auto GetPendingSteps() const -> frame::Count override
  {
    return pending_steps;
  }

  auto SetSeedOfNextGame(const std::uint64_t seed) -> void override
  {
    seed_of_next_game = seed;
  }

  auto SetRunsAhead(bool /*runs_ahead*/) -> void override { }
  auto SetTimeScale(double /*scale*/) -> void override { }

  auto BeginSession() -> bool override
  {
    if (session != SessionState::kNone) {
      return false;
    }
    session = SessionState::kRunning;
    return true;
  }

  //! A request, as in the engine: a test that clears `ends_session` ends the
  //! session itself.
  auto EndSession() -> void override
  {
    if (ends_session) {
      session = SessionState::kNone;
    }
  }

  [[nodiscard]] auto IsSessionRequested() const -> bool override
  {
    return false;
  }

  [[nodiscard]] auto GetSessionState() const -> SessionState override
  {
    return session;
  }

  auto SubscribeModuleAttached(engine::ModuleAttachedCallback /*cb*/,
    bool /*replay_existing*/) -> ModuleSubscription override
  {
    return {};
  }

  auto SetScriptSourceChangedHandler(ScriptSourceChangedHandler /*handler*/)
    -> void override
  {
  }

  [[nodiscard]] auto GetModuleByType(TypeId /*type_id*/) const noexcept
    -> std::optional<std::reference_wrapper<engine::EngineModule>> override
  {
    return std::nullopt;
  }

  bool paused { false };
  frame::Count pending_steps { 0U };
  bool stopped { false };
  SessionState session { SessionState::kRunning };
  std::uint64_t seed_of_next_game { 0U };
  bool ends_session { true };

private:
  EngineConfig config_ {};
  commands::CommandRegistry commands_;
  PathFinder path_finder_;
  console::Console console_ { observer_ptr { &commands_ }, path_finder_ };
};

} // namespace oxygen::control::testing
