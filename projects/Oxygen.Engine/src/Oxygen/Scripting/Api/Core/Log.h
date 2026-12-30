//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

struct lua_State;

namespace oxygen::scripting::api::log {

//! Writes the values to the log, for following each step. Not in a release.
//! \luau (...any) -> ()
auto Trace(lua_State* state) -> int;

//! Writes the values to the log, for finding a mistake. Not in a release.
//! \luau (...any) -> ()
auto Debug(lua_State* state) -> int;

//! Writes the values to the log, as information.
//! \luau (...any) -> ()
auto Info(lua_State* state) -> int;

//! Writes the values to the log, as a warning.
//! \luau (...any) -> ()
auto Warn(lua_State* state) -> int;

//! Writes the values to the log, as an error. The script goes on.
//! \luau (...any) -> ()
auto Error(lua_State* state) -> int;

} // namespace oxygen::scripting::api::log
