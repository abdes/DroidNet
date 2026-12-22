//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/PhysicsSceneEncoder.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
namespace physics = oxygen::data::pak::physics;
using data::EncodePhysicsScene;
using data::PhysicsSceneAsset;
using data::PhysicsSceneContent;
using oxygen::cooker::testing::SidecarRefusal;
using physics::VehicleWheelSide;

constexpr auto kNodeCount = uint32_t { 10U };

auto Key(const char* path) -> data::AssetKey
{
  return data::AssetKey::FromVirtualPath(path);
}

//! The content of a sidecar without bindings, of a scene of ten nodes.
auto NoBindings() -> PhysicsSceneContent
{
  return {
    .name = "Physics",
    .target_scene_key = Key("/Game/Main.oscene"),
    .target_node_count = kNodeCount,
    .target_node_layout_hash = { 0x5AU },
    .backend = physics::PhysicsBackend::kJolt,
  };
}

//! The sidecar the product reads from `bytes`.
auto Read(const std::vector<std::byte>& bytes) -> PhysicsSceneAsset
{
  return { Key("/Game/Main.opscene"), bytes };
}

//! A wheel's place on its vehicle.
struct WheelRole final {
  uint32_t node = 0U;
  uint16_t axle = 0U;
  VehicleWheelSide side = VehicleWheelSide::kLeft;
};

auto Wheel(const WheelRole& role) -> physics::VehicleWheelBindingRecord
{
  auto wheel = physics::VehicleWheelBindingRecord {};
  wheel.wheel_node_index = role.node;
  wheel.axle_index = role.axle;
  wheel.side = role.side;
  return wheel;
}

NOLINT_TEST(PhysicsSceneEncoderTest, SidecarWithoutBindingsReadsBack)
{
  const auto bytes = EncodePhysicsScene(NoBindings());

  EXPECT_EQ(SidecarRefusal(bytes), std::nullopt);
  const auto sidecar = Read(bytes);
  EXPECT_EQ(sidecar.GetAssetName(), "Physics");
  EXPECT_EQ(sidecar.GetTargetSceneKey(), Key("/Game/Main.oscene"));
  EXPECT_EQ(sidecar.GetTargetNodeCount(), kNodeCount);
  EXPECT_EQ(sidecar.GetTargetSceneLayoutHash().front(), 0x5AU);
  EXPECT_EQ(sidecar.GetBackend(), physics::PhysicsBackend::kJolt);
}

//! Bindings listed in any order are written in the order the reader requires:
//! by node, and joints by both of theirs.
NOLINT_TEST(PhysicsSceneEncoderTest, BindingsAreWrittenInNodeOrder)
{
  auto content = NoBindings();
  content.rigid_bodies.resize(2U);
  content.rigid_bodies.front().node_index = 7U;
  content.rigid_bodies.back().node_index = 2U;
  content.aggregates.resize(2U);
  content.aggregates.front().node_index = 5U;
  content.aggregates.back().node_index = 1U;
  content.joints.resize(3U);
  content.joints.at(0).node_index_a = 4U;
  content.joints.at(0).node_index_b = 1U;
  content.joints.at(1).node_index_a = 3U;
  content.joints.at(1).node_index_b = 9U;
  content.joints.at(2).node_index_a = 3U;
  content.joints.at(2).node_index_b = 8U;

  const auto bytes = EncodePhysicsScene(content);

  EXPECT_EQ(SidecarRefusal(bytes), std::nullopt);
  const auto sidecar = Read(bytes);
  const auto bodies = sidecar.GetBindings<physics::RigidBodyBindingRecord>();
  ASSERT_EQ(bodies.size(), 2U);
  EXPECT_EQ(bodies.front().node_index, 2U);
  EXPECT_EQ(bodies.back().node_index, 7U);
  const auto aggregates
    = sidecar.GetBindings<physics::AggregateBindingRecord>();
  ASSERT_EQ(aggregates.size(), 2U);
  EXPECT_EQ(aggregates.front().node_index, 1U);
  const auto joints = sidecar.GetBindings<physics::JointBindingRecord>();
  ASSERT_EQ(joints.size(), 3U);
  EXPECT_EQ(joints.front().node_index_b, 8U);
  EXPECT_EQ(joints.back().node_index_a, 4U);
}

//! Each vehicle's wheels are its slice of one table, by axle, then side, and
//! name their vehicle.
NOLINT_TEST(PhysicsSceneEncoderTest, VehiclesSliceTheWheelTable)
{
  auto content = NoBindings();
  content.vehicles.resize(2U);
  content.vehicles.front().record.node_index = 6U;
  content.vehicles.front().wheels = {
    Wheel({ .node = 7U, .axle = 1U }),
    Wheel({ .node = 8U, .side = VehicleWheelSide::kRight }),
    Wheel({ .node = 9U }),
  };
  content.vehicles.back().record.node_index = 0U;
  content.vehicles.back().wheels = { Wheel({ .node = 1U }) };

  const auto bytes = EncodePhysicsScene(content);

  EXPECT_EQ(SidecarRefusal(bytes), std::nullopt);
  const auto sidecar = Read(bytes);
  const auto* const second
    = sidecar.FindBinding<physics::VehicleBindingRecord>(6U);
  ASSERT_THAT(second, ::testing::NotNull());
  EXPECT_EQ(second->wheel_slice_offset, 1U);
  EXPECT_EQ(second->wheel_slice_count, 3U);
  auto wheel_nodes = std::vector<uint32_t> {};
  auto vehicle_nodes = std::vector<uint32_t> {};
  for (const auto& wheel :
    sidecar.GetBindings<physics::VehicleWheelBindingRecord>()) {
    wheel_nodes.push_back(wheel.wheel_node_index);
    vehicle_nodes.push_back(wheel.vehicle_node_index);
  }
  EXPECT_THAT(wheel_nodes, ::testing::ElementsAre(1U, 9U, 8U, 7U));
  EXPECT_THAT(vehicle_nodes, ::testing::ElementsAre(0U, 6U, 6U, 6U));
}

//! A soft body's vertex lists follow its record, and stay with it when the
//! bodies are put in node order.
NOLINT_TEST(PhysicsSceneEncoderTest, SoftBodiesKeepTheirVertexLists)
{
  auto content = NoBindings();
  content.soft_bodies.resize(3U);
  content.soft_bodies.at(0).record.node_index = 4U;
  content.soft_bodies.at(0).vertices
    = { .pinned = { 1U, 2U }, .kinematic = { 3U } };
  content.soft_bodies.at(1).record.node_index = 3U;
  content.soft_bodies.at(2).record.node_index = 2U;
  content.soft_bodies.at(2).vertices = { .pinned = {}, .kinematic = { 5U } };

  const auto bytes = EncodePhysicsScene(content);

  EXPECT_EQ(SidecarRefusal(bytes), std::nullopt);
  const auto sidecar = Read(bytes);
  ASSERT_EQ(sidecar.GetBindings<physics::SoftBodyBindingRecord>().size(), 3U);
  EXPECT_TRUE(sidecar.GetSoftBodyVertices(0U).pinned.empty());
  EXPECT_THAT(
    sidecar.GetSoftBodyVertices(0U).kinematic, ::testing::ElementsAre(5U));
  EXPECT_TRUE(sidecar.GetSoftBodyVertices(1U).kinematic.empty());
  EXPECT_THAT(
    sidecar.GetSoftBodyVertices(2U).pinned, ::testing::ElementsAre(1U, 2U));
  EXPECT_THAT(
    sidecar.GetSoftBodyVertices(2U).kinematic, ::testing::ElementsAre(3U));
}

} // namespace
