//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <lua.h>

#include <Oxygen/Scripting/Api/Core/Generated.Param.h>
#include <Oxygen/Scripting/Api/Core/Param.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>

// clang-tidy removes the names of template parameters that are references: it
// takes the parentheses that it finds around their values for its own.
// NOLINTBEGIN(readability-redundant-parentheses)
namespace oxygen::scripting::api::param {

namespace {

  namespace bridge = bindings::bridge;

  //! Returns the table that a script has given, with its type.
  template <const auto& kNames> auto Declare(lua_State* state) -> int
  {
    const auto options = bridge::StackValue { state, 1 };
    if (!options.Is(LUA_TTABLE)) {
      bridge::RaiseMistake(state, kNames.full_name,
        bridge::Within("options", bridge::WrongType(options, "a table")));
    }
    lua_settop(state, 1);
    lua_pushstring(state, kNames.name);
    lua_setfield(state, 1, "type");
    return 1;
  }

} // namespace

auto Bool(lua_State* state) -> int { return Declare<kParamBool>(state); }

auto Int(lua_State* state) -> int { return Declare<kParamInt>(state); }

auto Float(lua_State* state) -> int { return Declare<kParamFloat>(state); }

auto String(lua_State* state) -> int { return Declare<kParamString>(state); }

auto Vec2(lua_State* state) -> int { return Declare<kParamVec2>(state); }

auto Vec3(lua_State* state) -> int { return Declare<kParamVec3>(state); }

auto Vec4(lua_State* state) -> int { return Declare<kParamVec4>(state); }

auto Asset(lua_State* state) -> int { return Declare<kParamAsset>(state); }

auto Node(lua_State* state) -> int { return Declare<kParamNode>(state); }

} // namespace oxygen::scripting::api::param
// NOLINTEND(readability-redundant-parentheses)
