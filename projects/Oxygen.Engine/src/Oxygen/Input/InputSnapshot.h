//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionState.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/api_export.h>

namespace oxygen::platform {
class InputEvent; // forward decl kept for compatibility if needed elsewhere
} // namespace oxygen::platform

namespace oxygen::input {

//! Where the mouse is, and who has it.
struct MouseState {
  //! In its window, in pixels from the top left. Nothing when it has left the
  //! window, or has not moved over it yet.
  std::optional<SubPixelPosition> position;
  //! Whether a UI layer over the scene takes what the mouse does.
  bool is_over_ui { false };
  //! What lies under the mouse: the line from the camera through that point of
  //! the picture. Nothing when the mouse is outside the picture.
  std::optional<Ray> ray;
};

//! One action in a snapshot: how it is, and what has become of it.
struct ActionInput {
  data::AssetKey asset_key;
  std::string name;
  Action::State state {};
  ActionValue value;
  time::CanonicalDuration elapsed;
  bool value_updated { false };
  std::vector<Action::FrameTransition> transitions;
};

//! Consolidated input snapshot capturing all frame activity
/*!
 The InputSnapshot provides a read-only view of input state for a single frame,
 including action states and intra-frame transitions. It is constructed and
 frozen at the end of the kInput phase and consumed by subsequent phases
 (FixedSim, Gameplay, etc.) in the same frame, and later published at kSnapshot
 without being rebuilt.

 The snapshot copies each action's final state, value and transitions at
 construction, so it does not depend on the actions' lifetime or on later
 frames. Queries name an action by its key.

 This design eliminates the need for signal/slot callbacks and avoids data
 redundancy, providing a clean, query-based API.
*/
class InputSnapshot {
public:
  //! Construct snapshot from current action states
  /*!
   @param actions All actions managed by the InputSystem
   @param mouse Where the mouse is, and who has it
  */
  OXGN_NPUT_API explicit InputSnapshot(
    const std::vector<std::shared_ptr<Action>>& actions, MouseState mouse = {});

  //! Puts a snapshot together again from what `GetActions` and `GetMouse` say.
  OXGN_NPUT_API InputSnapshot(
    std::vector<ActionInput> actions, MouseState mouse);

  // -- For a tick -------------------------------------------------------------

  //! Whether anything has become of an action in the time of this snapshot.
  OXGN_NPUT_NDAPI auto HasEdges() const -> bool;

  //! What a tick sees that comes after both: all that has happened in either,
  //! and otherwise how it is in \p later.
  /*!
   What the player aimed at, and how long they have held a key, stay as they
   were when it happened.
  */
  OXGN_NPUT_NDAPI static auto Join(const InputSnapshot& earlier,
    const InputSnapshot& later) -> std::shared_ptr<const InputSnapshot>;

  //! The same a moment later, when nothing new has happened.
  OXGN_NPUT_NDAPI auto WithoutEdges() const
    -> std::shared_ptr<const InputSnapshot>;

  // -- Action state queries ---------------------------------------------------

  //! LEVEL query: final snapshot flags at frame end
  /*! Returns the bitfield of the final action state at the end of the frame.
   Prefer DidAction* methods for edge queries within the frame window. */
  [[nodiscard]] OXGN_NPUT_API auto GetActionStateFlags(
    const data::AssetKey& action) const -> ActionState;

  //! Check if action is in triggered state NOTE: Final snapshot flag (level at
  //! frame end). For edges, prefer DidActionTrigger().
  [[nodiscard]] OXGN_NPUT_API auto IsActionTriggered(
    const data::AssetKey& action) const -> bool;

  //! Check if action is in ongoing state
  [[nodiscard]] OXGN_NPUT_API auto IsActionOngoing(
    const data::AssetKey& action) const -> bool;

  //! Check if action is in completed state NOTE: Final snapshot flag (level at
  //! frame end). For edges, prefer DidActionComplete().
  [[nodiscard]] OXGN_NPUT_API auto IsActionCompleted(
    const data::AssetKey& action) const -> bool;

  //! Check if action is in canceled state NOTE: Final snapshot flag (level at
  //! frame end). For edges, prefer DidActionCancel().
  [[nodiscard]] OXGN_NPUT_API auto IsActionCanceled(
    const data::AssetKey& action) const -> bool;

  //! Check if action is in idle state
  [[nodiscard]] OXGN_NPUT_API auto IsActionIdle(
    const data::AssetKey& action) const -> bool;

  //! Get current action value
  [[nodiscard]] OXGN_NPUT_API auto GetActionValue(
    const data::AssetKey& action) const -> ActionValue;

  //! How long the activation has lasted; see `Action::GetElapsedTime`.
  [[nodiscard]] OXGN_NPUT_API auto GetActionElapsedTime(
    const data::AssetKey& action) const -> time::CanonicalDuration;

  // -- Transition queries for animations --------------------------------------

  //! EDGE: Did an activation of the action begin in this frame
  [[nodiscard]] OXGN_NPUT_API auto DidActionStart(
    const data::AssetKey& action) const -> bool;

  //! EDGE: Did the action produce a Triggered transition in this frame
  [[nodiscard]] OXGN_NPUT_API auto DidActionTrigger(
    const data::AssetKey& action) const -> bool;

  //! Check if action completed this frame
  [[nodiscard]] OXGN_NPUT_API auto DidActionComplete(
    const data::AssetKey& action) const -> bool;

  //! Check if action was canceled this frame
  [[nodiscard]] OXGN_NPUT_API auto DidActionCancel(
    const data::AssetKey& action) const -> bool;

  //! EDGE: Did the action release (Ongoing -> not Ongoing) this frame
  [[nodiscard]] OXGN_NPUT_API auto DidActionRelease(
    const data::AssetKey& action) const -> bool;

  //! EDGE: Was the action value updated at least once this frame
  [[nodiscard]] OXGN_NPUT_API auto DidActionValueUpdate(
    const data::AssetKey& action) const -> bool;

  //! Check if a specific state transition occurred this frame
  [[nodiscard]] OXGN_NPUT_API auto DidActionTransition(
    const data::AssetKey& action, ActionState from, ActionState to) const
    -> bool;

  //! Get all transitions for an action during this frame
  [[nodiscard]] OXGN_NPUT_API auto GetActionTransitions(
    const data::AssetKey& action) const
    -> std::span<const Action::FrameTransition>;

  //! Whether the snapshot has this action.
  [[nodiscard]] OXGN_NPUT_API auto HasAction(const data::AssetKey& action) const
    -> bool;

  //! All that the snapshot knows of its actions, in insertion order.
  [[nodiscard]] auto GetActions() const noexcept -> std::span<const ActionInput>
  {
    return actions_;
  }

  //! Keys of the actions in this snapshot, in insertion order.
  [[nodiscard]] OXGN_NPUT_NDAPI auto GetActionKeys() const
    -> std::vector<data::AssetKey>;

  //! What a person calls the action, or an empty text if there is none.
  [[nodiscard]] OXGN_NPUT_NDAPI auto GetActionName(
    const data::AssetKey& action) const -> std::string_view;

  // -- The mouse --------------------------------------------------------------

  //! Where the mouse was at the end of the input of this frame.
  [[nodiscard]] auto GetMouse() const noexcept -> const MouseState&
  {
    return mouse_;
  }

  // -- Raw event access -------------------------------------------------------
  // Intentionally omitted: raw input events are not part of the snapshot.

  // -- Timing information -----------------------------------------------------
  // Timing is available via FrameContext; not exposed by this snapshot.

private:
  //! Find the action with this key; nullptr if there is none.
  [[nodiscard]] auto FindAction(const data::AssetKey& action) const
    -> const ActionInput*;

  // Value copies: the snapshot does not depend on Action lifetime or on
  // later frames mutating the actions.
  std::vector<ActionInput> actions_;
  MouseState mouse_;
};

} // namespace oxygen::input
