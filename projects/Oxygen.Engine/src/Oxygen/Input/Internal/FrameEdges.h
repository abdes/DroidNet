//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <span>

#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionState.h>

//! What happened to an action in a frame, read from its transitions. The
//! action and the snapshot of it give the same answer.
namespace oxygen::input::internal {

using FrameTransitions = std::span<const Action::FrameTransition>;

[[nodiscard]] inline auto HasAny(
  const ActionState states, const ActionState wanted) -> bool
{
  return (states & wanted) != ActionState::kNone;
}

//! Whether an activation began: the action was neither triggered nor ongoing,
//! and became one of them.
[[nodiscard]] inline auto HasStarted(const FrameTransitions transitions) -> bool
{
  constexpr auto kActive = ActionState::kOngoing | ActionState::kTriggered;
  return std::ranges::any_of(
    transitions, [](const Action::FrameTransition& change) -> bool {
      return !HasAny(change.from_state, kActive)
        && HasAny(change.to_state, kActive);
    });
}

//! Whether the action got into `state`, whatever it was before.
[[nodiscard]] inline auto HasReached(
  const FrameTransitions transitions, const ActionState state) -> bool
{
  return std::ranges::any_of(
    transitions, [state](const Action::FrameTransition& change) -> bool {
      return HasAny(change.to_state, state);
    });
}

//! Whether the action was ongoing and is not any more.
[[nodiscard]] inline auto HasBeenReleased(const FrameTransitions transitions)
  -> bool
{
  return std::ranges::any_of(
    transitions, [](const Action::FrameTransition& change) -> bool {
      return HasAny(change.from_state, ActionState::kOngoing)
        && !HasAny(change.to_state, ActionState::kOngoing);
    });
}

} // namespace oxygen::input::internal
