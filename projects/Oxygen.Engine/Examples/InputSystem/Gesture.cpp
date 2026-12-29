//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "InputSystem/Gesture.h"
#include "InputSystem/InputWatch.h"

#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionTriggers.h>
#include <Oxygen/Input/InputActionMapping.h>
#include <Oxygen/Platform/Input.h>

namespace oxygen::examples::input_system {

namespace {

  constexpr auto kShort = Seconds { 0.12F };
  constexpr auto kPause = Seconds { 0.25F };

  using Slot = platform::InputSlot;
  using Moves = std::vector<KeyMove>;

  auto CanBeHeld(const Slot& slot) -> bool
  {
    return slot.IsKeyboardKey() || slot.IsMouseButton();
  }

  auto Of(const time::CanonicalDuration duration) -> Seconds
  {
    return Seconds { duration.get() };
  }

  auto Hold(const Slot& key, const Seconds length, const Seconds at = {})
    -> Moves
  {
    return {
      { .at = at, .key = key, .is_down = true },
      { .at = at + length, .key = key, .is_down = false },
    };
  }

  //! The moves with another key around them, which is held first.
  auto Within(const Slot& other, Moves moves, const Seconds lead) -> Moves
  {
    for (auto& move : moves) {
      move.at += lead;
    }
    const auto end = moves.back().at + kShort;
    moves.insert(moves.begin(), { .at = {}, .key = other, .is_down = true });
    moves.push_back({ .at = end, .key = other, .is_down = false });
    return moves;
  }

  auto KeyOf(const std::weak_ptr<const input::Action>& action,
    const InputWatch& watch) -> std::optional<Slot>
  {
    const auto there = action.lock();
    const auto mapping
      = there != nullptr ? watch.FindMapping(there->GetName()) : nullptr;
    return mapping != nullptr && CanBeHeld(mapping->GetSlot())
      ? std::optional { mapping->GetSlot() }
      : std::nullopt;
  }

  auto ComboGesture(const input::ActionTriggerCombo& combo,
    const InputWatch& watch) -> std::optional<Gesture>
  {
    auto moves = Moves {};
    auto at = Seconds {};
    for (const auto& step : combo.GetComboSteps()) {
      const auto key = KeyOf(step.action, watch);
      if (!key) {
        return std::nullopt;
      }
      constexpr auto kInTime = 0.45F;
      at += moves.empty() ? Seconds {} : Of(step.time_to_complete) * kInTime;
      std::ranges::move(Hold(*key, kShort, at), std::back_inserter(moves));
    }
    // Without its last step.
    auto mistake = Moves { moves.begin(), moves.end() - 2 };
    return Gesture {
      .right = std::move(moves),
      .mistake = std::move(mistake),
      .mistake_name = "Give up",
    };
  }

  //! How long the key of an action is held until it triggers.
  auto TimeToTrigger(const std::weak_ptr<const input::Action>& action,
    const InputWatch& watch) -> Seconds
  {
    const auto there = action.lock();
    const auto mapping
      = there != nullptr ? watch.FindMapping(there->GetName()) : nullptr;
    if (mapping != nullptr) {
      for (const auto& trigger : mapping->GetTriggers()) {
        if (trigger->GetType() == input::ActionTriggerType::kHold) {
          return Of(static_cast<const input::ActionTriggerHold&>(*trigger)
              .GetHoldDurationThreshold());
        }
      }
    }
    return {};
  }

  auto ChainGesture(const input::ActionTriggerChain& chain, const Slot& key,
    const InputWatch& watch) -> std::optional<Gesture>
  {
    const auto first = KeyOf(chain.GetLinkedAction(), watch);
    if (!first) {
      return std::nullopt;
    }
    const auto ready = TimeToTrigger(chain.GetLinkedAction(), watch);
    const auto delay = Of(chain.GetMaxDelay());
    auto gesture = Gesture {
      .right = Within(*first, Hold(key, kShort),
        ready + (delay > Seconds {} ? delay * 0.4F : kPause)),
    };
    if (ready > Seconds {}) {
      gesture.mistake = Within(*first, Hold(key, kShort), ready * 0.4F);
      gesture.mistake_name = "Too early";
    } else if (delay > Seconds {}) {
      gesture.mistake = Within(*first, Hold(key, kShort), delay * 1.6F);
      gesture.mistake_name = "Too late";
    } else {
      gesture.mistake = Hold(key, kShort);
      gesture.mistake_name = "Without " + std::string { first->GetName() };
    }
    return gesture;
  }

  //! What the trigger alone wants from the key of its mapping.
  auto GestureOf(const input::ActionTrigger& trigger, const Slot& key,
    const InputWatch& watch) -> std::optional<Gesture>
  {
    using enum input::ActionTriggerType;
    const auto held
      = [&key](const Seconds right, const Seconds wrong) -> Gesture {
      return {
        .right = Hold(key, right),
        .mistake = Hold(key, wrong),
        .mistake_name = wrong < right ? "Too early" : "Too slow",
      };
    };
    switch (trigger.GetType()) {
    case kPressed:
      return Gesture { .right = Hold(key, kPause) };
    case kReleased:
      return Gesture { .right = Hold(key, Seconds { 0.7F }) };
    case kDown:
      return Gesture { .right = Hold(key, Seconds { 1.2F }) };
    case kHold: {
      const auto time = Of(static_cast<const input::ActionTriggerHold&>(trigger)
          .GetHoldDurationThreshold());
      return held((time * 1.4F) + kPause, time * 0.4F);
    }
    case kHoldAndRelease: {
      const auto time
        = Of(static_cast<const input::ActionTriggerHoldAndRelease&>(trigger)
            .GetHoldDurationThreshold());
      return held((time * 2.0F) + Seconds { 0.6F }, time * 0.4F);
    }
    case kPulse: {
      const auto time = Of(
        static_cast<const input::ActionTriggerPulse&>(trigger).GetInterval());
      return held(time * 4.5F, time * 0.5F);
    }
    case kTap: {
      const auto time = Of(static_cast<const input::ActionTriggerTap&>(trigger)
          .GetTapTimeThreshold());
      return held(time * 0.4F, (time * 2.0F) + kPause);
    }
    case kChord: {
      const auto other = KeyOf(
        static_cast<const input::ActionTriggerChord&>(trigger).GetChordAction(),
        watch);
      return other
        ? std::optional { Gesture {
            .right = Within(*other, Hold(key, Seconds { 1.0F }), kPause),
          } }
        : std::nullopt;
    }
    case kActionChain:
      return ChainGesture(
        static_cast<const input::ActionTriggerChain&>(trigger), key, watch);
    case kCombo:
      return ComboGesture(
        static_cast<const input::ActionTriggerCombo&>(trigger), watch);
    }
    return std::nullopt;
  }

} // namespace

auto FindGesture(const input::InputActionMapping& mapping,
  const InputWatch& watch) -> std::optional<Gesture>
{
  using enum input::ActionTriggerType;
  const auto& triggers = mapping.GetTriggers();
  if (triggers.empty() || !CanBeHeld(mapping.GetSlot())) {
    return std::nullopt;
  }
  // The one that fires: an explicit one, or the first that is alone in saying
  // so.
  const auto looks_at_others = [](const auto& trigger) -> bool {
    return trigger->GetType() == kChord || trigger->GetType() == kActionChain;
  };
  auto main = std::ranges::find_if(triggers,
    [](const auto& trigger) -> bool { return trigger->IsExplicit(); });
  if (main == triggers.end()) {
    main = std::ranges::find_if(triggers, [&](const auto& trigger) -> bool {
      return trigger->IsImplicit() && !looks_at_others(trigger);
    });
  }
  if (main == triggers.end()) {
    main = std::ranges::find_if(triggers,
      [](const auto& trigger) -> bool { return trigger->IsImplicit(); });
  }
  if (main == triggers.end()) {
    return std::nullopt;
  }
  auto gesture = GestureOf(**main, mapping.GetSlot(), watch);
  if (!gesture) {
    return std::nullopt;
  }
  for (auto it = triggers.begin(); it != triggers.end(); ++it) {
    if (it == main || !(*it)->IsImplicit() || (*it)->GetType() != kChord) {
      continue;
    }
    const auto other = KeyOf(
      static_cast<const input::ActionTriggerChord&>(**it).GetChordAction(),
      watch);
    if (!other) {
      return std::nullopt;
    }
    gesture->mistake = gesture->right;
    gesture->mistake_name = "Without " + std::string { other->GetName() };
    gesture->right = Within(*other, std::move(gesture->right), kPause);
  }
  return gesture;
}

auto GesturePlayer::LetGo() -> void
{
  // What went down and has not come up yet.
  for (; next_ < moves_.size(); ++next_) {
    const auto& move = moves_[next_];
    const auto went_down = [&move](const KeyMove& before) -> bool {
      return before.is_down && before.key == move.key;
    };
    if (!move.is_down
      && std::ranges::any_of(moves_.begin(),
        moves_.begin() + static_cast<std::ptrdiff_t>(next_), went_down)) {
      send_(move.key, false);
    }
  }
}

auto GesturePlayer::Play(std::vector<KeyMove> moves) -> void
{
  LetGo();
  moves_ = std::move(moves);
  std::ranges::stable_sort(moves_, {}, &KeyMove::at);
  next_ = 0U;
  time_ = {};
}

auto GesturePlayer::Advance(const Seconds step) -> void
{
  for (; next_ < moves_.size() && moves_[next_].at <= time_; ++next_) {
    send_(moves_[next_].key, moves_[next_].is_down);
  }
  time_ += step;
}

} // namespace oxygen::examples::input_system
