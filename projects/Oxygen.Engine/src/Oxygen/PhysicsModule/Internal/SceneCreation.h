//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <span>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::physics {
class PhysicsModule;
} // namespace oxygen::physics

namespace oxygen::physics::internal {

//! Creates all that `physics` describes, in the scene that `module` observes:
//! bodies first, then what ties them together.
/*!
 It stops at the first thing that fails. What it has created until then is known
 to `module`, which removes it.

 @param nodes The nodes of the scene, by their index in its file.
*/
[[nodiscard]] auto CreateScenePhysics(observer_ptr<PhysicsModule> module,
  std::span<const scene::SceneNode> nodes, const CookedScenePhysics& physics)
  -> Result<void, ScenePhysicsFailure>;

} // namespace oxygen::physics::internal
