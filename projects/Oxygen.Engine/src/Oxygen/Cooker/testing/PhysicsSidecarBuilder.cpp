//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Content/Loaders/PhysicsSceneLoader.h>
#include <Oxygen/Cooker/Import/Internal/AssetReferenceBuilder.h>
#include <Oxygen/Cooker/testing/PhysicsSidecarBuilder.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/SceneBuilder.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorHash.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/PhysicsSceneEncoder.h>
#include <Oxygen/Data/SceneAsset.h>

namespace oxygen::cooker::testing {

namespace {

  namespace physics = data::pak::physics;

} // namespace

auto PhysicsSidecarBuilder::Claim(const SceneNode node)
  -> data::pak::world::SceneNodeIndexT
{
  if (owner_.has_value() && *owner_ != node.Owner()) {
    throw std::invalid_argument(
      "the bindings of a sidecar name the nodes of one scene");
  }
  owner_ = node.Owner();
  highest_node_ = std::max(highest_node_, node.Index());
  return node.Index();
}

auto PhysicsSidecarBuilder::RigidBody(const SceneNode node,
  const data::AssetKey& shape, const data::AssetKey& material,
  physics::RigidBodyBindingRecord record) -> PhysicsSidecarBuilder&
{
  record.node_index = Claim(node);
  record.shape_asset_key = shape;
  record.material_asset_key = material;
  rigid_bodies_.push_back(record);
  return *this;
}

auto PhysicsSidecarBuilder::Collider(const SceneNode node,
  const data::AssetKey& shape, const data::AssetKey& material,
  physics::ColliderBindingRecord record) -> PhysicsSidecarBuilder&
{
  record.node_index = Claim(node);
  record.shape_asset_key = shape;
  record.material_asset_key = material;
  colliders_.push_back(record);
  return *this;
}

auto PhysicsSidecarBuilder::Character(const SceneNode node,
  const data::AssetKey& shape, physics::CharacterBindingRecord record)
  -> PhysicsSidecarBuilder&
{
  record.node_index = Claim(node);
  record.shape_asset_key = shape;
  characters_.push_back(record);
  return *this;
}

auto PhysicsSidecarBuilder::SoftBody(const SceneNode node,
  const data::AssetKey& topology, physics::SoftBodyBindingRecord record,
  data::SoftBodyVertexLists vertices) -> PhysicsSidecarBuilder&
{
  record.node_index = Claim(node);
  record.topology_asset_key = topology;
  soft_bodies_.push_back({ .record = record, .vertices = std::move(vertices) });
  return *this;
}

auto PhysicsSidecarBuilder::Joint(const SceneNode a,
  const std::optional<SceneNode> b, const data::AssetKey& constraint,
  physics::JointBindingRecord record) -> PhysicsSidecarBuilder&
{
  record.node_index_a = Claim(a);
  record.node_index_b
    = b.has_value() ? Claim(*b) : physics::kWorldAttachmentNodeIndex;
  record.constraint_asset_key = constraint;
  joints_.push_back(record);
  return *this;
}

auto PhysicsSidecarBuilder::Vehicle(const SceneNode node,
  const data::AssetKey& constraint, physics::VehicleBindingRecord record)
  -> PhysicsSidecarBuilder&
{
  record.node_index = Claim(node);
  record.constraint_asset_key = constraint;
  vehicles_.push_back({ .record = record, .wheels = {} });
  return *this;
}

auto PhysicsSidecarBuilder::Wheel(
  const SceneNode vehicle, const VehicleWheel& wheel) -> PhysicsSidecarBuilder&
{
  auto record = wheel.record;
  record.vehicle_node_index = Claim(vehicle);
  record.wheel_node_index = Claim(wheel.node);
  record.axle_index = wheel.axle;
  record.side = wheel.side;
  wheels_.push_back(record);
  return *this;
}

auto PhysicsSidecarBuilder::Aggregate(const SceneNode node,
  physics::AggregateBindingRecord record) -> PhysicsSidecarBuilder&
{
  record.node_index = Claim(node);
  aggregates_.push_back(record);
  return *this;
}

auto PhysicsSidecarBuilder::Backend(
  const data::pak::physics::PhysicsBackend backend) -> PhysicsSidecarBuilder&
{
  backend_ = backend;
  return *this;
}

auto PhysicsSidecarBuilder::Bytes(const data::AssetKey& scene_key,
  const std::span<const std::byte> scene_bytes,
  const std::string_view name) const -> std::vector<std::byte>
{
  const auto scene = data::SceneAsset(scene_key, scene_bytes);
  const auto node_count = static_cast<uint32_t>(scene.GetNodes().size());
  if (owner_.has_value() && highest_node_ >= node_count) {
    throw std::invalid_argument("a binding names a node the scene '"
      + to_string(scene_key) + "' does not hold");
  }

  auto vehicles = vehicles_;
  for (const auto& wheel : wheels_) {
    const auto vehicle = std::ranges::find(vehicles, wheel.vehicle_node_index,
      [](const data::VehicleBinding& binding) -> auto {
        return binding.record.node_index;
      });
    if (vehicle == vehicles.end()) {
      throw std::invalid_argument("a wheel names a node without a vehicle");
    }
    vehicle->wheels.push_back(wheel);
  }

  auto bytes = data::EncodePhysicsScene({
    .name = name,
    .target_scene_key = scene_key,
    .target_node_count = node_count,
    .target_node_layout_hash = data::ComputeNodeLayoutHash(scene.GetNodes()),
    .backend = backend_,
    .rigid_bodies = rigid_bodies_,
    .colliders = colliders_,
    .characters = characters_,
    .soft_bodies = soft_bodies_,
    .joints = joints_,
    .vehicles = std::move(vehicles),
    .aggregates = aggregates_,
  });
  data::StampDescriptorHash(bytes);

  detail::CheckWithLoader("sidecar '" + std::string(name) + "'", bytes,
    References(scene_key), content::loaders::LoadPhysicsSceneAsset);
  return bytes;
}

auto PhysicsSidecarBuilder::References(const data::AssetKey& scene_key) const
  -> data::AssetReferences
{
  auto references = content::import::AssetReferenceBuilder {};
  references.AddLogical(scene_key, data::AssetType::kScene);
  for (const auto& record : rigid_bodies_) {
    references.AddAsset(
      record.shape_asset_key, data::AssetType::kCollisionShape);
    references.AddAsset(
      record.material_asset_key, data::AssetType::kPhysicsMaterial);
  }
  for (const auto& record : colliders_) {
    references.AddAsset(
      record.shape_asset_key, data::AssetType::kCollisionShape);
    references.AddAsset(
      record.material_asset_key, data::AssetType::kPhysicsMaterial);
  }
  for (const auto& record : characters_) {
    references.AddAsset(
      record.shape_asset_key, data::AssetType::kCollisionShape);
    references.AddAsset(
      record.inner_shape_asset_key, data::AssetType::kCollisionShape);
  }
  for (const auto& body : soft_bodies_) {
    references.AddPhysicsResource(body.record.topology_asset_key);
  }
  for (const auto& record : joints_) {
    references.AddPhysicsResource(record.constraint_asset_key);
  }
  for (const auto& vehicle : vehicles_) {
    references.AddPhysicsResource(vehicle.record.constraint_asset_key);
  }
  return std::move(references).Build();
}

} // namespace oxygen::cooker::testing
