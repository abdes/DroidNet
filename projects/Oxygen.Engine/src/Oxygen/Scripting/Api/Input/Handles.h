//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>

#include <lua.h>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Input/Actions.h>
#include <Oxygen/Scripting/Api/Input/Contexts.h>
#include <Oxygen/Scripting/Api/Input/Mouse.h>
#include <Oxygen/Scripting/Api/Scene/RayHandle.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/Handle.h>
#include <Oxygen/Scripting/Bindings/Bridge/Listening.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Bindings/Bridge/TypeDefinitions.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>

namespace oxygen::scripting::bindings::bridge {

//! The value of an action. An axis with two parts is a vector whose `z` is 0.
template <> struct Conversion<oxygen::input::ActionValue> {
  static auto Write(lua_State* state, const oxygen::input::ActionValue& value)
    -> void
  {
    using Type = oxygen::input::ActionValueType;
    switch (value.GetType()) {
    case Type::kBool:
      lua_pushboolean(state, value.GetAs<bool>() ? 1 : 0);
      break;
    case Type::kAxis1D:
      lua_pushnumber(state, value.GetAs<Axis1D>().x);
      break;
    case Type::kAxis2D: {
      const auto& axis = value.GetAs<Axis2D>();
      lua_pushvector(state, axis.x, axis.y, 0.0F);
      break;
    }
    }
  }

  //! Which of the three it is, stands in the input file. The author knows it,
  //! and calculates with it.
  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "any";
  }
};

template <>
struct Handle<api::input::InputAction>
  : OwnedHandle<api::input::InputAction, kTagInputAction> {
  static constexpr const char* kName = "InputAction";
  static constexpr const char* kMetatable = "oxygen.input.action";

  static auto PushIdentity(
    lua_State* state, const api::input::InputAction& action) -> void
  {
    const auto key = data::to_string(action.Key());
    lua_pushlstring(state, key.data(), key.size());
  }

  static auto ToText(const api::input::InputAction& action) -> std::string
  {
    return "InputAction(" + data::to_string(action.Key()) + ")";
  }
};

template <>
struct Handle<api::input::InputContext>
  : OwnedHandle<api::input::InputContext, kTagInputContext> {
  static constexpr const char* kName = "InputContext";
  static constexpr const char* kMetatable = "oxygen.input.context";

  static auto PushIdentity(
    lua_State* state, const api::input::InputContext& context) -> void
  {
    const auto key = data::to_string(context.Key());
    lua_pushlstring(state, key.data(), key.size());
  }

  static auto ToText(const api::input::InputContext& context) -> std::string
  {
    return "InputContext(" + data::to_string(context.Key()) + ")";
  }
};

template <>
struct Handle<api::input::Mouse> : OwnedHandle<api::input::Mouse, kTagMouse> {
  static constexpr const char* kName = "Mouse";
  static constexpr const char* kMetatable = "oxygen.input.mouse";
};

} // namespace oxygen::scripting::bindings::bridge
