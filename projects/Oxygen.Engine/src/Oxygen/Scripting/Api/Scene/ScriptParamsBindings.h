//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>

#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/Scripts.h>

struct lua_State;

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::scripting::bindings {

//! Pushes the `self.params` of an instance: what it reads there are the values
//! that the slot has at that moment, and the last ones once the slot is gone.
/*!
 It cannot be written to. `for name, value in self.params` goes over all.
*/
auto PushOwnParams(lua_State* state,
  const scene::SceneNode::Scripting::Slot& slot,
  std::weak_ptr<const scene::Scene> scene) -> void;

//! Pushes the `params` of a script for others, who can also set them. The
//! script has to be there.
auto PushParamsOf(lua_State* state, const api::scene::NodeScript& script)
  -> void;

} // namespace oxygen::scripting::bindings
