//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Mouse.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Input/Mouse.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kInputMouse
  = ConstantNames<&oxygen::scripting::api::input::kMouse> {
      .name = "mouse",
      .comment = "Where the mouse is, and who has it.",
    };

inline constexpr auto kInputMouseGetPosition
  = FunctionNames<For<const oxygen::scripting::api::input::Mouse &>(&oxygen::scripting::api::input::GetPosition)> {
      .name = "position",
      .full_name = "Mouse.position",
      .parameters = { "self" },
      .comment = "Where the mouse is in the picture, in pixels from the top left, also when a user interface lies there. Nil when it is outside the picture.",
    };

inline constexpr auto kInputMouseGetIsOverUi
  = FunctionNames<For<const oxygen::scripting::api::input::Mouse &>(&oxygen::scripting::api::input::GetIsOverUi)> {
      .name = "is_over_ui",
      .full_name = "Mouse.is_over_ui",
      .parameters = { "self" },
      .comment = "Whether a user interface over the scene has the mouse. It gets the clicks then, and the actions of the game do not.",
    };

//! What `Mouse.h` declares.
struct InputMouse {
  static constexpr const char* kPath = "input";
  static constexpr auto kMembers = std::tuple {
    Constant<kInputMouse> {},
    Property<kInputMouseGetPosition> {},
    Property<kInputMouseGetIsOverUi> {},
  };
};

} // namespace oxygen::scripting::api
