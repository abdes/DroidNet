//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scripting/Bindings/Vocabulary/LuauType.h>

struct lua_State;

//! What a script declares in the `params` of `oxygen.script`.
/*!
 Tools read a declaration without running it (see ScriptAnalyzer). When the
 script runs, each function returns its table, with the name of the function as
 its `type`. For the definitions, it returns what the parameter has in
 `self.params`.
*/
namespace oxygen::scripting::api::param {

inline constexpr LuauType kBoolOptions {
  .name = "ParamBoolOptions",
  .definition = "{ default: boolean?, description: string? }",
};

inline constexpr LuauType kNumberOptions {
  .name = "ParamNumberOptions",
  .definition = "{ default: number?, min: number?, max: number?, "
                "step: number?, unit: string?, description: string? }",
};

inline constexpr LuauType kStringOptions {
  .name = "ParamStringOptions",
  .definition = "{ default: string?, options: { string }?, "
                "description: string? }",
};

inline constexpr LuauType kVectorOptions {
  .name = "ParamVectorOptions",
  .definition = "{ default: { number }?, min: number?, max: number?, "
                "step: number?, unit: string?, color: boolean?, "
                "description: string? }",
};

//! What a script has in `self.params` for each kind of asset.
inline constexpr LuauType kAssetValues {
  .name = "ParamAssetValues",
  .definition = "{ input_action: InputAction?, "
                "input_mapping_context: InputContext?, material: string?, "
                "geometry: string?, scene: string?, script: string?, "
                "physics_material: string?, collision_shape: string?, "
                "physics_scene: string? }",
};

inline constexpr LuauType kNodeOptions {
  .name = "ParamNodeOptions",
  .definition = "{ description: string? }",
};

//! Something that is on or off.
//! \luau (options: ParamBoolOptions) -> boolean
auto Bool(lua_State* state) -> int;

//! A whole number.
//! \luau (options: ParamNumberOptions) -> number
auto Int(lua_State* state) -> int;

//! A number.
//! \luau (options: ParamNumberOptions) -> number
auto Float(lua_State* state) -> int;

//! A text, or one of several.
//! \luau (options: ParamStringOptions) -> string
auto String(lua_State* state) -> int;

//! Two numbers.
//! \luau (options: ParamVectorOptions) -> vector
auto Vec2(lua_State* state) -> int;

//! Three numbers, such as a position or a color.
//! \luau (options: ParamVectorOptions) -> vector
auto Vec3(lua_State* state) -> int;

//! Four numbers.
//! \luau (options: ParamVectorOptions) -> { number }
auto Vec4(lua_State* state) -> int;

//! An asset of some kind, such as a material. An input action and a set of keys
//! are things that the script asks and switches.
//! \luau <K>(options: { read kind: K & keyof<ParamAssetValues>,
//!   read description: string? }) -> index<ParamAssetValues, K>
auto Asset(lua_State* state) -> int;

//! A node of the scene.
//! \luau (options: ParamNodeOptions) -> SceneNode?
auto Node(lua_State* state) -> int;

} // namespace oxygen::scripting::api::param
