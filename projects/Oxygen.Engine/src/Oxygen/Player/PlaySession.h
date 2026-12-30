//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Content/InputContextHydration.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/Player/GameContent.h>
#include <Oxygen/Player/SceneFailure.h>
#include <Oxygen/SceneInstantiation/SceneInstantiation.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Attachment/SceneScriptAttachment.h>

namespace oxygen::co {
class Nursery;
} // namespace oxygen::co

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::data {
class SceneAsset;
} // namespace oxygen::data

namespace oxygen::physics {
class PhysicsModule;
} // namespace oxygen::physics

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::scripting {
class IScriptCompilationService;
} // namespace oxygen::scripting

namespace oxygen::player {

//! One game, from "play" to its end.
/*!
 A session waits until the engine begins it, loads its content, and then plays
 or has failed. It ends once, from any of these states. To play again takes a
 new session.

 It is decided once: when its scene plays, when it has failed, or when it ends
 before that. Whoever has asked to play waits for this.

 A session belongs to the engine's thread.
*/
class PlaySession final {
public:
  enum class State : std::uint8_t {
    //! The engine has not begun the session.
    kWaiting,
    kLoading,
    kPlaying,
    //! `Failure()` says why. The session has still to end.
    kFailed,
    kEnded,
  };

  //! What a session needs to load and start its content. All of it outlives
  //! the session.
  struct Services {
    observer_ptr<content::IAssetLoader> loader;
    observer_ptr<scripting::IScriptCompilationService> compiler;
    observer_ptr<physics::PhysicsModule> physics;
    PathFinder path_finder;
    //! Receives the mistakes in scripts that are compiled after the scene has
    //! loaded, on the thread that compiles them.
    scripting::LateScriptDiagnosticHandler on_late_diagnostic;
  };

  explicit PlaySession(GameContent content);
  //! Ends the session.
  ~PlaySession();

  OXYGEN_MAKE_NON_COPYABLE(PlaySession)
  OXYGEN_MAKE_NON_MOVABLE(PlaySession)

  //! Mounts the content and builds the scene, in a task of `nursery`.
  /*!
   The content replaces what was mounted before: all of it, or nothing. Only a
   session that waits can begin. When this throws, it still waits.
  */
  auto Begin(co::Nursery& nursery, Services services) -> void;

  //! Loads and builds the scene before the engine begins the session, while
  //! another one is still shown. `Begin` then finds it.
  /*!
   Content without mounts comes from what is mounted already.
  */
  auto Prepare(co::Nursery& nursery, Services services) -> void;

  //! Whether nothing has to be waited for any more, also when it has failed.
  [[nodiscard]] auto IsPrepared() const -> bool;

  //! Goes on to play, or to fail, once the content is loaded and its scripts
  //! are compiled; true when it did.
  /*!
   Called at the start of a frame, before the scene is shown: the physics of the
   scene starts here.
  */
  auto Update() -> bool;

  //! Calls off what is still loading, and releases the scene. Harmless when the
  //! session has ended.
  auto End() -> void;

  [[nodiscard]] auto GetState() const noexcept -> State { return state_; }

  //! The virtual path of the scene that it plays.
  [[nodiscard]] auto ScenePath() const noexcept -> const std::string&
  {
    return content_.scene;
  }

  //! Await it to know what has become of the session.
  [[nodiscard]] auto Decided() noexcept -> co::Event& { return decided_; }

  //! The scene, while it plays; null otherwise.
  [[nodiscard]] auto Scene() const noexcept
    -> const std::shared_ptr<scene::Scene>&
  {
    return scene_;
  }

  //! Why it has failed, also after its end; none when it has not.
  [[nodiscard]] auto Failure() const noexcept
    -> const std::optional<SceneFailure>&
  {
    return failure_;
  }

  //! What could not be applied to the scene that plays.
  [[nodiscard]] auto Issues() const noexcept
    -> std::span<const instantiation::SceneInstantiationIssue>
  {
    return issues_;
  }

  //! What is wrong with the scripts of the scene that plays.
  [[nodiscard]] auto ScriptDiagnostics() const noexcept
    -> std::span<const scripting::ScriptDiagnostic>
  {
    return script_diagnostics_;
  }

  //! Hands over the input contexts that the scene starts with.
  [[nodiscard]] auto TakeInputContexts()
    -> std::vector<content::StartingInputContext>;

private:
  struct Loading;

  auto Fail(SceneFailure failure) -> void;

  GameContent content_;
  State state_ { State::kWaiting };
  co::Event decided_;
  observer_ptr<physics::PhysicsModule> physics_;
  //! Shared with the task, which may still be there after the session.
  std::shared_ptr<Loading> loading_;
  std::optional<SceneFailure> failure_;
  //! Keeps loaded what the scene names and does not use yet, such as an input
  //! context that a script activates later.
  std::shared_ptr<const data::SceneAsset> scene_asset_;
  std::shared_ptr<scene::Scene> scene_;
  std::vector<content::StartingInputContext> input_contexts_;
  std::vector<instantiation::SceneInstantiationIssue> issues_;
  std::vector<scripting::ScriptDiagnostic> script_diagnostics_;
};

} // namespace oxygen::player
