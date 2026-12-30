//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Actions.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Input/Actions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

template <> struct Words<oxygen::scripting::api::input::ActionEdge> {
  using Choice = oxygen::scripting::api::input::ActionEdge;
  static constexpr const char* kName = "ActionEdge";
  static constexpr auto kAll = std::array {
    Word { "started", Choice::kStarted },
    Word { "triggered", Choice::kTriggered },
    Word { "completed", Choice::kCompleted },
    Word { "canceled", Choice::kCanceled },
  };
};

inline constexpr auto kInputInputActionGetValue
  = FunctionNames<For<const oxygen::scripting::api::input::InputAction &>(&oxygen::scripting::api::input::GetValue)> {
      .name = "value",
      .full_name = "InputAction.value",
      .parameters = { "self" },
      .comment = "What the action gives now: `true` or `false`, a number, or a vector with two parts, as the action says. It is `false` or zero when nothing is going on.",
    };

inline constexpr auto kInputInputActionGetIsOngoing
  = FunctionNames<For<const oxygen::scripting::api::input::InputAction &>(&oxygen::scripting::api::input::GetIsOngoing)> {
      .name = "is_ongoing",
      .full_name = "InputAction.is_ongoing",
      .parameters = { "self" },
      .comment = "Whether something is held, or has begun. It stays true after a trigger, until the player lets go.",
    };

inline constexpr auto kInputInputActionGetElapsedSeconds
  = FunctionNames<For<const oxygen::scripting::api::input::InputAction &>(&oxygen::scripting::api::input::GetElapsedSeconds)> {
      .name = "elapsed_seconds",
      .full_name = "InputAction.elapsed_seconds",
      .parameters = { "self" },
      .comment = "For how many seconds it has been going on. It is still there in the frame in which it ends. Slow motion does not make it longer.",
    };

inline constexpr auto kInputInputActionGetWasStarted
  = FunctionNames<For<const oxygen::scripting::api::input::InputAction &>(&oxygen::scripting::api::input::GetWasStarted)> {
      .name = "was_started",
      .full_name = "InputAction.was_started",
      .parameters = { "self" },
      .comment = "Whether it began in this frame. In the fixed step, exactly one step sees it.",
    };

inline constexpr auto kInputInputActionGetWasTriggered
  = FunctionNames<For<const oxygen::scripting::api::input::InputAction &>(&oxygen::scripting::api::input::GetWasTriggered)> {
      .name = "was_triggered",
      .full_name = "InputAction.was_triggered",
      .parameters = { "self" },
      .comment = "Whether it happened in this frame, as the input file says: at the press, after a long one, or at the end of one. In the fixed step, exactly one step sees it.",
    };

inline constexpr auto kInputInputActionGetWasCompleted
  = FunctionNames<For<const oxygen::scripting::api::input::InputAction &>(&oxygen::scripting::api::input::GetWasCompleted)> {
      .name = "was_completed",
      .full_name = "InputAction.was_completed",
      .parameters = { "self" },
      .comment = "Whether it ended in this frame, and had triggered before. In the fixed step, exactly one step sees it.",
    };

inline constexpr auto kInputInputActionGetWasCanceled
  = FunctionNames<For<const oxygen::scripting::api::input::InputAction &>(&oxygen::scripting::api::input::GetWasCanceled)> {
      .name = "was_canceled",
      .full_name = "InputAction.was_canceled",
      .parameters = { "self" },
      .comment = "Whether it ended in this frame, and had not triggered, or was interrupted. In the fixed step, exactly one step sees it.",
    };

inline constexpr auto kInputInputActionOn
  = FunctionNames<For<const oxygen::scripting::api::input::InputAction &>(&oxygen::scripting::api::input::On)> {
      .name = "on",
      .full_name = "InputAction:on",
      .parameters = { "self", "edge", "callback", "options" },
      .comment = "Calls `callback` each time that this becomes of the action, with its value. It is called after all hooks of the gameplay phase. To do something in each frame, look at the action instead.",
    };

inline constexpr auto kInputInputActionOnce
  = FunctionNames<For<const oxygen::scripting::api::input::InputAction &>(&oxygen::scripting::api::input::Once)> {
      .name = "once",
      .full_name = "InputAction:once",
      .parameters = { "self", "edge", "callback", "options" },
      .comment = "Calls `callback` the next time that this becomes of the action, and never again.",
    };

//! What `Actions.h` declares.
struct InputActions {
  static constexpr const char* kPath = "input";
  static constexpr auto kMembers = std::tuple {
    Property<kInputInputActionGetValue> {},
    Property<kInputInputActionGetIsOngoing> {},
    Property<kInputInputActionGetElapsedSeconds> {},
    Property<kInputInputActionGetWasStarted> {},
    Property<kInputInputActionGetWasTriggered> {},
    Property<kInputInputActionGetWasCompleted> {},
    Property<kInputInputActionGetWasCanceled> {},
    Function<kInputInputActionOn> {},
    Function<kInputInputActionOnce> {},
  };
};

} // namespace oxygen::scripting::api
