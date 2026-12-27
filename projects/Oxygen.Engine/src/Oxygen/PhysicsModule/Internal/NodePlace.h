//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <utility>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::physics::internal {

//! Where a node is, how it is turned, and how large it is.
struct NodePlace final {
  Vec3 position { 0.0F, 0.0F, 0.0F };
  Quat rotation { 1.0F, 0.0F, 0.0F, 0.0F };
  Vec3 scale { 1.0F, 1.0F, 1.0F };
};

//! The place of a node in the world, with all that was written since the last
//! update of the scene. It is put together from the local places of the node
//! and of all above it.
[[nodiscard]] auto ComputeWorldPlace(const scene::SceneNode& node) -> NodePlace;

//! Position and rotation that `node` needs, below its parent as it is now, to
//! be at a place in the world.
[[nodiscard]] auto ToLocalPose(scene::SceneNode& node,
  const Vec3& world_position, const Quat& world_rotation)
  -> std::pair<Vec3, Quat>;

} // namespace oxygen::physics::internal
