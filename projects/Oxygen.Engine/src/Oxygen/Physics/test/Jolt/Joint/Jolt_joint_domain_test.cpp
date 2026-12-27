//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>

#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/Joint/JointDesc.h>
#include <Oxygen/Physics/System/IPhysicsSystem.h>
#include <Oxygen/Physics/World/WorldDesc.h>
#include <Oxygen/Physics/test/Jolt/Jolt_test_fixture.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::physics::test::jolt {
namespace {

  class JoltJointDomainTest : public JoltTestFixture {
  protected:
    auto RequireBackend() -> void
    {
      AssertBackendAvailabilityContract();
      if (!HasBackend()) {
        GTEST_SKIP() << "No physics backend available.";
      }
    }
  };

  auto CreateDynamicBody(system::IPhysicsSystem& system, const WorldId world_id)
    -> BodyId
  {
    body::BodyDesc desc {};
    desc.type = body::BodyType::kDynamic;
    const auto body_result = system.Bodies().CreateBody(world_id, desc);
    EXPECT_TRUE(body_result.has_value());
    return body_result.has_value() ? body_result.value() : kInvalidBodyId;
  }

} // namespace

NOLINT_TEST_F(JoltJointDomainTest, EveryJointTypeSupportsCreateEnableDestroy)
{
  RequireBackend();

  auto& system = System();
  auto& worlds = system.Worlds();
  auto& joints = system.Joints();
  const auto world_result = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_TRUE(world_result.has_value());
  const auto world_id = world_result.value();

  const auto body_a = CreateDynamicBody(system, world_id);
  const auto body_b = CreateDynamicBody(system, world_id);
  ASSERT_NE(body_a, kInvalidBodyId);
  ASSERT_NE(body_b, kInvalidBodyId);

  constexpr std::array joint_types {
    joint::JointType::kFixed,
    joint::JointType::kDistance,
    joint::JointType::kHinge,
    joint::JointType::kSlider,
    joint::JointType::kSpherical,
  };

  for (const auto type : joint_types) {
    joint::JointDesc desc {};
    desc.type = type;
    desc.body_a = body_a;
    desc.body_b = body_b;
    desc.anchor_a = Vec3 { 0.0F, 0.0F, 0.0F };
    desc.anchor_b = Vec3 { 0.0F, 0.0F, 0.0F };

    const auto create_joint = joints.CreateJoint(world_id, desc);
    ASSERT_TRUE(create_joint.has_value()) << to_string(type);
    const auto joint_id = create_joint.value();
    ASSERT_NE(joint_id, kInvalidJointId);
    EXPECT_TRUE(joints.SetJointEnabled(world_id, joint_id, false).has_value());
    EXPECT_TRUE(joints.SetJointEnabled(world_id, joint_id, true).has_value());
    EXPECT_TRUE(joints.DestroyJoint(world_id, joint_id).has_value());
  }

  EXPECT_TRUE(system.Bodies().DestroyBody(world_id, body_b).has_value());
  EXPECT_TRUE(system.Bodies().DestroyBody(world_id, body_a).has_value());
  EXPECT_TRUE(worlds.DestroyWorld(world_id).has_value());
}

//! A joint goes with either of its bodies, and its handle is harmless then.
NOLINT_TEST_F(JoltJointDomainTest, JointGoesWithEitherOfItsBodies)
{
  RequireBackend();

  auto& system = System();
  auto& worlds = system.Worlds();
  auto& joints = system.Joints();
  const auto world_result = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_TRUE(world_result.has_value());
  const auto world_id = world_result.value();
  const auto crate = CreateDynamicBody(system, world_id);
  const auto join = [&](const BodyId a, const BodyId b) -> JointId {
    return joints
      .CreateJoint(world_id,
        joint::JointDesc {
          .type = joint::JointType::kFixed,
          .body_a = a,
          .body_b = b,
        })
      .value_or(kInvalidJointId);
  };

  const auto hook = CreateDynamicBody(system, world_id);
  const auto chain = CreateDynamicBody(system, world_id);
  const auto stays = join(crate, chain);
  const auto goes_with_first = join(hook, crate);
  const auto goes_with_second = join(crate, hook);
  ASSERT_NE(stays, kInvalidJointId);
  ASSERT_NE(goes_with_first, kInvalidJointId);
  ASSERT_NE(goes_with_second, kInvalidJointId);

  ASSERT_TRUE(system.Bodies().DestroyBody(world_id, hook).has_value());
  EXPECT_FALSE(
    joints.SetJointEnabled(world_id, goes_with_first, false).has_value());
  EXPECT_FALSE(joints.DestroyJoint(world_id, goes_with_first).has_value());
  EXPECT_FALSE(joints.DestroyJoint(world_id, goes_with_second).has_value());
  EXPECT_TRUE(joints.SetJointEnabled(world_id, stays, false).has_value());
  EXPECT_TRUE(joints.DestroyJoint(world_id, stays).has_value());

  constexpr auto kStep = 1.0F / 60.0F;
  EXPECT_TRUE(worlds.Step(world_id, kStep, 1, kStep).has_value());
  EXPECT_TRUE(worlds.DestroyWorld(world_id).has_value());
}

} // namespace oxygen::physics::test::jolt
