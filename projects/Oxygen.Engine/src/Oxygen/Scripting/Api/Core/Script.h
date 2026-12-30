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
  .name = "OxygenScript<P, S>",
  .definition = R"({
  node: SceneNode,
  script: NodeScript,
  params: P,
  state: S,
  say: (self: OxygenScript<P, S>, message: string, values: { [string]: any }?,
    options: EventSendOptions?) -> (),
  on_start: (self: OxygenScript<P, S>) -> (),
  on_fixed_simulation: (self: OxygenScript<P, S>, dt: number) -> (),
  on_fixed_scene_mutation: (self: OxygenScript<P, S>, dt: number) -> (),
  on_gameplay: (self: OxygenScript<P, S>, dt: number) -> (),
  on_scene_mutation: (self: OxygenScript<P, S>, dt: number) -> (),
  on_destroy: (self: OxygenScript<P, S>) -> (),
  [string]: any,
})",
};

//! Declares a script: what others can set (`params`), what they can see
//! (`state`), what they can tell it (`hears`), and what it tells (`says`). The
//! file returns what this returns.
//! \luau <P, S>(declaration: { read params: P?, read state: S?,
//!   read hears: any, read says: any }) -> OxygenScript<P, S>
auto Script(lua_State* state) -> int;

} // namespace oxygen::scripting::api
