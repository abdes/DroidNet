//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Param.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Param.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kParamBool
  = LuauFunctionNames<&oxygen::scripting::api::param::Bool> {
      .name = "bool",
      .full_name = "oxygen.param.bool",
      .type = "(options: ParamBoolOptions) -> boolean",
      .comment = "Something that is on or off.",
    };

inline constexpr auto kParamInt
  = LuauFunctionNames<&oxygen::scripting::api::param::Int> {
      .name = "int",
      .full_name = "oxygen.param.int",
      .type = "(options: ParamNumberOptions) -> number",
      .comment = "A whole number.",
    };

inline constexpr auto kParamFloat
  = LuauFunctionNames<&oxygen::scripting::api::param::Float> {
      .name = "float",
      .full_name = "oxygen.param.float",
      .type = "(options: ParamNumberOptions) -> number",
      .comment = "A number.",
    };

inline constexpr auto kParamString
  = LuauFunctionNames<&oxygen::scripting::api::param::String> {
      .name = "string",
      .full_name = "oxygen.param.string",
      .type = "(options: ParamStringOptions) -> string",
      .comment = "A text, or one of several.",
    };

inline constexpr auto kParamVec2
  = LuauFunctionNames<&oxygen::scripting::api::param::Vec2> {
      .name = "vec2",
      .full_name = "oxygen.param.vec2",
      .type = "(options: ParamVectorOptions) -> vector",
      .comment = "Two numbers.",
    };

inline constexpr auto kParamVec3
  = LuauFunctionNames<&oxygen::scripting::api::param::Vec3> {
      .name = "vec3",
      .full_name = "oxygen.param.vec3",
      .type = "(options: ParamVectorOptions) -> vector",
      .comment = "Three numbers, such as a position or a color.",
    };

inline constexpr auto kParamVec4
  = LuauFunctionNames<&oxygen::scripting::api::param::Vec4> {
      .name = "vec4",
      .full_name = "oxygen.param.vec4",
      .type = "(options: ParamVectorOptions) -> { number }",
      .comment = "Four numbers.",
    };

inline constexpr auto kParamAsset
  = LuauFunctionNames<&oxygen::scripting::api::param::Asset> {
      .name = "asset",
      .full_name = "oxygen.param.asset",
      .type = "<K>(options: { read kind: K & keyof<ParamAssetValues>, read description: string? }) -> index<ParamAssetValues, K>",
      .comment = "An asset of some kind, such as a material. An input action and a set of keys are things that the script asks and switches.",
    };

inline constexpr auto kParamNode
  = LuauFunctionNames<&oxygen::scripting::api::param::Node> {
      .name = "node",
      .full_name = "oxygen.param.node",
      .type = "(options: ParamNodeOptions) -> SceneNode?",
      .comment = "A node of the scene.",
    };

//! What `Param.h` declares.
struct CoreParam {
  static constexpr const char* kPath = "param";
  static constexpr auto kMembers = std::tuple {
    TypeAlias<oxygen::scripting::api::param::kBoolOptions> {},
    TypeAlias<oxygen::scripting::api::param::kNumberOptions> {},
    TypeAlias<oxygen::scripting::api::param::kStringOptions> {},
    TypeAlias<oxygen::scripting::api::param::kVectorOptions> {},
    TypeAlias<oxygen::scripting::api::param::kAssetValues> {},
    TypeAlias<oxygen::scripting::api::param::kNodeOptions> {},
    LuauFunction<kParamBool> {},
    LuauFunction<kParamInt> {},
    LuauFunction<kParamFloat> {},
    LuauFunction<kParamString> {},
    LuauFunction<kParamVec2> {},
    LuauFunction<kParamVec3> {},
    LuauFunction<kParamVec4> {},
    LuauFunction<kParamAsset> {},
    LuauFunction<kParamNode> {},
  };
};

} // namespace oxygen::scripting::api
