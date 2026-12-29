//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <lua.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Core/QuatBindings.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>

namespace oxygen::scripting::bindings {

auto TryCheckQuat(lua_State* state, const int index) -> observer_ptr<const Quat>
{
  const auto found
    = bridge::Handle<Quat>::Find(bridge::StackValue { state, index });
  return observer_ptr<const Quat> { found.get() };
}

auto PushQuat(lua_State* state, const Quat& value) -> int
{
  bridge::Handle<Quat>::Push(state, value);
  return 1;
}

} // namespace oxygen::scripting::bindings
