//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <fmt/format.h>
#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/Members.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/Bridge/TypeDefinitions.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/OrNil.h>

namespace oxygen::scripting::bindings::bridge {

//! How a script holds something of C++ as userdata.
/*!
 - `kName` is its type in the definitions, and `kMetatable` the name of its
   metatable in the registry.
 - `Find(value)` is the thing in a value, or null for another value.
 - `Push(state, thing)` pushes it.
 - `CreateMetatable(state)` is there when the bridge owns the metatable.
 - `ToText(thing)`, if there is one, is what `tostring` returns.
 - `AreSame(left, right)` says when two are the same thing, for a type that
   cannot be compared.
 - `PushIdentity(state, thing)`, for a type of which a script has one handle for
   each thing, pushes a value that no other thing has. So a handle can be the
   key of a table. `IsThere(thing)` says whether the thing still exists, when it
   can be gone and another one can get its identity.
 - `Fault(thing)`, for a type that is a value, says why a function cannot take
   it. It is empty for a good one.

 The `Handles.h` of a module has one for each of its types. For a new one,
 derive from `OwnedHandle`.
*/
template <typename T> struct Handle;

template <typename T>
concept HandleType
  = requires(lua_State* state, const StackValue& value, const T& thing) {
      { Handle<T>::Find(value) } -> std::same_as<observer_ptr<T>>;
      Handle<T>::Push(state, thing);
      std::string(Handle<T>::kName);
      std::string(Handle<T>::kMetatable);
    };

//! What is wrong with a thing that a script gives to a function. Its own
//! members can always be read.
template <HandleType T>
auto FindFault(const T& thing) -> std::optional<api::Mistake>
{
  if constexpr (requires { Handle<T>::Fault(thing); }) {
    if (const auto fault = Handle<T>::Fault(thing); !fault.empty()) {
      return api::Mistake { .subject = {}, .message = std::string(fault) };
    }
  }
  return std::nullopt;
}

//! What the registry has to know of a type of userdata.
template <HandleType T> auto ClassOf() -> BindingClass
{
  auto type = BindingClass {};
  type.name = Handle<T>::kName;
  type.metatable = Handle<T>::kMetatable;
  if constexpr (requires { Handle<T>::CreateMetatable; }) {
    type.create_metatable = Handle<T>::CreateMetatable;
  }
  return type;
}

template <HandleType T> struct Conversion<T> {
  static auto Matches(const StackValue& value) -> bool
  {
    return Handle<T>::Find(value) != nullptr;
  }

  //! Reads a copy. An `Argument` works with the one that the script has.
  static auto Read(const StackValue& value) -> ReadResult<T>
  {
    const auto found = Handle<T>::Find(value);
    if (found == nullptr) {
      return Err(WrongType(value, fmt::format("a {}", Handle<T>::kName)));
    }
    if (auto fault = FindFault(*found)) {
      return Err(*std::move(fault));
    }
    return Ok(T { *found });
  }

  static auto Write(lua_State* state, const T& thing) -> void
  {
    Handle<T>::Push(state, thing);
  }

  static auto Describe(TypeDefinitions& types, Origin /*origin*/) -> std::string
  {
    types.AddClass(ClassOf<T>());
    return Handle<T>::kName;
  }
};

//! A handle, or a `nil` that the script has written.
template <HandleType T> struct Conversion<api::OrNil<T>> {
  static auto Read(const StackValue& value) -> ReadResult<api::OrNil<T>>
  {
    if (value.IsLeftOut()) {
      return Err(api::Mistake {
        .subject = {},
        .message = fmt::format("must be given: a {}, or nil", Handle<T>::kName),
      });
    }
    auto read = Conversion<std::optional<T>>::Read(value);
    if (!read) {
      return Err(std::move(read).error());
    }
    return Ok(api::OrNil<T> { *std::move(read) });
  }

  static auto Describe(TypeDefinitions& types, const Origin origin)
    -> std::string
  {
    return Conversion<std::optional<T>>::Describe(types, origin);
  }
};

//! Userdata whose type is only known to the bridge. `T` can be compared, or its
//! handle has `AreSame`.
template <typename T, int kTag> struct OwnedHandle {
  static auto Find(const StackValue& value) -> observer_ptr<T>
  {
    return observer_ptr {
      static_cast<T*>(lua_touserdatatagged(value.State(), value.Index(), kTag)),
    };
  }

  static auto Push(lua_State* state, T thing) -> void
  {
    if constexpr (requires { Handle<T>::PushIdentity(state, thing); }) {
      if (!TryPushKnown(state, thing)) {
        Make(state, std::move(thing));
        Remember(state);
      }
    } else {
      Make(state, std::move(thing));
    }
  }

  static auto CreateMetatable(lua_State* state) -> void
  {
    if (luaL_newmetatable(state, Handle<T>::kMetatable) == 0) {
      lua_pop(state, 1); // another area uses the type too
      return;
    }
    lua_setuserdatadtor(state, kTag, Destroy);
    lua_pushstring(state, Handle<T>::kName);
    lua_setfield(state, -2, "__type");
    AddMemberLookup(state);
    lua_pushcfunction(state, AreEqual, "__eq");
    lua_setfield(state, -2, "__eq");
    if constexpr (requires { Handle<T>::ToText; }) {
      lua_pushcfunction(state, ToString, "__tostring");
      lua_setfield(state, -2, "__tostring");
    }
    lua_setuserdatametatable(state, kTag);
    if constexpr (requires(const T& thing) {
                    Handle<T>::PushIdentity(state, thing);
                  }) {
      MakeKnown(state);
    }
  }

private:
  static auto Make(lua_State* state, T thing) -> void
  {
    auto* const memory
      = lua_newuserdatataggedwithmetatable(state, sizeof(T), kTag);
    std::construct_at(static_cast<T*>(memory), std::move(thing));
  }

  //=== One handle for each thing ===---------------------------------------//

  //! Where the registry has the handles that scripts hold, by identity.
  static auto KnownKey() -> void*
  {
    static char key = 0;
    return &key;
  }

  //! The table holds no handle: one that no script has any more goes.
  static auto MakeKnown(lua_State* state) -> void
  {
    lua_newtable(state);
    lua_createtable(state, 0, 1);
    lua_pushstring(state, "vs");
    lua_setfield(state, -2, "__mode");
    lua_setmetatable(state, -2);
    lua_rawsetp(state, LUA_REGISTRYINDEX, KnownKey());
  }

  //! Pushes the handle that scripts have for this thing already.
  static auto TryPushKnown(lua_State* state, const T& thing) -> bool
  {
    lua_rawgetp(state, LUA_REGISTRYINDEX, KnownKey());
    Handle<T>::PushIdentity(state, thing);
    lua_rawget(state, -2);
    lua_remove(state, -2);
    const auto known = Find(StackValue { state, -1 });
    if (known != nullptr && StillExists(*known)) {
      return true;
    }
    lua_pop(state, 1);
    return false;
  }

  //! Remembers the handle on the top of the stack.
  static auto Remember(lua_State* state) -> void
  {
    lua_rawgetp(state, LUA_REGISTRYINDEX, KnownKey());
    Handle<T>::PushIdentity(state, *Find(StackValue { state, -2 }));
    lua_pushvalue(state, -3);
    lua_rawset(state, -3);
    lua_pop(state, 1);
  }

  static auto StillExists(const T& thing) -> bool
  {
    if constexpr (requires { Handle<T>::IsThere(thing); }) {
      return Handle<T>::IsThere(thing);
    } else {
      return true;
    }
  }
  static auto Destroy(lua_State* /*state*/, void* memory) -> void
  {
    std::destroy_at(static_cast<T*>(memory));
  }

  static auto ToString(lua_State* state) -> int
  {
    const auto thing = Find(StackValue { state, 1 });
    const auto text
      = thing != nullptr ? Handle<T>::ToText(*thing) : std::string {};
    lua_pushlstring(state, text.data(), text.size());
    return 1;
  }

  static auto AreEqual(lua_State* state) -> int
  {
    const auto left = Find(StackValue { state, 1 });
    const auto right = Find(StackValue { state, 2 });
    const bool are_equal
      = left != nullptr && right != nullptr && Compare(*left, *right);
    lua_pushboolean(state, are_equal ? 1 : 0);
    return 1;
  }

  static auto Compare(const T& left, const T& right) -> bool
  {
    if constexpr (requires { Handle<T>::AreSame; }) {
      return Handle<T>::AreSame(left, right);
    } else {
      return left == right;
    }
  }
};

} // namespace oxygen::scripting::bindings::bridge
