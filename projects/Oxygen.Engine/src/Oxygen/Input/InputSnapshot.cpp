//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionState.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/InputSnapshot.h>

using oxygen::input::Action;
using oxygen::input::ActionState;
using oxygen::input::ActionValue;
using oxygen::input::InputSnapshot;

InputSnapshot::InputSnapshot(
  const std::vector<std::shared_ptr<Action>>& actions,
  const oxygen::input::MouseState mouse)
  : mouse_(mouse)
{
  actions_.reserve(actions.size());
  for (const auto& a : actions) {
    if (a) {
      const auto t = a->GetFrameTransitions();
      actions_.push_back(Entry {
          .asset_key = a->GetAssetKey(),
          .name = a->GetName(),
          .state = Action::State {
            .triggered = a->IsTriggered(),
            .ongoing = a->IsOngoing(),
            .completed = a->IsCompleted(),
            .canceled = a->IsCanceled(),
          },
          .value = a->GetValue(),
          .value_updated = a->WasValueUpdatedThisFrame(),
          .transitions = { t.begin(), t.end() },
        });
    }
  }
}

auto InputSnapshot::IsActionTriggered(const data::AssetKey& action) const
  -> bool
{
  const auto* a = FindAction(action);
  return (a != nullptr) ? a->state.triggered : false;
}

auto InputSnapshot::IsActionOngoing(const data::AssetKey& action) const -> bool
{
  const auto* a = FindAction(action);
  return (a != nullptr) ? a->state.ongoing : false;
}

auto InputSnapshot::IsActionCompleted(const data::AssetKey& action) const
  -> bool
{
  const auto* a = FindAction(action);
  return (a != nullptr) ? a->state.completed : false;
}

auto InputSnapshot::IsActionCanceled(const data::AssetKey& action) const -> bool
{
  const auto* a = FindAction(action);
  return (a != nullptr) ? a->state.canceled : false;
}

auto InputSnapshot::IsActionIdle(const data::AssetKey& action) const -> bool
{
  const auto* a = FindAction(action);
  return (a != nullptr) ? !(a->state.ongoing || a->state.triggered)
                        : true; // Default to idle if action not found
}

auto InputSnapshot::GetActionValue(const data::AssetKey& action) const
  -> ActionValue
{
  const auto* a = FindAction(action);
  return (a != nullptr) ? a->value : ActionValue {};
}

auto InputSnapshot::DidActionStart(const data::AssetKey& action) const -> bool
{
  const auto* a = FindAction(action);
  if (a == nullptr) {
    return false;
  }
  bool saw_start_edge = false; // within-frame Ongoing edge
  for (const auto& t :
    std::span<const Action::FrameTransition>(a->transitions)) {
    const bool from_none = (t.from_state == ActionState::kNone);
    const bool from_ongoing
      = static_cast<bool>(t.from_state & ActionState::kOngoing);
    const bool to_ongoing
      = static_cast<bool>(t.to_state & ActionState::kOngoing);
    const bool to_triggered
      = static_cast<bool>(t.to_state & ActionState::kTriggered);
    if (from_none && to_triggered) {
      return true;
    }
    if (!from_ongoing && to_ongoing) {
      saw_start_edge = true;
    }
    if (saw_start_edge && to_triggered) {
      return true;
    }
  }
  return false;
}

auto InputSnapshot::DidActionComplete(const data::AssetKey& action) const
  -> bool
{
  return DidActionTransition(
           action, ActionState::kOngoing, ActionState::kCompleted)
    || DidActionTransition(
      action, ActionState::kTriggered, ActionState::kCompleted);
}

auto InputSnapshot::DidActionCancel(const data::AssetKey& action) const -> bool
{
  return DidActionTransition(
           action, ActionState::kOngoing, ActionState::kCanceled)
    || DidActionTransition(
      action, ActionState::kTriggered, ActionState::kCanceled);
}

auto InputSnapshot::GetActionStateFlags(const data::AssetKey& action) const
  -> ActionState
{
  const auto* a = FindAction(action);
  if (a == nullptr) {
    return ActionState::kNone;
  }
  return a->state.ToActionState();
}

auto InputSnapshot::DidActionTrigger(const data::AssetKey& action) const -> bool
{
  const auto* a = FindAction(action);
  if (a == nullptr) {
    return false;
  }
  return std::ranges::any_of(
    std::span<const Action::FrameTransition>(a->transitions),
    [](const Action::FrameTransition& t) -> bool {
      return static_cast<bool>(t.to_state & ActionState::kTriggered);
    });
}

auto InputSnapshot::DidActionRelease(const data::AssetKey& action) const -> bool
{
  const auto* a = FindAction(action);
  if (a == nullptr) {
    return false;
  }
  return std::ranges::any_of(
    std::span<const Action::FrameTransition>(a->transitions),
    [](const auto& t) -> bool {
      const bool from_ongoing
        = static_cast<bool>(t.from_state & ActionState::kOngoing);
      const bool to_ongoing
        = static_cast<bool>(t.to_state & ActionState::kOngoing);
      return from_ongoing && !to_ongoing;
    });
}

auto InputSnapshot::DidActionValueUpdate(const data::AssetKey& action) const
  -> bool
{
  const auto* a = FindAction(action);
  return (a != nullptr) ? a->value_updated : false;
}

auto InputSnapshot::DidActionTransition(
  const data::AssetKey& action, ActionState from, ActionState to) const -> bool
{
  const auto* a = FindAction(action);
  if (a == nullptr) {
    return false;
  }

  return std::ranges::any_of(
    std::span<const Action::FrameTransition>(a->transitions),
    [from, to](const Action::FrameTransition& t) -> bool {
      return t.from_state == from && t.to_state == to;
    });
}

auto InputSnapshot::GetActionTransitions(const data::AssetKey& action) const
  -> std::span<const Action::FrameTransition>
{
  const auto* a = FindAction(action);
  return (a != nullptr)
    ? std::span<const Action::FrameTransition>(a->transitions)
    : std::span<const Action::FrameTransition> {};
}

auto InputSnapshot::GetActionKeys() const -> std::vector<data::AssetKey>
{
  std::vector<data::AssetKey> keys;
  keys.reserve(actions_.size());
  for (const auto& entry : actions_) {
    keys.push_back(entry.asset_key);
  }
  return keys;
}

auto InputSnapshot::GetActionName(const data::AssetKey& action) const
  -> std::string_view
{
  const auto* const entry = FindAction(action);
  return entry != nullptr ? std::string_view { entry->name }
                          : std::string_view {};
}

auto InputSnapshot::FindAction(const data::AssetKey& action) const
  -> const Entry*
{
  const auto it
    = std::ranges::find_if(actions_, [&action](const Entry& entry) -> bool {
        return entry.asset_key == action;
      });
  return it != actions_.end() ? &*it : nullptr;
}
