//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "InputSystem/InputWatch.h"
#include <fmt/format.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionTriggers.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/CodeInput.h>
#include <Oxygen/Input/InputActionMapping.h>
#include <Oxygen/Input/InputMappingContext.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/Platform/Input.h>

namespace oxygen::examples::input_system {

namespace {

  constexpr std::string_view kInputOwner = "Examples/InputSystem";
  constexpr auto kAboveAll = std::numeric_limits<std::int32_t>::max();

  auto NameOf(const std::weak_ptr<const input::Action>& action) -> std::string
  {
    const auto there = action.lock();
    return there != nullptr ? there->GetName() : std::string { "nothing" };
  }

  auto InSeconds(const time::CanonicalDuration duration) -> std::string
  {
    return fmt::format("{:.3g} s", Seconds { duration.get() }.count());
  }

  auto Describe(const input::ActionTrigger& trigger) -> std::string
  {
    using enum input::ActionTriggerType;
    switch (trigger.GetType()) {
    case kPressed:
      return "pressed";
    case kReleased:
      return "released";
    case kDown:
      return "down";
    case kHold:
      return "hold "
        + InSeconds(static_cast<const input::ActionTriggerHold&>(trigger)
            .GetHoldDurationThreshold());
    case kHoldAndRelease:
      return "let go after "
        + InSeconds(
          static_cast<const input::ActionTriggerHoldAndRelease&>(trigger)
            .GetHoldDurationThreshold());
    case kPulse:
      return "each "
        + InSeconds(
          static_cast<const input::ActionTriggerPulse&>(trigger).GetInterval());
    case kTap:
      return "tap "
        + InSeconds(static_cast<const input::ActionTriggerTap&>(trigger)
            .GetTapTimeThreshold());
    case kChord:
      return "with "
        + NameOf(static_cast<const input::ActionTriggerChord&>(trigger)
            .GetChordAction());
    case kActionChain: {
      const auto& chain
        = static_cast<const input::ActionTriggerChain&>(trigger);
      const auto after = "after " + NameOf(chain.GetLinkedAction());
      return chain.GetMaxDelay() > time::CanonicalDuration {}
        ? after + ", within " + InSeconds(chain.GetMaxDelay())
        : after;
    }
    case kCombo: {
      auto text = std::string {};
      for (const auto& step :
        static_cast<const input::ActionTriggerCombo&>(trigger)
          .GetComboSteps()) {
        text += text.empty() ? "" : ", ";
        text += step.action->GetName();
      }
      return text;
    }
    }
    return {};
  }

  auto AsAxis(const input::ActionValue& value) -> Axis2D
  {
    switch (value.GetType()) {
    case input::ActionValueType::kBool:
      break;
    case input::ActionValueType::kAxis1D:
      return { .x = value.GetAs<Axis1D>().x, .y = 0.0F };
    case input::ActionValueType::kAxis2D:
      return value.GetAs<Axis2D>();
    }
    return { .x = 0.0F, .y = 0.0F };
  }

  auto AddOnce(std::vector<platform::InputSlot>& slots,
    const platform::InputSlot& slot) -> void
  {
    if (!std::ranges::contains(slots, slot)) {
      slots.push_back(slot);
    }
  }

  //! Whether the second one says the same as the first and adds only time.
  auto GoesOn(const Stretch& last, const Stretch& next) -> bool
  {
    const bool has_edge = next.started || next.completed || next.canceled;
    const bool is_same = last.key_is_down == next.key_is_down
      && last.ongoing == next.ongoing && last.triggered == next.triggered;
    const bool has_same_value
      = last.value.x == next.value.x && last.value.y == next.value.y;
    return !has_edge && is_same && has_same_value;
  }

  auto Show(Track& track, const Stretch& now, const Seconds step) -> void
  {
    constexpr auto kOnShow = Seconds { 0.9F };
    if (now.canceled) {
      track.shown = ShownState::kCanceled;
    } else if (now.completed) {
      track.shown = ShownState::kCompleted;
    } else if (now.triggered) {
      track.shown = ShownState::kTriggered;
    } else {
      track.shown_for -= step;
      if (track.shown_for <= Seconds {}) {
        track.shown = now.ongoing ? ShownState::kOngoing : ShownState::kIdle;
      }
      return;
    }
    track.shown_for = kOnShow;
  }

} // namespace

auto DescribeTriggers(const input::InputActionMapping& mapping) -> std::string
{
  auto text = std::string {};
  for (const auto& trigger : mapping.GetTriggers()) {
    text += text.empty() ? "" : ", ";
    text += trigger->IsBlocker() ? "not " : "";
    text += Describe(*trigger);
  }
  return text;
}

auto to_string(const ShownState state) -> std::string_view
{
  switch (state) {
  case ShownState::kIdle:
    return "idle";
  case ShownState::kOngoing:
    return "ongoing";
  case ShownState::kTriggered:
    return "triggered";
  case ShownState::kCompleted:
    return "completed";
  case ShownState::kCanceled:
    return "canceled";
  }
  return "";
}

InputWatch::InputWatch(const observer_ptr<engine::InputSystem> input)
  : input_(input)
{
}

InputWatch::~InputWatch() = default;

auto InputWatch::BeginScene() -> void
{
  of_the_program_.clear();
  for (const auto& entry : input_->GetMappingContexts()) {
    of_the_program_.push_back(entry.mapping_context->GetAssetKey());
  }
  known_.clear();
  tracks_.clear();
  sets_.clear();
  keys_.clear();
  key_context_.reset();
}

auto InputWatch::ContextsOfScene() const -> std::vector<
  observer_ptr<const engine::InputSystem::InputMappingContextEntry>>
{
  auto found = std::vector<
    observer_ptr<const engine::InputSystem::InputMappingContextEntry>> {};
  for (const auto& entry : input_->GetMappingContexts()) {
    if (entry.mapping_context != key_context_
      && !std::ranges::contains(
        of_the_program_, entry.mapping_context->GetAssetKey())) {
      found.emplace_back(&entry);
    }
  }
  return found;
}

auto InputWatch::FollowContexts() -> void
{
  const auto contexts = ContextsOfScene();
  const auto is_known = [this](const auto& entry) -> bool {
    return std::ranges::contains(known_, entry->mapping_context);
  };
  if (contexts.size() == known_.size()
    && std::ranges::all_of(contexts, is_known)) {
    return;
  }
  known_.clear();
  for (const auto& entry : contexts) {
    known_.push_back(entry->mapping_context);
    for (const auto& mapping : entry->mapping_context->GetMappings()) {
      const auto action = mapping->GetAction();
      auto track = std::ranges::find(tracks_, action, &Track::action);
      if (track == tracks_.end()) {
        track = tracks_.insert(tracks_.end(),
          { .action = action, .trigger = DescribeTriggers(*mapping) });
      }
      AddOnce(track->keys, mapping->GetSlot());
    }
  }
  std::erase_if(tracks_, [this](const Track& track) -> bool {
    return std::ranges::none_of(
      known_, [&track](const Context& context) -> bool {
        return std::ranges::any_of(
          context->GetMappings(), [&track](const auto& mapping) -> bool {
            return mapping->GetAction() == track.action;
          });
      });
  });
  WatchKeys();
}

auto InputWatch::WatchKeys() -> void
{
  if (key_context_ != nullptr) {
    input_->RemoveMappingContext(key_context_);
    for (const auto& key : keys_) {
      input_->RemoveAction(key.is_down);
    }
  }
  keys_.clear();
  key_context_ = input::MakeCodeContext(kInputOwner, "keys");
  for (const auto& track : tracks_) {
    for (const auto& slot : track.keys) {
      const bool can_be_held = slot.IsKeyboardKey() || slot.IsMouseButton();
      if (!can_be_held
        || std::ranges::contains(keys_, slot, &WatchedKey::slot)) {
        continue;
      }
      const auto is_down = input::MakeCodeAction(kInputOwner,
        std::string { slot.GetName() }, input::ActionValueType::kBool);
      const auto mapping
        = std::make_shared<input::InputActionMapping>(is_down, slot);
      const auto down = std::make_shared<input::ActionTriggerDown>();
      down->MakeExplicit();
      mapping->AddTrigger(down);
      key_context_->AddMapping(mapping);
      input_->AddAction(is_down);
      keys_.push_back({ .slot = slot, .is_down = is_down });
    }
  }
  input_->AddMappingContext(key_context_, kAboveAll);
  input_->ActivateMappingContext(key_context_);
}

auto InputWatch::DescribeSets() -> void
{
  // Who has a key: the first of the active sets that takes it.
  struct Taken {
    platform::InputSlot slot;
    std::string by;
  };
  auto taken = std::vector<Taken> {};
  sets_.clear();
  for (const auto& entry : ContextsOfScene() | std::views::reverse) {
    auto set = KeySet {
      .name = entry->mapping_context->GetName(),
      .priority = entry->priority,
      .is_active = entry->is_active,
      .rows = {},
    };
    auto takes = std::vector<Taken> {};
    for (const auto& mapping : entry->mapping_context->GetMappings()) {
      const auto& slot = mapping->GetSlot();
      const auto action = mapping->GetAction();
      auto row
        = std::ranges::find(set.rows, action->GetName(), &KeySet::Row::action);
      if (row == set.rows.end()) {
        row = set.rows.insert(set.rows.end(),
          {
            .keys = {},
            .action = action->GetName(),
            .trigger = DescribeTriggers(*mapping),
            .taken_by = {},
          });
      }
      AddOnce(row->keys, slot);
      if (const auto found = std::ranges::find(taken, slot, &Taken::slot);
        found != taken.end()) {
        row->taken_by = found->by;
      }
      if (entry->is_active && action->ConsumesInput()) {
        takes.push_back({ .slot = slot, .by = set.name });
      }
    }
    std::ranges::move(takes, std::back_inserter(taken));
    sets_.push_back(std::move(set));
  }
}

auto InputWatch::Record(
  const input::InputSnapshot& snapshot, const Seconds step) -> void
{
  FollowContexts();
  DescribeSets();
  for (auto& track : tracks_) {
    const auto& key = track.action->GetAssetKey();
    const auto now = Stretch {
      .length = step,
      .key_is_down = std::ranges::any_of(track.keys,
        [this](
          const platform::InputSlot& slot) -> bool { return IsDown(slot); }),
      .ongoing = snapshot.IsActionOngoing(key),
      .triggered = snapshot.DidActionTrigger(key),
      .started = snapshot.DidActionStart(key),
      .completed = snapshot.DidActionComplete(key),
      .canceled = snapshot.DidActionCancel(key),
      .value = AsAxis(snapshot.GetActionValue(key)),
    };
    track.counts.started += now.started ? 1U : 0U;
    track.counts.triggered += now.triggered ? 1U : 0U;
    track.counts.completed += now.completed ? 1U : 0U;
    track.counts.canceled += now.canceled ? 1U : 0U;
    track.elapsed = Seconds { snapshot.GetActionElapsedTime(key).get() };
    Show(track, now, step);

    auto& stretches = track.stretches;
    if (!stretches.empty() && GoesOn(stretches.back(), now)) {
      stretches.back().length += step;
    } else {
      stretches.push_back(now);
    }
    auto length = Seconds {};
    for (const auto& stretch : stretches) {
      length += stretch.length;
    }
    while (
      stretches.size() > 1U && length - stretches.front().length >= kMemory) {
      length -= stretches.front().length;
      stretches.pop_front();
    }
  }
}

auto InputWatch::Forget() -> void
{
  for (auto& track : tracks_) {
    track.stretches.clear();
    track.counts = {};
    track.shown = ShownState::kIdle;
    track.shown_for = {};
  }
}

auto InputWatch::IsDown(const platform::InputSlot& key) const -> bool
{
  const auto found = std::ranges::find(keys_, key, &WatchedKey::slot);
  return found != keys_.end() && found->is_down->IsOngoing();
}

auto InputWatch::FindMapping(const std::string_view action) const
  -> std::shared_ptr<const input::InputActionMapping>
{
  for (const auto& entry : ContextsOfScene() | std::views::reverse) {
    if (!entry->is_active) {
      continue;
    }
    for (const auto& mapping : entry->mapping_context->GetMappings()) {
      if (mapping->GetAction()->GetName() == action) {
        return mapping;
      }
    }
  }
  return nullptr;
}

} // namespace oxygen::examples::input_system
