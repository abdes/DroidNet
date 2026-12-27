//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <limits>
#include <vector>

#include <glm/ext/quaternion_geometric.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/PhysicsError.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/Physics/Shape/ShapeDesc.h>
#include <Oxygen/Physics/SimulationRange.h>
#include <Oxygen/Physics/System/IWorldApi.h>
#include <Oxygen/Physics/World/WorldDesc.h>
#include <Oxygen/Physics/test/Jolt/Jolt_test_fixture.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::physics::test::jolt {
namespace {

  class JoltBodyDomainTest : public JoltTestFixture {
  protected:
    auto RequireBackend() -> void
    {
      AssertBackendAvailabilityContract();
      if (!HasBackend()) {
        GTEST_SKIP() << "No physics backend available.";
      }
    }
  };

} // namespace

NOLINT_TEST_F(JoltBodyDomainTest, InitialPoseRoundTrip)
{
  RequireBackend();

  auto& worlds = System().Worlds();
  auto& bodies = System().Bodies();
  const auto world_result = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_TRUE(world_result.has_value());
  const auto world_id = world_result.value();

  body::BodyDesc desc {};
  desc.type = body::BodyType::kDynamic;
  desc.initial_position = Vec3 { 1.5F, 2.5F, -3.5F };
  desc.initial_rotation = Quat { 1.0F, 0.0F, 0.0F, 0.0F };
  const auto body_result = bodies.CreateBody(world_id, desc);
  ASSERT_TRUE(body_result.has_value());
  const auto body_id = body_result.value();

  const auto position = bodies.GetBodyPosition(world_id, body_id);
  const auto rotation = bodies.GetBodyRotation(world_id, body_id);
  ASSERT_TRUE(position.has_value());
  ASSERT_TRUE(rotation.has_value());
  EXPECT_FLOAT_EQ(position.value().x, desc.initial_position.x);
  EXPECT_FLOAT_EQ(position.value().y, desc.initial_position.y);
  EXPECT_FLOAT_EQ(position.value().z, desc.initial_position.z);
  EXPECT_FLOAT_EQ(rotation.value().w, desc.initial_rotation.w);
  EXPECT_FLOAT_EQ(rotation.value().x, desc.initial_rotation.x);
  EXPECT_FLOAT_EQ(rotation.value().y, desc.initial_rotation.y);
  EXPECT_FLOAT_EQ(rotation.value().z, desc.initial_rotation.z);

  EXPECT_TRUE(bodies.DestroyBody(world_id, body_id).has_value());
  EXPECT_TRUE(worlds.DestroyWorld(world_id).has_value());
}

NOLINT_TEST_F(JoltBodyDomainTest, SetPoseAndVelocityRoundTrip)
{
  RequireBackend();

  auto& worlds = System().Worlds();
  auto& bodies = System().Bodies();
  const auto world_result = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_TRUE(world_result.has_value());
  const auto world_id = world_result.value();
  body::BodyDesc desc {};
  desc.type = body::BodyType::kDynamic;
  const auto body_result = bodies.CreateBody(world_id, desc);
  ASSERT_TRUE(body_result.has_value());
  const auto body_id = body_result.value();

  ASSERT_TRUE(bodies
      .SetBodyPose(world_id, body_id, Vec3 { 5.0F, 6.0F, 7.0F },
        Quat { 1.0F, 0.0F, 0.0F, 0.0F })
      .has_value());
  const auto position = bodies.GetBodyPosition(world_id, body_id);
  ASSERT_TRUE(position.has_value());
  EXPECT_FLOAT_EQ(position.value().x, 5.0F);
  EXPECT_FLOAT_EQ(position.value().y, 6.0F);
  EXPECT_FLOAT_EQ(position.value().z, 7.0F);

  ASSERT_TRUE(
    bodies.SetLinearVelocity(world_id, body_id, Vec3 { 0.5F, 1.5F, 2.5F })
      .has_value());
  const auto linear_velocity = bodies.GetLinearVelocity(world_id, body_id);
  ASSERT_TRUE(linear_velocity.has_value());
  EXPECT_FLOAT_EQ(linear_velocity.value().x, 0.5F);
  EXPECT_FLOAT_EQ(linear_velocity.value().y, 1.5F);
  EXPECT_FLOAT_EQ(linear_velocity.value().z, 2.5F);

  ASSERT_TRUE(
    bodies.SetAngularVelocity(world_id, body_id, Vec3 { 3.0F, 4.0F, 5.0F })
      .has_value());
  const auto angular_velocity = bodies.GetAngularVelocity(world_id, body_id);
  ASSERT_TRUE(angular_velocity.has_value());
  EXPECT_FLOAT_EQ(angular_velocity.value().x, 3.0F);
  EXPECT_FLOAT_EQ(angular_velocity.value().y, 4.0F);
  EXPECT_FLOAT_EQ(angular_velocity.value().z, 5.0F);

  EXPECT_TRUE(bodies.DestroyBody(world_id, body_id).has_value());
  EXPECT_TRUE(worlds.DestroyWorld(world_id).has_value());
}

NOLINT_TEST_F(JoltBodyDomainTest, KinematicMoveReachesTargetAfterStep)
{
  RequireBackend();

  auto& worlds = System().Worlds();
  auto& bodies = System().Bodies();
  const auto world_result = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_TRUE(world_result.has_value());
  const auto world_id = world_result.value();

  body::BodyDesc desc {};
  desc.type = body::BodyType::kKinematic;
  const auto body_result = bodies.CreateBody(world_id, desc);
  ASSERT_TRUE(body_result.has_value());
  const auto body_id = body_result.value();

  ASSERT_TRUE(bodies
      .MoveKinematic(world_id, body_id, Vec3 { 2.0F, 3.0F, 4.0F },
        Quat { 1.0F, 0.0F, 0.0F, 0.0F }, 1.0F / 60.0F)
      .has_value());
  ASSERT_TRUE(worlds.Step(world_id, 1.0F / 60.0F, 1, 1.0F / 60.0F).has_value());

  const auto position = bodies.GetBodyPosition(world_id, body_id);
  ASSERT_TRUE(position.has_value());
  EXPECT_NEAR(position.value().x, 2.0F, 0.05F);
  EXPECT_NEAR(position.value().y, 3.0F, 0.05F);
  EXPECT_NEAR(position.value().z, 4.0F, 0.05F);

  EXPECT_TRUE(bodies.DestroyBody(world_id, body_id).has_value());
  EXPECT_TRUE(worlds.DestroyWorld(world_id).has_value());
}

NOLINT_TEST_F(JoltBodyDomainTest, BulkPoseAndKinematicMoveRoundTrip)
{
  RequireBackend();

  auto& worlds = System().Worlds();
  auto& bodies = System().Bodies();
  const auto world_result = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_TRUE(world_result.has_value());
  const auto world_id = world_result.value();

  body::BodyDesc dynamic_desc {};
  dynamic_desc.type = body::BodyType::kDynamic;
  dynamic_desc.initial_position = Vec3 { 1.0F, 2.0F, 3.0F };
  const auto dynamic_result = bodies.CreateBody(world_id, dynamic_desc);
  ASSERT_TRUE(dynamic_result.has_value());
  const auto dynamic_body = dynamic_result.value();

  body::BodyDesc kinematic_desc {};
  kinematic_desc.type = body::BodyType::kKinematic;
  const auto kinematic_result = bodies.CreateBody(world_id, kinematic_desc);
  ASSERT_TRUE(kinematic_result.has_value());
  const auto kinematic_body = kinematic_result.value();

  std::vector<BodyId> body_ids { dynamic_body, kinematic_body };
  std::vector<Vec3> positions(body_ids.size(), Vec3 { 0.0F });
  std::vector<Quat> rotations(body_ids.size(), Quat { 1.0F, 0.0F, 0.0F, 0.0F });
  const auto bulk_get
    = bodies.GetBodyPoses(world_id, body_ids, positions, rotations);
  ASSERT_TRUE(bulk_get.has_value());
  EXPECT_EQ(bulk_get.value(), body_ids.size());
  EXPECT_FLOAT_EQ(positions[0].x, 1.0F);
  EXPECT_FLOAT_EQ(positions[0].y, 2.0F);
  EXPECT_FLOAT_EQ(positions[0].z, 3.0F);

  std::vector<BodyId> kinematic_ids { kinematic_body };
  std::vector<Vec3> target_positions { Vec3 { 3.0F, 4.0F, 5.0F } };
  std::vector<Quat> target_rotations {
    Quat { 1.0F, 0.0F, 0.0F, 0.0F },
  };
  const auto bulk_move = bodies.MoveKinematicBatch(
    world_id, kinematic_ids, target_positions, target_rotations, 1.0F / 60.0F);
  ASSERT_TRUE(bulk_move.has_value());
  EXPECT_EQ(bulk_move.value(), kinematic_ids.size());

  ASSERT_TRUE(worlds.Step(world_id, 1.0F / 60.0F, 1, 1.0F / 60.0F).has_value());
  const auto kinematic_position
    = bodies.GetBodyPosition(world_id, kinematic_body);
  ASSERT_TRUE(kinematic_position.has_value());
  EXPECT_NEAR(kinematic_position.value().x, 3.0F, 0.05F);
  EXPECT_NEAR(kinematic_position.value().y, 4.0F, 0.05F);
  EXPECT_NEAR(kinematic_position.value().z, 5.0F, 0.05F);

  EXPECT_TRUE(bodies.DestroyBody(world_id, dynamic_body).has_value());
  EXPECT_TRUE(bodies.DestroyBody(world_id, kinematic_body).has_value());
  EXPECT_TRUE(worlds.DestroyWorld(world_id).has_value());
}

NOLINT_TEST_F(JoltBodyDomainTest, DeferredStructuralFlushAppliesQueuedRebuilds)
{
  RequireBackend();

  auto& worlds = System().Worlds();
  auto& bodies = System().Bodies();
  auto& shapes = System().Shapes();
  const auto world_result = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_TRUE(world_result.has_value());
  const auto world_id = world_result.value();

  const auto body_result = bodies.CreateBody(world_id, body::BodyDesc {});
  ASSERT_TRUE(body_result.has_value());
  const auto body_id = body_result.value();
  const auto shape_result = shapes.CreateShape(shape::ShapeDesc {});
  ASSERT_TRUE(shape_result.has_value());
  const auto shape_id = shape_result.value();

  const auto add_result = bodies.AddBodyShape(world_id, body_id, shape_id,
    Vec3 { 0.0F, 0.0F, 0.0F }, Quat { 1.0F, 0.0F, 0.0F, 0.0F });
  ASSERT_TRUE(add_result.has_value());

  const auto flush_add = bodies.FlushStructuralChanges(world_id);
  ASSERT_TRUE(flush_add.has_value());
  EXPECT_GE(flush_add.value(), 1U);

  EXPECT_TRUE(
    bodies.RemoveBodyShape(world_id, body_id, add_result.value()).has_value());
  const auto flush_remove = bodies.FlushStructuralChanges(world_id);
  ASSERT_TRUE(flush_remove.has_value());
  EXPECT_GE(flush_remove.value(), 1U);

  EXPECT_TRUE(shapes.DestroyShape(shape_id).has_value());
  EXPECT_TRUE(bodies.DestroyBody(world_id, body_id).has_value());
  EXPECT_TRUE(worlds.DestroyWorld(world_id).has_value());
}

//! A crate rests on a lift. When the lift is teleported away, the crate has
//! nothing to lie on, and falls.
NOLINT_TEST_F(JoltBodyDomainTest, TeleportWakesWhatLayOnTheBody)
{
  RequireBackend();

  constexpr auto kStep = 1.0F / 60.0F;
  constexpr auto kElsewhere = Vec3 { 50.0F, 0.0F, 0.0F };
  auto& worlds = System().Worlds();
  auto& bodies = System().Bodies();
  const auto world_result = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_TRUE(world_result.has_value());
  const auto world_id = world_result.value();
  const auto step = [&](const int steps) -> void {
    for (int i = 0; i < steps; ++i) {
      ASSERT_TRUE(worlds.Step(world_id, kStep, 1, kStep).has_value());
    }
  };
  const auto add = [&](const body::BodyType type, const float z) -> BodyId {
    auto desc = body::BodyDesc {};
    desc.type = type;
    desc.shape = BoxShape { .extents = Vec3 { 0.5F, 0.5F, 0.5F } };
    desc.initial_position = Vec3 { 0.0F, 0.0F, z };
    const auto body = bodies.CreateBody(world_id, desc);
    EXPECT_TRUE(body.has_value());
    return body.value_or(kInvalidBodyId);
  };
  const auto lift = add(body::BodyType::kKinematic, 0.0F);
  const auto crate = add(body::BodyType::kDynamic, 1.0F);
  step(180);
  auto awake = std::vector<system::ActiveBodyTransform>(4U);
  ASSERT_EQ(worlds.GetActiveBodyTransforms(world_id, awake).value_or(9U), 0U);

  ASSERT_TRUE(
    bodies.SetLinearVelocity(world_id, lift, Vec3 { 0.0F, 3.0F, 0.0F })
      .has_value());
  ASSERT_TRUE(bodies
      .TeleportBody(world_id, lift, kElsewhere, Quat { 1.0F, 0.0F, 0.0F, 0.0F })
      .has_value());
  step(30);

  const auto lift_position = bodies.GetBodyPosition(world_id, lift);
  const auto crate_position = bodies.GetBodyPosition(world_id, crate);
  ASSERT_TRUE(lift_position.has_value());
  ASSERT_TRUE(crate_position.has_value());
  EXPECT_EQ(lift_position.value(), kElsewhere);
  EXPECT_LT(crate_position.value().z, 0.5F);
  EXPECT_FALSE(bodies
      .TeleportBody(
        world_id, kInvalidBodyId, kElsewhere, Quat { 1.0F, 0.0F, 0.0F, 0.0F })
      .has_value());
  EXPECT_TRUE(worlds.DestroyWorld(world_id).has_value());
}

//! What the simulation cannot compute with is refused, and the body goes on as
//! if nobody had asked. The largest numbers that it takes do no harm.
NOLINT_TEST_F(JoltBodyDomainTest, NumbersThatMakeNoSenseAreRefused)
{
  RequireBackend();

  constexpr auto kStep = 1.0F / 60.0F;
  constexpr auto kNaN = std::numeric_limits<float>::quiet_NaN();
  constexpr auto kInfinity = std::numeric_limits<float>::infinity();
  auto& worlds = System().Worlds();
  auto& bodies = System().Bodies();
  const auto world_result = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_TRUE(world_result.has_value());
  const auto world_id = world_result.value();

  const auto is_refused = [&](const auto& change) -> bool {
    auto desc = body::BodyDesc {};
    desc.type = body::BodyType::kDynamic;
    change(desc);
    const auto result = bodies.CreateBody(world_id, desc);
    return result.has_error()
      && result.error() == PhysicsError::kInvalidArgument;
  };
  EXPECT_TRUE(is_refused([](auto& desc) -> void { desc.mass_kg = -5.0F; }));
  EXPECT_TRUE(is_refused([&](auto& desc) -> void { desc.mass_kg = kNaN; }));
  EXPECT_TRUE(is_refused([](auto& desc) -> void { desc.friction = -1.0F; }));
  EXPECT_TRUE(
    is_refused([&](auto& desc) -> void { desc.gravity_factor = kInfinity; }));
  EXPECT_TRUE(is_refused([&](auto& desc) -> void {
    desc.shape = BoxShape { .extents = { 1.0F, kNaN, 1.0F } };
  }));
  EXPECT_TRUE(is_refused([&](auto& desc) -> void {
    desc.shape = SphereShape { .radius = kInfinity };
  }));
  EXPECT_TRUE(is_refused([](auto& desc) -> void {
    desc.shape = BoxShape { .extents = { 1.0F, 1.0e30F, 1.0F } };
  }));
  EXPECT_TRUE(is_refused(
    [](auto& desc) -> void { desc.shape_local_scale = Vec3 { 1.0e30F }; }));

  // Small, so that a push has a large effect.
  auto small = body::BodyDesc {};
  small.type = body::BodyType::kDynamic;
  small.shape = SphereShape { .radius = 0.001F };
  const auto body_result = bodies.CreateBody(world_id, small);
  ASSERT_TRUE(body_result.has_value());
  const auto body_id = body_result.value();
  const auto is_somewhere = [&]() -> bool {
    const auto position = bodies.GetBodyPosition(world_id, body_id);
    const auto rotation = bodies.GetBodyRotation(world_id, body_id);
    return position.has_value() && IsInSimulationRange(position.value())
      && rotation.has_value() && std::isfinite(glm::length(rotation.value()));
  };

  const auto push = [&](const Vec3& value) -> int {
    return static_cast<int>(
             bodies.SetLinearVelocity(world_id, body_id, value).has_value())
      + static_cast<int>(
        bodies.SetAngularVelocity(world_id, body_id, value).has_value())
      + static_cast<int>(bodies.AddForce(world_id, body_id, value).has_value())
      + static_cast<int>(
        bodies.AddImpulse(world_id, body_id, value).has_value())
      + static_cast<int>(
        bodies.AddTorque(world_id, body_id, value).has_value());
  };
  for (const auto value : { kNaN, kInfinity, 1.0e38F }) {
    EXPECT_EQ(push({ 0.0F, value, 0.0F }), 0) << value;
    ASSERT_TRUE(worlds.Step(world_id, kStep, 1, kStep).has_value());
    EXPECT_TRUE(is_somewhere()) << value;
  }
  EXPECT_EQ(push(Vec3 { kLargestAxisValue }), 5);
  for (auto i = 0; i < 3; ++i) {
    ASSERT_TRUE(worlds.Step(world_id, kStep, 1, kStep).has_value());
    EXPECT_TRUE(is_somewhere());
  }
  EXPECT_TRUE(worlds.DestroyWorld(world_id).has_value());
}

} // namespace oxygen::physics::test::jolt
