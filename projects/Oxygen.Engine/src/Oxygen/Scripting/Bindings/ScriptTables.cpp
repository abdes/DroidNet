//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <lua.h>

#include <Oxygen/Scripting/Bindings/ScriptTables.h>

namespace oxygen::scripting::bindings {

namespace {

  //! Registry key of the weak-keyed set of tables `oxygen.script` returned.
  constexpr const char* kScriptTablesKey = "oxygen.script.tables";

  auto PushScriptTables(lua_State* state) -> void
  {
    lua_getfield(state, LUA_REGISTRYINDEX, kScriptTablesKey);
    if (lua_istable(state, -1)) {
      return;
    }
    lua_pop(state, 1);
    lua_newtable(state); // set
    lua_newtable(state); // metatable
    lua_pushstring(state, "k");
    lua_setfield(state, -2, "__mode");
    lua_setmetatable(state, -2);
    lua_pushvalue(state, -1);
    lua_setfield(state, LUA_REGISTRYINDEX, kScriptTablesKey);
  }

} // namespace

auto RememberScriptTable(lua_State* state, const int index) -> void
{
  const int table = lua_absindex(state, index);
  PushScriptTables(state);
  lua_pushvalue(state, table);
  lua_pushboolean(state, 1);
  lua_rawset(state, -3);
  lua_pop(state, 1);
}

auto IsScriptTable(lua_State* state, const int index) -> bool
{
  if (!lua_istable(state, index)) {
    return false;
  }
  const int table = lua_absindex(state, index);
  PushScriptTables(state);
  lua_pushvalue(state, table);
  lua_rawget(state, -2);
  const bool recorded = lua_toboolean(state, -1) != 0;
  lua_pop(state, 2);
  return recorded;
}

} // namespace oxygen::scripting::bindings
