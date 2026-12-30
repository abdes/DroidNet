//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionState.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Input/Internal/FrameEdges.h>

using oxygen::input::Action;
using oxygen::input::ActionInput;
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
      actions_.push_back(ActionInput {
          .asset_key = a->GetAssetKey(),
          .name = a->GetName(),
          .state = Action::State {
            .triggered = a->IsTriggered(),
            .ongoing = a->IsOngoing(),
            .completed = a->IsCompleted(),
            .canceled = a->IsCanceled(),
          },
          .value = a->GetValue(),
          .elapsed = a->GetElapsedTime(),
          .value_updated = a->WasValueUpdatedThisFrame(),
          .transitions = { t.begin(), t.end() },
        });
    }
  }
}

InputSnapshot::InputSnapshot(
  std::vector<ActionInput> actions, const oxygen::input::MouseState mouse)
  : actions_(std::move(actions))
  , mouse_(mouse)
{
}

auto InputSnapshot::HasEdges() const -> bool
{
  return std::ranges::any_of(actions_, [](const ActionInput& action) -> bool {
    return !action.transitions.empty();
  });
}

auto InputSnapshot::Join(const InputSnapshot& earlier,
  const InputSnapshot& later) -> std::shared_ptr<const InputSnapshot>
{
  auto joined = std::make_shared<InputSnapshot>(later);
  for (auto& action : joined->actions_) {
    const auto* const before = earlier.FindAction(action.asset_key);
    if (before == nullptr || before->transitions.empty()) {
      continue;
    }
    if (action.transitions.empty()) {
      action.elapsed = before->elapsed;
    }
    action.transitions.insert(action.transitions.begin(),
      before->transitions.begin(), before->transitions.end());
    action.value_updated = action.value_updated || before->value_updated;
  }
  if (earlier.HasEdges() && !later.HasEdges()) {
    joined->mouse_ = earlier.mouse_;
  }
  return joined;
}

auto InputSnapshot::WithoutEdges() const -> std::shared_ptr<const InputSnapshot>
{
  auto quiet = std::make_shared<InputSnapshot>(*this);
  for (auto& action : quiet->actions_) {
    action.transitions.clear();
    action.value_updated = false;
  }
  return quiet;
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

auto InputSnapshot::GetActionElapsedTime(const data::AssetKey& action) const
  -> time::CanonicalDuration
{
  const auto* a = FindAction(action);
  return a != nullptr ? a->elapsed : time::CanonicalDuration {};
}

auto InputSnapshot::DidActionStart(const data::AssetKey& action) const -> bool
{
  const auto* a = FindAction(action);
  if (a == nullptr) {
    return false;
  }
  return internal::HasStarted(a->transitions);
}

auto InputSnapshot::DidActionComplete(const data::AssetKey& action) const
  -> bool
{
  const auto* a = FindAction(action);
  return a != nullptr
    && internal::HasReached(a->transitions, ActionState::kCompleted);
}

auto InputSnapshot::DidActionCancel(const data::AssetKey& action) const -> bool
{
  const auto* a = FindAction(action);
  return a != nullptr
    && internal::HasReached(a->transitions, ActionState::kCanceled);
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
  return a != nullptr
    && internal::HasReached(a->transitions, ActionState::kTriggered);
}

auto InputSnapshot::DidActionRelease(const data::AssetKey& action) const -> bool
{
  const auto* a = FindAction(action);
  return a != nullptr && internal::HasBeenReleased(a->transitions);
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

auto InputSnapshot::HasAction(const data::AssetKey& action) const -> bool
{
  return FindAction(action) != nullptr;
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
  -> const ActionInput*
{
  const auto it = std::ranges::find_if(
    actions_, [&action](const ActionInput& entry) -> bool {
      return entry.asset_key == action;
    });
  return it != actions_.end() ? &*it : nullptr;
}
