//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <lua.h>

#include <Oxygen/Scripting/Api/Core/Generated.Script.h>
#include <Oxygen/Scripting/Api/Core/Script.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/ScriptTables.h>

namespace oxygen::scripting::api {

auto Script(lua_State* state) -> int
{
  namespace bridge = bindings::bridge;
  const auto declaration = bridge::StackValue { state, 1 };
  if (!declaration.Is(LUA_TTABLE)) {
    bridge::RaiseMistake(state, kScript.full_name,
      bridge::Within("declaration", bridge::WrongType(declaration, "a table")));
  }
  lua_settop(state, 1);
  bindings::RememberScriptTable(state, 1);
  return 1;
}

} // namespace oxygen::scripting::api
