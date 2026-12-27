//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_geometric.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/PhysicsModule/Internal/NodePlace.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::physics::internal {

namespace {

  auto InverseScaleSafe(const Vec3& scale) -> Vec3
  {
    constexpr float kScaleEpsilon = 1.0e-6F;
    auto inv = Vec3 { 1.0F, 1.0F, 1.0F };
    inv.x = std::abs(scale.x) > kScaleEpsilon ? 1.0F / scale.x : 1.0F;
    inv.y = std::abs(scale.y) > kScaleEpsilon ? 1.0F / scale.y : 1.0F;
    inv.z = std::abs(scale.z) > kScaleEpsilon ? 1.0F / scale.z : 1.0F;
    return inv;
  }

  auto Compose(const NodePlace& parent, const NodePlace& local) -> NodePlace
  {
    return {
      .position
      = parent.position + parent.rotation * (local.position * parent.scale),
      .rotation = glm::normalize(parent.rotation * local.rotation),
      .scale = parent.scale * local.scale,
    };
  }

} // namespace

auto ComputeWorldPlace(const scene::SceneNode& node) -> NodePlace
{
  auto ancestry = std::vector<scene::SceneNode> {};
  auto current = std::optional<scene::SceneNode> { node };
  while (current.has_value() && current->IsValid()) {
    ancestry.push_back(*current);
    current = current->GetParent();
  }

  auto world = NodePlace {};
  for (auto& each : ancestry | std::views::reverse) {
    const auto transform = each.GetTransform();
    const auto local = NodePlace {};
    world = Compose(world,
      {
        .position = transform.GetLocalPosition().value_or(local.position),
        .rotation = transform.GetLocalRotation().value_or(local.rotation),
        .scale = transform.GetLocalScale().value_or(local.scale),
      });
  }
  return world;
}

auto ToLocalPose(scene::SceneNode& node, const Vec3& world_position,
  const Quat& world_rotation) -> std::pair<Vec3, Quat>
{
  const auto parent = node.GetParent();
  if (!parent.has_value() || !parent->IsValid()) {
    return { world_position, world_rotation };
  }

  const auto parent_place = ComputeWorldPlace(*parent);
  const auto undo_rotation = glm::inverse(parent_place.rotation);
  const auto relative_position = world_position - parent_place.position;
  return {
    undo_rotation * (relative_position * InverseScaleSafe(parent_place.scale)),
    glm::normalize(undo_rotation * world_rotation),
  };
}

} // namespace oxygen::physics::internal
