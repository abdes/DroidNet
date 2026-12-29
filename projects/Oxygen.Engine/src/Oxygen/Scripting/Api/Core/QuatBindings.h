//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>

struct lua_State;

//! \file
//! Rotations for the modules whose bindings are still written by hand. The
//! others take and return a `Quat`.

namespace oxygen::scripting::bindings {

//! The rotation at `index`, or null for any other value.
auto TryCheckQuat(lua_State* state, int index) -> observer_ptr<const Quat>;

//! Pushes a rotation, and returns 1.
auto PushQuat(lua_State* state, const Quat& value) -> int;

} // namespace oxygen::scripting::bindings
