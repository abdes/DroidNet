//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scripting/Bindings/Vocabulary/LuauType.h>

struct lua_State;

//! What stands in the table `oxygen` itself.
namespace oxygen::scripting::api {

//! A script with its parameters. The engine calls those of its functions that
//! it has. All can be left out. The type does not say so, because Luau would
//! then not know what `self` and `dt` are in them.
inline constexpr LuauType kOxygenScript {
  .name = "OxygenScript<P>",
  .definition = R"({
  node: SceneNode,
  script: NodeScript,
  params: P,
  on_start: (self: OxygenScript<P>) -> (),
  on_fixed_simulation: (self: OxygenScript<P>, dt: number) -> (),
  on_gameplay: (self: OxygenScript<P>, dt: number) -> (),
  on_scene_mutation: (self: OxygenScript<P>, dt: number) -> (),
  on_destroy: (self: OxygenScript<P>) -> (),
  [string]: any,
})",
};

//! Declares a script and its parameters. The file returns what this returns.
//! \luau <P>(declaration: { read params: P? }) -> OxygenScript<P>
auto Script(lua_State* state) -> int;

} // namespace oxygen::scripting::api
