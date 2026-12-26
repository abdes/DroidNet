//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>

#include <Oxygen/Scene/Scripting/ScriptingComponent.h>

struct lua_State;

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::scripting::detail {

//! Pushes the `self.params` of an instance: what it reads there are the values
//! that the slot has at that moment, and the last ones once the slot is gone.
/*!
 It cannot be written to. `for name, value in self.params` goes over all.
*/
auto PushInstanceParams(lua_State* state,
  const scene::ScriptingComponent::Slot& slot,
  std::weak_ptr<const scene::Scene> scene) -> void;

} // namespace oxygen::scripting::detail
