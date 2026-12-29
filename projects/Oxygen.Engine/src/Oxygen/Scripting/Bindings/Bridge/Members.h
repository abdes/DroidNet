//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <span>
#include <string_view>

#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>

struct lua_State;

namespace oxygen::scripting::bindings::bridge {

//! Makes everything that \p descriptions have available to scripts: functions
//! in the tables below `oxygen`, and methods and properties on the handles. The
//! descriptions have to live as long as \p state.
auto Register(lua_State* state, int oxygen_table_index,
  std::span<const BindingNamespaceDescription> descriptions) -> void;

//! The function that registers one header of the script API.
template <NamespaceDescribeFn kDescribe>
auto RegisterArea(lua_State* state, const int oxygen_table_index) -> void
{
  Register(state, oxygen_table_index, kDescribe());
}

//! Closes the table `oxygen` and all tables in it, once everything is
//! registered: \p path is what scripts call the table at \p index.
/*!
 All scripts share these tables. So none can change what another one calls, and
 a name that a table does not have is a mistake, as it is for a handle.
*/
auto CloseTables(lua_State* state, int index, std::string_view path) -> void;

//! Makes the metatable on the top of the stack look up the methods and the
//! properties that are registered for it. A name that it does not have is a
//! mistake.
auto AddMemberLookup(lua_State* state) -> void;

} // namespace oxygen::scripting::bindings::bridge
