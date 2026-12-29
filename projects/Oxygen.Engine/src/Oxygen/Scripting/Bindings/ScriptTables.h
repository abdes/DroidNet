//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

struct lua_State;

namespace oxygen::scripting::bindings {

//! Remembers the table at \p index as one that `oxygen.script` has made.
auto RememberScriptTable(lua_State* state, int index) -> void;

//! Whether the value at \p index is a table that `oxygen.script` has made.
auto IsScriptTable(lua_State* state, int index) -> bool;

} // namespace oxygen::scripting::bindings
