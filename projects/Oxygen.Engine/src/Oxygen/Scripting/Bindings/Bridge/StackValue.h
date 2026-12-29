//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <string_view>

#include <lua.h>
#include <lualib.h>

namespace oxygen::scripting::bindings::bridge {

//! A value on the stack of Luau, while it stays there.
class StackValue {
public:
  //! \p index may count from the top; it is remembered from the bottom.
  StackValue(lua_State* state, const int index)
    : state_(state)
    , index_(lua_absindex(state, index))
  {
  }

  [[nodiscard]] auto State() const -> lua_State* { return state_; }
  [[nodiscard]] auto Index() const -> int { return index_; }

  [[nodiscard]] auto Is(const lua_Type type) const -> bool
  {
    return lua_type(state_, index_) == type;
  }

  //! An argument that is left out is nil for whoever writes the script.
  [[nodiscard]] auto IsNil() const -> bool
  {
    return lua_isnoneornil(state_, index_);
  }

  //! Whether the script has not written the argument, not even as nil.
  [[nodiscard]] auto IsLeftOut() const -> bool
  {
    return lua_isnone(state_, index_);
  }

  //! What a script calls the type, such as `number` or `SceneNode`.
  [[nodiscard]] auto TypeName() const -> std::string_view
  {
    return IsNil() ? "nil" : luaL_typename(state_, index_);
  }

  //! Only for a string. Another type would be changed into one where it is.
  [[nodiscard]] auto Text() const -> std::string_view
  {
    auto length = std::size_t { 0 };
    const auto* const text = lua_tolstring(state_, index_, &length);
    return { text, length };
  }

  //! Only for a number.
  [[nodiscard]] auto Number() const -> double
  {
    return lua_tonumber(state_, index_);
  }

private:
  lua_State* state_;
  int index_;
};

} // namespace oxygen::scripting::bindings::bridge
