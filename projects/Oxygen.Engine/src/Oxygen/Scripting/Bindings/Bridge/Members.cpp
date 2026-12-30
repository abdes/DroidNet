//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <fmt/format.h>
#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scripting/Bindings/BindingTable.h>
#include <Oxygen/Scripting/Bindings/Bridge/Members.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>

namespace oxygen::scripting::bindings::bridge {

namespace {

  //! The field of a metatable that maps the name of a property to its row.
  constexpr const char* kPropertiesField = "__properties";

  constexpr int kHandle = 1;
  constexpr int kKey = 2;

  auto RegisterValuesAt(lua_State* state, const int oxygen_table_index,
    const BindingNamespaceDescription& description) -> void
  {
    if (description.functions.empty() && description.fields.empty()) {
      return; // it has only types, and needs no table
    }
    const auto top = lua_gettop(state);
    auto table = lua_absindex(state, oxygen_table_index);
    auto rest = description.path;
    while (!rest.empty()) {
      const auto dot = rest.find('.');
      table = PushOxygenSubtable(
        state, table, std::string(rest.substr(0, dot)).c_str());
      rest = dot == std::string_view::npos ? std::string_view {}
                                           : rest.substr(dot + 1);
    }
    RegisterFunctions(state, table, description.functions);
    for (const auto& field : description.fields) {
      field.read(state);
      lua_setfield(state, table, std::string(field.name).c_str());
    }
    lua_settop(state, top);
  }

  auto RegisterClass(lua_State* state, const BindingClass& type) -> void
  {
    if (type.create_metatable != nullptr) {
      type.create_metatable(state);
    }
    luaL_getmetatable(state, std::string(type.metatable).c_str());
    CHECK_F(lua_istable(state, -1),
      "the metatable '{}' has to exist before its members", type.metatable);
    RegisterFunctions(state, -1, type.methods);
    RegisterFunctions(state, -1, type.metamethods);

    // Several headers can give properties to one type.
    lua_getfield(state, -1, kPropertiesField);
    if (!lua_istable(state, -1)) {
      lua_pop(state, 1);
      lua_newtable(state);
      lua_pushvalue(state, -1);
      lua_setfield(state, -3, kPropertiesField);
    }
    for (const auto& property : type.properties) {
      lua_pushlstring(state, property.name.data(), property.name.size());
      // Luau keeps the pointer only; the row is not changed through it.
      // NOLINTNEXTLINE(*-const-cast)
      lua_pushlightuserdata(state, const_cast<BindingField*>(&property));
      lua_rawset(state, -3);
    }
    lua_pop(state, 2); // properties and metatable
  }

  //! What stands for a name in a table.
  auto AddressOf(const char* const name) -> void*
  {
    // Luau keeps the pointer only. NOLINTNEXTLINE(*-const-cast)
    return const_cast<char*>(name);
  }

  //! The row of the property that the key names, or null.
  auto FindPropertyIn(lua_State* state, const int properties)
    -> observer_ptr<const BindingField>
  {
    lua_pushvalue(state, kKey);
    lua_rawget(state, properties);
    const auto* const row
      = static_cast<const BindingField*>(lua_tolightuserdata(state, -1));
    lua_pop(state, 1);
    return observer_ptr { row };
  }

  //! Pushes the method that the key names, and says whether there is one.
  auto TryPushMethod(lua_State* state) -> bool
  {
    const auto key = StackValue { state, kKey };
    if (!key.Is(LUA_TSTRING) || key.Text().starts_with("__")
      || lua_getmetatable(state, kHandle) == 0) {
      return false;
    }
    lua_pushvalue(state, kKey);
    lua_rawget(state, -2);
    lua_remove(state, -2);
    if (lua_isfunction(state, -1)) {
      return true;
    }
    lua_pop(state, 1);
    return false;
  }

  //! Adds the names in the table on the top of the stack.
  auto AddNames(lua_State* state, std::vector<std::string_view>& names) -> void
  {
    lua_pushnil(state);
    while (lua_next(state, -2) != 0) {
      const auto name = StackValue { state, -2 };
      if (name.Is(LUA_TSTRING) && !name.Text().starts_with("__")) {
        names.push_back(name.Text());
      }
      lua_pop(state, 1);
    }
  }

  auto RefuseUnknownMember(lua_State* state) -> bool
  {
    const auto handle = std::string(StackValue { state, kHandle }.TypeName());
    const auto key = StackValue { state, kKey };
    auto names = std::vector<std::string_view> {};
    if (lua_getmetatable(state, kHandle) != 0) {
      AddNames(state, names);
      lua_getfield(state, -1, kPropertiesField);
      AddNames(state, names);
    }
    const auto name = key.Is(LUA_TSTRING) ? key.Text() : key.TypeName();
    PushMistake(state, handle, UnknownName(name, "a member of it", names));
    return false;
  }

  //! Pushes why a closed table has nothing for the key. The function has what
  //! scripts call the table.
  auto RefuseUnknownEntry(lua_State* state) -> bool
  {
    const auto path
      = std::string(StackValue { state, lua_upvalueindex(1) }.Text());
    const auto key = StackValue { state, kKey };
    auto names = std::vector<std::string_view> {};
    lua_pushvalue(state, kHandle);
    AddNames(state, names);
    const auto name = key.Is(LUA_TSTRING) ? key.Text() : key.TypeName();
    PushMistake(state, path, UnknownName(name, "a member of it", names));
    return false;
  }

  //! Pushes why the member that the key names cannot be set.
  auto RefuseAssignment(lua_State* state) -> bool
  {
    const auto handle = std::string(StackValue { state, kHandle }.TypeName());
    PushMistake(state, handle,
      api::Mistake {
        .subject = std::string(StackValue { state, kKey }.Text()),
        .message = "can only be read",
      });
    return false;
  }

  //! Pushes why the member that the key names cannot be read.
  auto RefuseReading(lua_State* state) -> bool
  {
    const auto handle = std::string(StackValue { state, kHandle }.TypeName());
    PushMistake(state, handle,
      api::Mistake {
        .subject = std::string(StackValue { state, kKey }.Text()),
        .message = "can only be set",
      });
    return false;
  }

  auto Assign(lua_State* state, const BindingField& property) -> void
  {
    if (property.write == nullptr) {
      Raising<RefuseAssignment, 0>(state);
    }
    property.write(state);
  }

  //! Where the lookup functions have the table of the properties.
  constexpr int kProperties = lua_upvalueindex(1);

  auto PushMethodOrRefuse(lua_State* state) -> bool
  {
    return TryPushMethod(state) || RefuseUnknownMember(state);
  }

  auto IndexMember(lua_State* state) -> int
  {
    if (const auto property = FindPropertyIn(state, kProperties)) {
      return property->read != nullptr ? property->read(state)
                                       : Raising<RefuseReading, 1>(state);
    }
    return Raising<PushMethodOrRefuse, 1>(state);
  }

  auto RefuseMember(lua_State* state) -> bool
  {
    return TryPushMethod(state) ? RefuseAssignment(state)
                                : RefuseUnknownMember(state);
  }

  auto AssignMember(lua_State* state) -> int
  {
    if (const auto property = FindPropertyIn(state, kProperties)) {
      Assign(state, *property);
      return 0;
    }
    return Raising<RefuseMember, 0>(state);
  }

  //! Where the function for calls has the methods that were called already, by
  //! the address of their names. Luau has each text once, and the metatable
  //! keeps the names.
  constexpr int kCalledMethods = lua_upvalueindex(2);

  //! Pushes why the member that the key names cannot be called.
  auto RefuseCall(lua_State* state) -> bool
  {
    if (FindPropertyIn(state, kProperties) == nullptr) {
      return RefuseUnknownMember(state);
    }
    const auto handle = std::string(StackValue { state, kHandle }.TypeName());
    PushMistake(state, handle,
      api::Mistake {
        .subject = std::string(StackValue { state, kKey }.Text()),
        .message = "is a property, and cannot be called",
      });
    return false;
  }

  //! Finds a method that is called for the first time. When there is none, the
  //! script stops.
  auto FindMethod(lua_State* state, const char* const name) -> LuaFunction
  {
    const auto has_metatable = lua_getmetatable(state, kHandle) != 0;
    if (has_metatable && !std::string_view(name).starts_with("__")) {
      const auto method = lua_rawgetfield(state, -1, name) == LUA_TFUNCTION
        ? lua_tocfunction(state, -1)
        : nullptr;
      if (method != nullptr) {
        lua_rawsetp(state, kCalledMethods, AddressOf(name));
        lua_pop(state, 1);
        return method;
      }
    }
    lua_settop(state, kHandle);
    lua_pushstring(state, name);
    Raising<RefuseCall, 0>(state);
    return nullptr;
  }

  //! What Luau calls for `node:translate(v)`, with the name of the method.
  /*!
   Without it, Luau would ask `IndexMember` for the method, and then call it. So
   each call of a method would come into C++ twice.
  */
  auto CallMethod(lua_State* state) -> int
  {
    const auto* const name = lua_namecallatom(state, nullptr);
    lua_rawgetp(state, kCalledMethods, AddressOf(name));
    const auto known = lua_tocfunction(state, -1);
    lua_pop(state, 1);
    return known != nullptr ? known(state) : FindMethod(state, name)(state);
  }

} // namespace

auto Register(lua_State* state, const int oxygen_table_index,
  const std::span<const BindingNamespaceDescription> descriptions) -> void
{
  for (const auto& description : descriptions) {
    // A value can be of one of the types.
    for (const auto& type : description.classes) {
      RegisterClass(state, type);
    }
    RegisterValuesAt(state, oxygen_table_index, description);
  }
}

auto CloseTables(lua_State* state, const int index, const std::string_view path)
  -> void
{
  const auto table = lua_absindex(state, index);
  lua_pushnil(state);
  while (lua_next(state, table) != 0) {
    const auto name = StackValue { state, -2 };
    // A constant is closed already, and is a value of its own.
    const bool is_open_table = name.Is(LUA_TSTRING) && lua_istable(state, -1)
      && lua_getreadonly(state, -1) == 0;
    if (is_open_table) {
      CloseTables(state, -1, fmt::format("{}.{}", path, name.Text()));
    }
    lua_pop(state, 1);
  }
  constexpr LuaFunction kRefuseEntry = Raising<RefuseUnknownEntry, 0>;
  lua_createtable(state, 0, 1);
  lua_pushlstring(state, path.data(), path.size());
  lua_pushcclosure(state, kRefuseEntry, "__index", 1);
  lua_setfield(state, -2, "__index");
  lua_pushboolean(state, 0);
  lua_setfield(state, -2, "__metatable");
  lua_setreadonly(state, -1, 1);
  lua_setmetatable(state, table);
  lua_setreadonly(state, table, 1);
}

auto AddMemberLookup(lua_State* state) -> void
{
  lua_newtable(state);
  lua_pushvalue(state, -1);
  lua_setfield(state, -3, kPropertiesField);
  lua_pushvalue(state, -1);
  lua_newtable(state);
  lua_pushcclosure(state, CallMethod, "__namecall", 2);
  lua_setfield(state, -3, "__namecall");
  lua_pushvalue(state, -1);
  lua_pushcclosure(state, IndexMember, "__index", 1);
  lua_setfield(state, -3, "__index");
  lua_pushcclosure(state, AssignMember, "__newindex", 1);
  lua_setfield(state, -2, "__newindex");
}

} // namespace oxygen::scripting::bindings::bridge
