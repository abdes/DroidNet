//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Script.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Script.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kScript
  = LuauFunctionNames<&oxygen::scripting::api::Script> {
      .name = "script",
      .full_name = "oxygen.script",
      .type = "<P, S>(declaration: { read params: P?, read state: S?, read hears: any, read says: any }) -> OxygenScript<P, S>",
      .comment = "Declares a script: what others can set (`params`), what they can see (`state`), what they can tell it (`hears`), and what it tells (`says`). The file returns what this returns.",
    };

//! What `Script.h` declares.
struct CoreScript {
  static constexpr const char* kPath = "";
  static constexpr auto kMembers = std::tuple {
    TypeAlias<oxygen::scripting::api::kOxygenScript> {},
    LuauFunction<kScript> {},
  };
};

} // namespace oxygen::scripting::api
