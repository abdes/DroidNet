//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Contexts.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Input/Contexts.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kInputInputContextGetIsActive
  = FunctionNames<For<const oxygen::scripting::api::input::InputContext &>(&oxygen::scripting::api::input::GetIsActive)> {
      .name = "is_active",
      .full_name = "InputContext.is_active",
      .parameters = { "self" },
      .comment = "Whether the keys of this set work now.",
    };

inline constexpr auto kInputInputContextActivate
  = FunctionNames<For<const oxygen::scripting::api::input::InputContext &>(&oxygen::scripting::api::input::Activate)> {
      .name = "activate",
      .full_name = "InputContext:activate",
      .parameters = { "self" },
      .comment = "Lets the keys of this set work, from the next frame on. A key that is held already counts once it is pressed again. `false` and why, when it cannot be.",
    };

inline constexpr auto kInputInputContextDeactivate
  = FunctionNames<For<const oxygen::scripting::api::input::InputContext &>(&oxygen::scripting::api::input::Deactivate)> {
      .name = "deactivate",
      .full_name = "InputContext:deactivate",
      .parameters = { "self" },
      .comment = "Switches the keys of this set off, from the next frame on. What is going on with one of them is canceled. `false` and why, when it cannot be.",
    };

//! What `Contexts.h` declares.
struct InputContexts {
  static constexpr const char* kPath = "input";
  static constexpr auto kMembers = std::tuple {
    Property<kInputInputContextGetIsActive> {},
    Function<kInputInputContextActivate> {},
    Function<kInputInputContextDeactivate> {},
  };
};

} // namespace oxygen::scripting::api
