//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <span>
#include <string>
#include <string_view>

#include <lua.h>

#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>

namespace oxygen::scripting::bindings::bridge {

//! Says what a value has to be, and what it is instead.
auto WrongType(const StackValue& value, std::string_view expected)
  -> api::Mistake;

//! Says that nothing is called \p name, and which of \p known may be meant.
auto UnknownName(std::string_view name, std::string_view expected,
  std::span<const std::string_view> known) -> api::Mistake;

//! Says that a function cannot be called in \p phase, and when it can.
auto NotAllowed(core::PhaseId phase, std::span<const core::PhaseId> allowed)
  -> api::Mistake;

//! Puts the name of what holds a value before the one that is wrong in it.
auto Within(std::string_view name, api::Mistake mistake) -> api::Mistake;

//! Pushes the text of a mistake. It begins with the line of the script, and
//! with \p where, the function or the property that was used.
auto PushMistake(lua_State* state, std::string_view where,
  const api::Mistake& mistake) -> void;

//! Stops the script with a mistake.
/*!
 It is for functions that take `lua_State*`. Luau raises a C++ exception, so the
 objects of the caller are destroyed.
*/
[[noreturn]] auto RaiseMistake(lua_State* state, std::string_view where,
  const api::Mistake& mistake) -> void;

//! For `Raising`: all that has been pushed.
inline constexpr int kAllPushed = -1;

//! A function for Luau that raises the error which \p kTry has pushed.
/*!
 \p kTry returns false when it has pushed one. All of its C++ objects are gone
 when the error is raised.
*/
template <auto kTry, int kResults> auto Raising(lua_State* state) -> int
{
  if constexpr (kResults == kAllPushed) {
    const auto top = lua_gettop(state);
    if (!kTry(state)) {
      lua_error(state);
    }
    return lua_gettop(state) - top;
  } else {
    if (!kTry(state)) {
      lua_error(state);
    }
    return kResults;
  }
}

} // namespace oxygen::scripting::bindings::bridge
