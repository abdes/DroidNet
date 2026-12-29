//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

namespace oxygen::scripting::api {

//! A type that only Luau can express, for the definitions.
/*!
 A header of the script API declares it as a constant, and functions that take
 `lua_State*` use its name in their type:

 ```cpp
 inline constexpr LuauType kEmitOptions {
   .name = "EventSendOptions",
   .definition = "{ phase: string? }",
 };
 ```
*/
struct LuauType {
  const char* name;
  const char* definition;
};

} // namespace oxygen::scripting::api
