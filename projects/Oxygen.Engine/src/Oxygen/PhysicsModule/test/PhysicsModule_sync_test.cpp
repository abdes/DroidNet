//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "PhysicsModule_test_fixture.h"
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Physics/Aggregate/AggregateAuthority.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Character/CharacterController.h>
#include <Oxygen/Physics/Events/PhysicsEvents.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/SoftBody/SoftBodyDesc.h>
#include <Oxygen/Physics/System/IWorldApi.h>
#include <Oxygen/Physics/Vehicle/VehicleDesc.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/PhysicsModule/ScenePhysics.h>
#include <Oxygen/Scene/test/SceneTest.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::physics::test {
namespace {

  auto ExpectVec3Eq(const Vec3& actual, const Vec3& expected) -> void
  {
    EXPECT_FLOAT_EQ(actual.x, expected.x);
    EXPECT_FLOAT_EQ(actual.y, expected.y);
    EXPECT_FLOAT_EQ(actual.z, expected.z);
  }

  auto ExpectVec3Near(
    const Vec3& actual, const Vec3& expected, const float eps = 1.0e-4F) -> void
  {
    EXPECT_NEAR(actual.x, expected.x, eps);
    EXPECT_NEAR(actual.y, expected.y, eps);
    EXPECT_NEAR(actual.z, expected.z, eps);
  }

} // namespace

NOLINT_TEST_F(PhysicsModuleSyncTest, FixedSimulationStepsWorldOnce)
{
  RunPhysicsStep();
  EXPECT_EQ(FakeState().step_count, 1U);
  EXPECT_GT(FakeState().last_step_dt, 0.0F);
  EXPECT_GT(FakeState().last_step_fixed_dt, 0.0F);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, VehicleStructuralChangesAreMadeBeforeAStep)
{
  EXPECT_EQ(FakeState().vehicle_flush_structural_calls, 0U);
  RunPhysicsStep();
  EXPECT_EQ(FakeState().vehicle_flush_structural_calls, 1U);
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, SoftBodyStructuralChangesAreMadeBeforeAStep)
{
  EXPECT_EQ(FakeState().soft_body_flush_structural_calls, 0U);
  RunPhysicsStep();
  EXPECT_EQ(FakeState().soft_body_flush_structural_calls, 1U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, StructuralChangesAreMadeBeforeEachStep)
{
  EXPECT_EQ(FakeState().flush_structural_calls, 0U);
  EXPECT_EQ(FakeState().aggregate_flush_structural_calls, 0U);
  EXPECT_EQ(FakeState().articulation_flush_structural_calls, 0U);
  RunPhysicsStep();
  EXPECT_EQ(FakeState().flush_structural_calls, 1U);
  EXPECT_EQ(FakeState().aggregate_flush_structural_calls, 1U);
  EXPECT_EQ(FakeState().articulation_flush_structural_calls, 1U);
  RunPhysicsStep();
  EXPECT_EQ(FakeState().flush_structural_calls, 2U);
  EXPECT_EQ(FakeState().aggregate_flush_structural_calls, 2U);
  EXPECT_EQ(FakeState().articulation_flush_structural_calls, 2U);
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, AttachRigidBodySucceedsForObservedSceneNode)
{
  auto node = scene_->CreateNode("observed");
  ASSERT_TRUE(node.IsValid());

  RunFrameStart();
  scene_->Update();

  body::BodySettings desc {};
  desc.type = body::BodyType::kDynamic;
  const auto body = ScenePhysics::AttachRigidBody(
    observer_ptr<PhysicsModule> { module_.get() }, node, desc);
  ASSERT_HAS_VALUE(body);
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, AttachCharacterSucceedsForObservedSceneNode)
{
  auto node = scene_->CreateNode("observed-character");
  ASSERT_TRUE(node.IsValid());

  RunFrameStart();
  scene_->Update();

  const auto character = ScenePhysics::AttachCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node,
    character::CharacterSettings {});
  ASSERT_HAS_VALUE(character);
  EXPECT_NE(*character, kInvalidCharacterId);
  EXPECT_EQ(FakeState().character_create_calls, 1U);
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, CharacterAttachmentDoesNotUseTransformPushPath)
{
  auto node = scene_->CreateNode("character-authority");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  const auto character = ScenePhysics::AttachCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node,
    character::CharacterSettings {});
  ASSERT_HAS_VALUE(character);

  RunPhysicsStep();

  EXPECT_EQ(FakeState().character_move_calls, 0U);
  EXPECT_EQ(FakeState().move_kinematic_calls, 0U);
}

#ifdef NDEBUG
NOLINT_TEST_F(
  PhysicsModuleSyncTest, CharacterNodeTransformWriteIsIgnoredInRelease)
{
  auto node = scene_->CreateNode("character-authority-release");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  const auto character = ScenePhysics::AttachCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node,
    character::CharacterSettings {});
  ASSERT_HAS_VALUE(character);

  ASSERT_TRUE(node.GetTransform().SetLocalPosition({ 9.0F, 8.0F, 7.0F }));
  scene_->Update();
  scene_->SyncObservers();
  RunPhysicsStep();

  EXPECT_EQ(FakeState().character_move_calls, 0U);
  EXPECT_EQ(FakeState().move_kinematic_calls, 0U);
  const auto stats = module_->GetSyncDiagnostics();
  EXPECT_EQ(stats.kinematic_push_attempts, 0U);
}
#endif

#ifndef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, CharacterNodeTransformWrite_Death)
{
  auto node = scene_->CreateNode("character-authority-death");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  const auto character = ScenePhysics::AttachCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node,
    character::CharacterSettings {});
  ASSERT_HAS_VALUE(character);

  ASSERT_TRUE(node.GetTransform().SetLocalPosition({ 9.0F, 8.0F, 7.0F }));
  scene_->Update();
  NOLINT_EXPECT_DEATH((void)scene_->SyncObservers(), ".*");
}

NOLINT_TEST_F(PhysicsModuleSyncTest, CharacterNodeTransformWriteAfterMove_Death)
{
  auto node = scene_->CreateNode("character-authority-post-move-death");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      node, character::CharacterSettings {}));
  const auto character = ScenePhysics::GetCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node.GetHandle());
  ASSERT_HAS_VALUE(character);

  ASSERT_HAS_VALUE(ScenePhysics::MoveCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, *character,
    character::CharacterMoveInput {
      .desired_velocity = Vec3 { 1.0F, 0.0F, 0.0F },
    },
    1.0F));
  scene_->Update();
  scene_->SyncObservers();
  RunPhysicsStep();

  ASSERT_TRUE(node.GetTransform().SetLocalPosition({ 9.0F, 8.0F, 7.0F }));
  scene_->Update();
  NOLINT_EXPECT_DEATH((void)scene_->SyncObservers(), ".*");
}
#endif

NOLINT_TEST_F(PhysicsModuleSyncTest, GetCharacterReturnsHandleForAttachedNode)
{
  auto node = scene_->CreateNode("character-get");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  const auto attached = ScenePhysics::AttachCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node,
    character::CharacterSettings {});
  ASSERT_HAS_VALUE(attached);

  const auto queried = ScenePhysics::GetCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node.GetHandle());
  ASSERT_HAS_VALUE(queried);
  EXPECT_EQ(*queried, *attached);

  const auto move = ScenePhysics::MoveCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, *queried,
    character::CharacterMoveInput {
      .desired_velocity = Vec3 { 1.0F, 2.0F, 3.0F },
    },
    1.0F / 60.0F);
  ASSERT_HAS_VALUE(move);
  EXPECT_EQ(FakeState().character_move_calls, 1U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, CharacterMoveUpdatesRootNodeTransform)
{
  auto node = scene_->CreateNode("character-root-pose");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      node, character::CharacterSettings {}));
  const auto character = ScenePhysics::GetCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node.GetHandle());
  ASSERT_HAS_VALUE(character);

  const auto move = ScenePhysics::MoveCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, *character,
    character::CharacterMoveInput {
      .desired_velocity = Vec3 { 2.0F, 0.0F, -1.0F },
    },
    2.0F);
  ASSERT_HAS_VALUE(move);

  const auto local = node.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  ExpectVec3Eq(*local, Vec3 { 4.0F, 0.0F, -2.0F });
}

NOLINT_TEST_F(PhysicsModuleSyncTest, CharacterMoveWithParentUsesWorldToLocal)
{
  auto parent = scene_->CreateNode("character-parent");
  ASSERT_TRUE(parent.IsValid());
  ASSERT_TRUE(parent.GetTransform().SetLocalPosition({ 10.0F, 0.0F, 0.0F }));
  auto child_opt = scene_->CreateChildNode(parent, "character-child");
  ASSERT_HAS_VALUE(child_opt);
  auto child = *child_opt;
  ASSERT_TRUE(child.IsValid());
  scene_->Update();
  RunFrameStart();

  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      child, character::CharacterSettings {}));
  const auto character = ScenePhysics::GetCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, child.GetHandle());
  ASSERT_HAS_VALUE(character);

  const auto move = ScenePhysics::MoveCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, *character,
    character::CharacterMoveInput {
      .desired_velocity = Vec3 { 6.0F, 0.0F, 0.0F },
    },
    1.0F);
  ASSERT_HAS_VALUE(move);

  const auto local = child.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  ExpectVec3Eq(*local, Vec3 { 6.0F, 0.0F, 0.0F });
}

NOLINT_TEST_F(PhysicsModuleSyncTest, CharacterMoveWithDirtyParentUsesLocalChain)
{
  auto parent = scene_->CreateNode("character-dirty-parent");
  ASSERT_TRUE(parent.IsValid());
  ASSERT_TRUE(parent.GetTransform().SetLocalPosition({ 2.0F, 0.0F, 0.0F }));
  auto child_opt = scene_->CreateChildNode(parent, "character-dirty-child");
  ASSERT_HAS_VALUE(child_opt);
  auto child = *child_opt;
  ASSERT_TRUE(child.IsValid());
  scene_->Update();
  RunFrameStart();

  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      child, character::CharacterSettings {}));
  const auto character = ScenePhysics::GetCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, child.GetHandle());
  ASSERT_HAS_VALUE(character);

  ASSERT_TRUE(parent.GetTransform().SetLocalPosition({ 5.0F, 0.0F, 0.0F }));

  const auto move = ScenePhysics::MoveCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, *character,
    character::CharacterMoveInput {
      .desired_velocity = Vec3 { 4.0F, 0.0F, 0.0F },
    },
    1.0F);
  ASSERT_HAS_VALUE(move);

  const auto local = child.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  ExpectVec3Eq(*local, Vec3 { 1.0F, 0.0F, 0.0F });
}

NOLINT_TEST_F(PhysicsModuleSyncTest, CharacterMoveThenSyncObserversIsStable)
{
  auto node = scene_->CreateNode("character-sync-observers");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      node, character::CharacterSettings {}));
  const auto character = ScenePhysics::GetCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node.GetHandle());
  ASSERT_HAS_VALUE(character);

  ASSERT_HAS_VALUE(ScenePhysics::MoveCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, *character,
    character::CharacterMoveInput {
      .desired_velocity = Vec3 { 1.0F, 0.0F, 0.0F },
    },
    1.0F));
  scene_->Update();
  scene_->SyncObservers();
  RunPhysicsStep();

  EXPECT_EQ(FakeState().character_move_calls, 1U);
  EXPECT_EQ(FakeState().move_kinematic_calls, 0U);
}

#ifdef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachRigidBodyFailsWhenCharacterExists)
{
  auto node = scene_->CreateNode("authority-conflict");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      node, character::CharacterSettings {}));

  body::BodySettings body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  EXPECT_FALSE(ScenePhysics::AttachRigidBody(
    observer_ptr<PhysicsModule> { module_.get() }, node, body_desc)
      .has_value());
}
#endif

#ifndef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachRigidBodyWhenCharacterExists_Death)
{
  auto node = scene_->CreateNode("authority-conflict-death");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      node, character::CharacterSettings {}));

  body::BodySettings body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  NOLINT_EXPECT_DEATH(
    (void)ScenePhysics::AttachRigidBody(
      observer_ptr<PhysicsModule> { module_.get() }, node, body_desc),
    ".*");
}
#endif

#ifdef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachCharacterFailsWhenRigidBodyExists)
{
  auto node = scene_->CreateNode("authority-conflict-reverse");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  body::BodySettings body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  ASSERT_HAS_VALUE(ScenePhysics::AttachRigidBody(
    observer_ptr<PhysicsModule> { module_.get() }, node, body_desc));

  EXPECT_FALSE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      node, character::CharacterSettings {})
      .has_value());
}
#endif

#ifndef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachCharacterWhenRigidBodyExists_Death)
{
  auto node = scene_->CreateNode("authority-conflict-reverse-death");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  body::BodySettings body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  ASSERT_HAS_VALUE(ScenePhysics::AttachRigidBody(
    observer_ptr<PhysicsModule> { module_.get() }, node, body_desc));

  NOLINT_EXPECT_DEATH((void)ScenePhysics::AttachCharacter(
                        observer_ptr<PhysicsModule> { module_.get() }, node,
                        character::CharacterSettings {}),
    ".*");
}
#endif

#ifdef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachRigidBodyFailsWhenAggregateExists)
{
  auto node = scene_->CreateNode("aggregate-conflict-body");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  auto& aggregates = module_->Aggregates();
  const auto aggregate = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(aggregate);
  module_->RegisterNodeAggregateMapping(node.GetHandle(), aggregate.value(),
    aggregate::AggregateAuthority::kSimulation);

  body::BodySettings body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  EXPECT_FALSE(ScenePhysics::AttachRigidBody(
    observer_ptr<PhysicsModule> { module_.get() }, node, body_desc)
      .has_value());
}
#endif

#ifndef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachRigidBodyWhenAggregateExists_Death)
{
  auto node = scene_->CreateNode("aggregate-conflict-body-death");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  auto& aggregates = module_->Aggregates();
  const auto aggregate = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(aggregate);
  module_->RegisterNodeAggregateMapping(node.GetHandle(), aggregate.value(),
    aggregate::AggregateAuthority::kSimulation);

  body::BodySettings body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  NOLINT_EXPECT_DEATH(
    (void)ScenePhysics::AttachRigidBody(
      observer_ptr<PhysicsModule> { module_.get() }, node, body_desc),
    ".*");
}
#endif

#ifdef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachCharacterFailsWhenAggregateExists)
{
  auto node = scene_->CreateNode("aggregate-conflict-character");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  auto& aggregates = module_->Aggregates();
  const auto aggregate = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(aggregate);
  module_->RegisterNodeAggregateMapping(node.GetHandle(), aggregate.value(),
    aggregate::AggregateAuthority::kSimulation);

  EXPECT_FALSE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      node, character::CharacterSettings {})
      .has_value());
}
#endif

#ifndef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachCharacterWhenAggregateExists_Death)
{
  auto node = scene_->CreateNode("aggregate-conflict-character-death");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  auto& aggregates = module_->Aggregates();
  const auto aggregate = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(aggregate);
  module_->RegisterNodeAggregateMapping(node.GetHandle(), aggregate.value(),
    aggregate::AggregateAuthority::kSimulation);

  NOLINT_EXPECT_DEATH((void)ScenePhysics::AttachCharacter(
                        observer_ptr<PhysicsModule> { module_.get() }, node,
                        character::CharacterSettings {}),
    ".*");
}
#endif

// In release builds, contract violations return nullopt.
#ifdef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachRigidBodyFailsForUnobservedSceneNode)
{
  auto observed_node = scene_->CreateNode("observed");
  ASSERT_TRUE(observed_node.IsValid());

  RunFrameStart();
  scene_->Update();

  auto other_scene = std::make_shared<scene::Scene>("OtherScene");
  auto other_node = other_scene->CreateNode("other");
  ASSERT_TRUE(other_node.IsValid());
  other_scene->Update();

  body::BodySettings desc {};
  desc.type = body::BodyType::kDynamic;
  const auto body = ScenePhysics::AttachRigidBody(
    observer_ptr<PhysicsModule> { module_.get() }, other_node, desc);
  EXPECT_FALSE(body.has_value());
}
#endif

// In assertions-enabled builds, the same contract violation is fatal.
#ifndef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, AttachRigidBodyUnobservedSceneNode_Death)
{
  auto observed_node = scene_->CreateNode("observed");
  ASSERT_TRUE(observed_node.IsValid());

  RunFrameStart();
  scene_->Update();

  auto other_scene = std::make_shared<scene::Scene>("OtherSceneDeath");
  auto other_node = other_scene->CreateNode("other");
  ASSERT_TRUE(other_node.IsValid());
  other_scene->Update();

  body::BodySettings desc {};
  desc.type = body::BodyType::kDynamic;

  NOLINT_EXPECT_DEATH(
    (void)ScenePhysics::AttachRigidBody(
      observer_ptr<PhysicsModule> { module_.get() }, other_node, desc),
    ".*");
}
#endif

#ifdef NDEBUG
NOLINT_TEST_F(
  PhysicsModuleSyncTest, RegisterAggregateMappingIgnoresUnobservedSceneNode)
{
  RunFrameStart();
  scene_->Update();

  auto other_scene = std::make_shared<scene::Scene>("OtherSceneAggregate");
  auto other_node = other_scene->CreateNode("other-aggregate");
  ASSERT_TRUE(other_node.IsValid());
  other_scene->Update();

  auto& aggregates = module_->Aggregates();
  const auto aggregate = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(aggregate);

  module_->RegisterNodeAggregateMapping(other_node.GetHandle(),
    aggregate.value(), aggregate::AggregateAuthority::kSimulation);
  EXPECT_FALSE(module_->HasAggregateForNode(other_node.GetHandle()));
}
#endif

#ifndef NDEBUG
NOLINT_TEST_F(
  PhysicsModuleSyncTest, RegisterAggregateMappingUnobservedSceneNode_Death)
{
  RunFrameStart();
  scene_->Update();

  auto other_scene = std::make_shared<scene::Scene>("OtherSceneAggregateDeath");
  auto other_node = other_scene->CreateNode("other-aggregate");
  ASSERT_TRUE(other_node.IsValid());
  other_scene->Update();

  auto& aggregates = module_->Aggregates();
  const auto aggregate = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(aggregate);

  NOLINT_EXPECT_DEATH(
    module_->RegisterNodeAggregateMapping(other_node.GetHandle(),
      aggregate.value(), aggregate::AggregateAuthority::kSimulation),
    ".*");
}
#endif

NOLINT_TEST_F(PhysicsModuleSyncTest, StepTakesThePlaceOfAKinematicBody)
{
  auto node = scene_->CreateNode("kinematic");
  ASSERT_TRUE(node.IsValid());
  const auto body = AttachBody(node, body::BodyType::kKinematic);
  ASSERT_HAS_VALUE(body);

  RunFrameStart();

  ASSERT_TRUE(node.GetTransform().SetLocalPosition({ 7.0F, 2.0F, -3.0F }));
  scene_->Update();
  scene_->SyncObservers();

  RunPhysicsStep();

  EXPECT_EQ(FakeState().move_kinematic_calls, 1U);
  EXPECT_EQ(FakeState().last_moved_body, *body);
  ExpectVec3Eq(FakeState().last_moved_position, Vec3(7.0F, 2.0F, -3.0F));
  const auto stats = module_->GetSyncDiagnostics();
  EXPECT_EQ(stats.kinematic_push_success, 1U);
  EXPECT_EQ(stats.kinematic_push_skipped_non_kinematic, 0U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, StepTakesThePlacesOfSeveralKinematicBodies)
{
  auto node_a = scene_->CreateNode("kinematic-a");
  auto node_b = scene_->CreateNode("kinematic-b");
  ASSERT_TRUE(node_a.IsValid());
  ASSERT_TRUE(node_b.IsValid());
  const auto body_a = AttachBody(node_a, body::BodyType::kKinematic);
  const auto body_b = AttachBody(node_b, body::BodyType::kKinematic);
  ASSERT_HAS_VALUE(body_a);
  ASSERT_HAS_VALUE(body_b);

  ASSERT_TRUE(node_a.GetTransform().SetLocalPosition({ 1.0F, 2.0F, 3.0F }));
  ASSERT_TRUE(node_b.GetTransform().SetLocalPosition({ 4.0F, 5.0F, 6.0F }));
  scene_->Update();
  scene_->SyncObservers();

  RunPhysicsStep();

  EXPECT_EQ(FakeState().move_kinematic_calls, 2U);
  const auto stats = module_->GetSyncDiagnostics();
  EXPECT_EQ(stats.kinematic_push_attempts, 2U);
  EXPECT_EQ(stats.kinematic_push_success, 2U);
  EXPECT_EQ(stats.kinematic_push_skipped_non_kinematic, 0U);
}

//! What a script writes in one frame counts from the first step after it. A
//! place that waits is not lost in a frame without a step, and is given once.
NOLINT_TEST_F(PhysicsModuleSyncTest, PlaceWaitsForTheNextStepAndIsTakenOnce)
{
  auto lift = scene_->CreateNode("lift");
  ASSERT_HAS_VALUE(AttachBody(lift, body::BodyType::kKinematic));

  // Frame N: game code runs after the steps, and then the scene reports it.
  RunFrameStart();
  RunPhysicsStep();
  ASSERT_TRUE(lift.GetTransform().SetLocalPosition({ 0.0F, 0.0F, 3.0F }));
  scene_->SyncObservers();
  EXPECT_EQ(FakeState().move_kinematic_calls, 0U);

  // Frame N + 1 has no step, frame N + 2 has two.
  RunFrameStart();
  RunFrameStart();
  SetStepsOfFrame(2U);
  RunPhysicsStep();
  EXPECT_EQ(FakeState().move_kinematic_calls, 1U);
  ExpectVec3Eq(FakeState().last_moved_position, Vec3(0.0F, 0.0F, 3.0F));
  RunPhysicsStep();
  EXPECT_EQ(FakeState().move_kinematic_calls, 1U);
}

//! A body that has arrived is told once to stay, and then left alone.
NOLINT_TEST_F(PhysicsModuleSyncTest, KinematicBodyIsStoppedOnceAfterItArrived)
{
  auto lift = scene_->CreateNode("lift");
  ASSERT_HAS_VALUE(AttachBody(lift, body::BodyType::kKinematic));
  RunFrameStart();
  ASSERT_TRUE(lift.GetTransform().SetLocalPosition({ 0.0F, 0.0F, 3.0F }));
  scene_->SyncObservers();

  RunFrameStart();
  RunPhysicsStep();
  EXPECT_EQ(FakeState().move_kinematic_calls, 1U);

  for (auto frame = 0; frame < 3; ++frame) {
    RunFrameStart();
    RunPhysicsStep();
    EXPECT_EQ(FakeState().move_kinematic_calls, 2U);
  }
  ExpectVec3Eq(FakeState().last_moved_position, Vec3(0.0F, 0.0F, 3.0F));
}

//! A body that the game moves goes along when its node gets another parent.
NOLINT_TEST_F(PhysicsModuleSyncTest, KinematicBodyFollowsItsNewParent)
{
  auto crane = scene_->CreateNode("crane");
  auto hook = scene_->CreateNode("hook");
  ASSERT_TRUE(crane.GetTransform().SetLocalPosition({ 5.0F, 0.0F, 0.0F }));
  ASSERT_HAS_VALUE(AttachBody(hook, body::BodyType::kKinematic));
  scene_->SyncObservers();
  RunPhysicsStep();
  const auto moves = FakeState().move_kinematic_calls;

  ASSERT_TRUE(scene_->ReparentNode(hook, crane, false));
  scene_->SyncObservers();
  RunPhysicsStep();

  EXPECT_EQ(FakeState().move_kinematic_calls, moves + 1U);
  ExpectVec3Eq(FakeState().last_moved_position, Vec3(5.0F, 0.0F, 0.0F));
}

//! What was written before a teleport does not count any more, and what is
//! written after it takes no way, also when the scene reports it later.
NOLINT_TEST_F(PhysicsModuleSyncTest, TeleportedBodyIsPutAtItsNode)
{
  constexpr auto kUpright = Quat { 1.0F, 0.0F, 0.0F, 0.0F };
  auto lift = scene_->CreateNode("lift");
  const auto body = AttachBody(lift, body::BodyType::kKinematic);
  ASSERT_HAS_VALUE(body);
  RunFrameStart();

  ASSERT_TRUE(lift.GetTransform().SetLocalPosition({ 0.0F, 0.0F, 1.0F }));
  scene_->SyncObservers();
  ASSERT_TRUE(lift.GetTransform().Teleport({ 0.0F, 0.0F, 5.0F }, kUpright));
  scene_->SyncObservers();
  ASSERT_TRUE(lift.GetTransform().SetLocalPosition({ 0.0F, 0.0F, 6.0F }));
  scene_->SyncObservers();
  RunPhysicsStep();

  EXPECT_EQ(FakeState().teleport_calls, 1U);
  EXPECT_EQ(FakeState().move_kinematic_calls, 0U);
  ExpectVec3Eq(FakeState().bodies.at(*body).position, Vec3(0.0F, 0.0F, 6.0F));

  RunPhysicsStep();
  EXPECT_EQ(FakeState().teleport_calls, 1U);
  EXPECT_EQ(FakeState().move_kinematic_calls, 0U);
}

//! Nobody has written the node of a character when it gets another parent, so
//! this is no violation of its contract.
NOLINT_TEST_F(PhysicsModuleSyncTest, CharacterMayGetAnotherParent)
{
  auto boat = scene_->CreateNode("boat");
  auto guard = scene_->CreateNode("guard");
  RunFrameStart();
  scene_->Update();
  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      guard, character::CharacterSettings {}));

  ASSERT_TRUE(scene_->ReparentNode(guard, boat, true));
  scene_->Update();
  scene_->SyncObservers();
  RunPhysicsStep();

  EXPECT_EQ(FakeState().move_kinematic_calls, 0U);
}

//! A static body goes where its node is, and takes no way there. It is not
//! touched when it is there already.
NOLINT_TEST_F(PhysicsModuleSyncTest, StaticBodyIsPutAtItsNode)
{
  auto wall = scene_->CreateNode("wall");
  const auto body = AttachBody(wall, body::BodyType::kStatic);
  ASSERT_HAS_VALUE(body);

  ASSERT_TRUE(wall.GetTransform().SetLocalPosition({ 2.0F, 4.0F, 6.0F }));
  scene_->SyncObservers();
  RunPhysicsStep();
  EXPECT_EQ(FakeState().teleport_calls, 1U);
  EXPECT_EQ(FakeState().move_kinematic_calls, 0U);
  ExpectVec3Eq(FakeState().bodies.at(*body).position, Vec3(2.0F, 4.0F, 6.0F));

  ASSERT_TRUE(wall.GetTransform().SetLocalScale({ 2.0F, 2.0F, 2.0F }));
  scene_->SyncObservers();
  RunPhysicsStep();
  EXPECT_EQ(FakeState().teleport_calls, 1U);
}

//! A lift has a railing and a door, on a frame without a body. Nobody has
//! written their places, and they go up with it.
NOLINT_TEST_F(PhysicsModuleSyncTest, BodiesBelowAMovedNodeGoAlong)
{
  auto lift = scene_->CreateNode("lift");
  auto lift_frame
    = scene::testing::Present(scene_->CreateChildNode(lift, "frame"));
  auto railing
    = scene::testing::Present(scene_->CreateChildNode(lift_frame, "railing"));
  auto door
    = scene::testing::Present(scene_->CreateChildNode(lift_frame, "door"));
  ASSERT_TRUE(railing.GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F }));
  const auto body_of_railing = AttachBody(railing, body::BodyType::kStatic);
  const auto body_of_door = AttachBody(door, body::BodyType::kKinematic);
  ASSERT_HAS_VALUE(body_of_railing);
  ASSERT_HAS_VALUE(body_of_door);

  ASSERT_TRUE(lift.GetTransform().SetLocalPosition({ 0.0F, 0.0F, 3.0F }));
  scene_->SyncObservers();
  RunPhysicsStep();

  ExpectVec3Eq(
    FakeState().bodies.at(*body_of_railing).position, Vec3(1.0F, 0.0F, 3.0F));
  EXPECT_EQ(FakeState().last_moved_body, *body_of_door);
  ExpectVec3Eq(FakeState().last_moved_position, Vec3(0.0F, 0.0F, 3.0F));
}

//! A crate sleeps on a ship. When the ship is moved, the crate stays where it
//! is in the world, and its node says so.
NOLINT_TEST_F(
  PhysicsModuleSyncTest, SleepingCrateKeepsItsPlaceWhenItsParentMoves)
{
  auto ship = scene_->CreateNode("ship");
  auto crate = scene::testing::Present(scene_->CreateChildNode(ship, "crate"));
  ASSERT_TRUE(crate.GetTransform().SetLocalPosition({ 1.0F, 2.0F, 3.0F }));
  const auto body = AttachBody(crate, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body);

  ASSERT_TRUE(ship.GetTransform().SetLocalPosition({ 10.0F, 0.0F, 0.0F }));
  scene_->SyncObservers();
  RunPhysicsStep();
  scene_->Update();

  ExpectVec3Eq(FakeState().bodies.at(*body).position, Vec3(1.0F, 2.0F, 3.0F));
  EXPECT_EQ(
    crate.GetTransform().GetWorldPosition(), (Vec3 { 1.0F, 2.0F, 3.0F }));
}

//! A sensor hangs below a crate that the simulation has moved.
NOLINT_TEST_F(PhysicsModuleSyncTest, BodyBelowASimulatedOneGoesAlong)
{
  auto crate = scene_->CreateNode("crate");
  auto sensor
    = scene::testing::Present(scene_->CreateChildNode(crate, "sensor"));
  const auto body = AttachBody(crate, body::BodyType::kDynamic);
  const auto body_of_sensor = AttachBody(sensor, body::BodyType::kKinematic);
  ASSERT_HAS_VALUE(body);
  ASSERT_HAS_VALUE(body_of_sensor);

  constexpr auto kPlace = Vec3 { 0.0F, 0.0F, 5.0F };
  FakeState().active_transforms = { { .body_id = *body, .position = kPlace } };
  RunPhysicsStep();
  RunPhysicsStep();

  EXPECT_EQ(FakeState().last_moved_body, *body_of_sensor);
  ExpectVec3Eq(FakeState().last_moved_position, kPlace);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, SceneMutationPullsDynamicBodiesToRootLocal)
{
  auto node = scene_->CreateNode("dynamic-root");
  ASSERT_TRUE(node.IsValid());
  const auto body = AttachBody(node, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body);

  RunFrameStart();

  FakeState().active_transforms = {
    system::ActiveBodyTransform {
      .body_id = *body,
      .position = Vec3 { 11.0F, -2.0F, 5.0F },
      .rotation = Quat { 1.0F, 0.0F, 0.0F, 0.0F },
    },
  };

  RunPhysicsStep();

  const auto local_position = node.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local_position);
  ExpectVec3Eq(*local_position, Vec3(11.0F, -2.0F, 5.0F));
  const auto stats = module_->GetSyncDiagnostics();
  EXPECT_EQ(stats.scene_pull_success, 1U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest,
  SceneMutationPullsDynamicBodiesUsingParentLocalConversion)
{
  auto parent = scene_->CreateNode("parent");
  ASSERT_TRUE(parent.IsValid());
  ASSERT_TRUE(parent.GetTransform().SetLocalPosition({ 10.0F, 0.0F, 0.0F }));

  auto child_opt = scene_->CreateChildNode(parent, "child");
  ASSERT_HAS_VALUE(child_opt);
  auto child = *child_opt;
  ASSERT_TRUE(child.IsValid());

  scene_->Update();

  const auto body = AttachBody(child, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body);

  RunFrameStart();

  FakeState().active_transforms = {
    system::ActiveBodyTransform {
      .body_id = *body,
      .position = Vec3 { 13.0F, 1.0F, 0.0F },
      .rotation = Quat { 1.0F, 0.0F, 0.0F, 0.0F },
    },
  };

  RunPhysicsStep();

  const auto child_local = child.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(child_local);
  ExpectVec3Eq(*child_local, Vec3(3.0F, 1.0F, 0.0F));
}

NOLINT_TEST_F(PhysicsModuleSyncTest, SceneSwitchDestroysPreviousSceneBodies)
{
  auto scene_a = scene_;
  auto node_a = scene_a->CreateNode("scene-a-node");
  ASSERT_TRUE(node_a.IsValid());
  ASSERT_HAS_VALUE(AttachBody(node_a, body::BodyType::kDynamic));
  EXPECT_EQ(FakeState().bodies.size(), 1U);

  auto scene_b = std::make_shared<scene::Scene>("SceneB");
  auto node_b = scene_b->CreateNode("scene-b-node");
  ASSERT_TRUE(node_b.IsValid());
  SetActiveScene(scene_b);
  RunFrameStart();
  EXPECT_EQ(FakeState().bodies.size(), 0U);

  ASSERT_HAS_VALUE(AttachBody(node_b, body::BodyType::kKinematic));
  EXPECT_EQ(FakeState().bodies.size(), 1U);

  SetActiveScene(scene_a);
  RunFrameStart();
  EXPECT_EQ(FakeState().bodies.size(), 0U);
  ASSERT_HAS_VALUE(AttachBody(node_a, body::BodyType::kDynamic));
  EXPECT_EQ(FakeState().bodies.size(), 1U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, SceneSwitchDestroysPreviousSceneCharacters)
{
  auto scene_a = scene_;
  auto node_a = scene_a->CreateNode("scene-a-character");
  ASSERT_TRUE(node_a.IsValid());
  RunFrameStart();
  scene_a->Update();
  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      node_a, character::CharacterSettings {}));
  EXPECT_EQ(FakeState().characters.size(), 1U);

  auto scene_b = std::make_shared<scene::Scene>("SceneBCharacter");
  auto node_b = scene_b->CreateNode("scene-b-character");
  ASSERT_TRUE(node_b.IsValid());
  SetActiveScene(scene_b);
  RunFrameStart();
  EXPECT_EQ(FakeState().characters.size(), 0U);

  scene_b->Update();
  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      node_b, character::CharacterSettings {}));
  EXPECT_EQ(FakeState().characters.size(), 1U);

  SetActiveScene(scene_a);
  RunFrameStart();
  EXPECT_EQ(FakeState().characters.size(), 0U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, RegisterAggregateMappingRoundTrip)
{
  auto node = scene_->CreateNode("aggregate-node");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  auto& aggregates = module_->Aggregates();
  const auto created_aggregate
    = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(created_aggregate);
  const auto aggregate_id = created_aggregate.value();

  module_->RegisterNodeAggregateMapping(
    node.GetHandle(), aggregate_id, aggregate::AggregateAuthority::kCommand);

  EXPECT_TRUE(module_->HasAggregateForNode(node.GetHandle()));
  EXPECT_EQ(module_->GetAggregateIdForNode(node.GetHandle()), aggregate_id);
  const auto mapped_node = module_->GetNodeForAggregateId(aggregate_id);
  ASSERT_HAS_VALUE(mapped_node);
  EXPECT_EQ(mapped_node.value(), node.GetHandle());
  const auto authority
    = module_->GetAggregateAuthorityForAggregateId(aggregate_id);
  ASSERT_HAS_VALUE(authority);
  EXPECT_EQ(authority.value(), aggregate::AggregateAuthority::kCommand);
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, ArticulationBaselineMappingUsesSimulationAuthority)
{
  auto node = scene_->CreateNode("articulation-node");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  auto& aggregates = module_->Aggregates();
  const auto created_aggregate
    = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(created_aggregate);
  const auto articulation_id = created_aggregate.value();

  module_->RegisterNodeAggregateMapping(node.GetHandle(), articulation_id,
    aggregate::AggregateAuthority::kSimulation);

  const auto authority
    = module_->GetAggregateAuthorityForAggregateId(articulation_id);
  ASSERT_HAS_VALUE(authority);
  EXPECT_EQ(authority.value(), aggregate::AggregateAuthority::kSimulation);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, VehicleBaselineMappingUsesCommandAuthority)
{
  auto node = scene_->CreateNode("vehicle-node");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  body::BodyDesc body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  const auto chassis
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  const auto wheel_left
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  const auto wheel_right
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  ASSERT_HAS_VALUE(chassis);
  ASSERT_HAS_VALUE(wheel_left);
  ASSERT_HAS_VALUE(wheel_right);

  auto& vehicles = fake_physics_->Vehicles();
  const std::array<vehicle::VehicleWheelDesc, 2> wheel_descs {
    vehicle::VehicleWheelDesc {
      .body_id = wheel_left.value(),
      .axle_index = 0U,
      .side = vehicle::VehicleWheelSide::kLeft,
    },
    vehicle::VehicleWheelDesc {
      .body_id = wheel_right.value(),
      .axle_index = 0U,
      .side = vehicle::VehicleWheelSide::kRight,
    },
  };
  const std::array<uint8_t, 1> vehicle_blob { 0x1U };
  const auto created_vehicle = vehicles.CreateVehicle(module_->GetWorldId(),
    vehicle::VehicleDesc {
      .chassis_body_id = chassis.value(),
      .wheels = wheel_descs,
      .constraint_settings_blob = vehicle_blob,
    });
  ASSERT_HAS_VALUE(created_vehicle);

  module_->RegisterNodeAggregateMapping(node.GetHandle(),
    created_vehicle.value(), aggregate::AggregateAuthority::kCommand);

  EXPECT_TRUE(module_->HasAggregateForNode(node.GetHandle()));
  EXPECT_EQ(
    module_->GetAggregateIdForNode(node.GetHandle()), created_vehicle.value());
  const auto mapped_node
    = module_->GetNodeForAggregateId(created_vehicle.value());
  ASSERT_HAS_VALUE(mapped_node);
  EXPECT_EQ(mapped_node.value(), node.GetHandle());

  const auto authority
    = module_->GetAggregateAuthorityForAggregateId(created_vehicle.value());
  ASSERT_HAS_VALUE(authority);
  EXPECT_EQ(authority.value(), aggregate::AggregateAuthority::kCommand);
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, SoftBodyBaselineMappingUsesSimulationAuthority)
{
  auto node = scene_->CreateNode("soft-body-node");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  auto& soft_bodies = fake_physics_->SoftBodies();
  const std::array<uint8_t, 1> soft_body_blob { 0x1U };
  const auto created_soft_body
    = soft_bodies.CreateSoftBody(module_->GetWorldId(),
      softbody::SoftBodyDesc {
        .settings_blob = soft_body_blob,
      });
  ASSERT_HAS_VALUE(created_soft_body);

  module_->RegisterNodeAggregateMapping(node.GetHandle(),
    created_soft_body.value(), aggregate::AggregateAuthority::kSimulation);

  EXPECT_TRUE(module_->HasAggregateForNode(node.GetHandle()));
  EXPECT_EQ(module_->GetAggregateIdForNode(node.GetHandle()),
    created_soft_body.value());
  const auto mapped_node
    = module_->GetNodeForAggregateId(created_soft_body.value());
  ASSERT_HAS_VALUE(mapped_node);
  EXPECT_EQ(mapped_node.value(), node.GetHandle());

  const auto authority
    = module_->GetAggregateAuthorityForAggregateId(created_soft_body.value());
  ASSERT_HAS_VALUE(authority);
  EXPECT_EQ(authority.value(), aggregate::AggregateAuthority::kSimulation);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, VehicleControlInputUpdatesBackendState)
{
  auto node = scene_->CreateNode("vehicle-control-node");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  body::BodyDesc body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  const auto chassis
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  const auto wheel_left
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  const auto wheel_right
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  ASSERT_HAS_VALUE(chassis);
  ASSERT_HAS_VALUE(wheel_left);
  ASSERT_HAS_VALUE(wheel_right);

  auto& vehicles = fake_physics_->Vehicles();
  const std::array<vehicle::VehicleWheelDesc, 2> wheel_descs {
    vehicle::VehicleWheelDesc {
      .body_id = wheel_left.value(),
      .axle_index = 0U,
      .side = vehicle::VehicleWheelSide::kLeft,
    },
    vehicle::VehicleWheelDesc {
      .body_id = wheel_right.value(),
      .axle_index = 0U,
      .side = vehicle::VehicleWheelSide::kRight,
    },
  };
  const std::array<uint8_t, 1> vehicle_blob { 0x1U };
  const auto created_vehicle = vehicles.CreateVehicle(module_->GetWorldId(),
    vehicle::VehicleDesc {
      .chassis_body_id = chassis.value(),
      .wheels = wheel_descs,
      .constraint_settings_blob = vehicle_blob,
    });
  ASSERT_HAS_VALUE(created_vehicle);
  const auto vehicle_id = created_vehicle.value();
  module_->RegisterNodeAggregateMapping(
    node.GetHandle(), vehicle_id, aggregate::AggregateAuthority::kCommand);

  EXPECT_EQ(FakeState().vehicle_set_control_calls, 0U);
  const auto input = vehicle::VehicleControlInput {
    .forward = 0.75F,
    .brake = 0.0F,
    .steering = -0.15F,
    .hand_brake = 0.0F,
  };
  EXPECT_TRUE(module_->Vehicles()
      .SetControlInput(module_->GetWorldId(), vehicle_id, input)
      .has_value());
  EXPECT_EQ(FakeState().vehicle_set_control_calls, 1U);

  const auto it = FakeState().vehicles.find(vehicle_id);
  ASSERT_NE(it, FakeState().vehicles.end());
  EXPECT_FLOAT_EQ(it->second.control_input.forward, input.forward);
  EXPECT_FLOAT_EQ(it->second.control_input.brake, input.brake);
  EXPECT_FLOAT_EQ(it->second.control_input.steering, input.steering);
  EXPECT_FLOAT_EQ(it->second.control_input.hand_brake, input.hand_brake);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, DestroyNodeDestroysTrackedAggregate)
{
  auto node = scene_->CreateNode("aggregate-destroy-node");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  auto& aggregates = module_->Aggregates();
  const auto created_aggregate
    = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(created_aggregate);
  module_->RegisterNodeAggregateMapping(node.GetHandle(),
    created_aggregate.value(), aggregate::AggregateAuthority::kSimulation);
  ASSERT_TRUE(module_->HasAggregateForNode(node.GetHandle()));
  ASSERT_EQ(FakeState().aggregates.size(), 1U);

  ASSERT_TRUE(scene_->DestroyNode(node));
  scene_->SyncObservers();

  EXPECT_FALSE(module_->HasAggregateForNode(node.GetHandle()));
  EXPECT_EQ(FakeState().aggregate_destroy_calls, 1U);
  EXPECT_TRUE(FakeState().aggregates.empty());
}

NOLINT_TEST_F(PhysicsModuleSyncTest, DestroyNodeDestroysTrackedVehicleAggregate)
{
  auto node = scene_->CreateNode("vehicle-destroy-node");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  body::BodyDesc body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  const auto chassis
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  const auto wheel_left
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  const auto wheel_right
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  ASSERT_HAS_VALUE(chassis);
  ASSERT_HAS_VALUE(wheel_left);
  ASSERT_HAS_VALUE(wheel_right);

  auto& vehicles = fake_physics_->Vehicles();
  const std::array<vehicle::VehicleWheelDesc, 2> wheel_descs {
    vehicle::VehicleWheelDesc {
      .body_id = wheel_left.value(),
      .axle_index = 0U,
      .side = vehicle::VehicleWheelSide::kLeft,
    },
    vehicle::VehicleWheelDesc {
      .body_id = wheel_right.value(),
      .axle_index = 0U,
      .side = vehicle::VehicleWheelSide::kRight,
    },
  };
  const std::array<uint8_t, 1> vehicle_blob { 0x1U };
  const auto created_vehicle = vehicles.CreateVehicle(module_->GetWorldId(),
    vehicle::VehicleDesc {
      .chassis_body_id = chassis.value(),
      .wheels = wheel_descs,
      .constraint_settings_blob = vehicle_blob,
    });
  ASSERT_HAS_VALUE(created_vehicle);
  module_->RegisterNodeAggregateMapping(node.GetHandle(),
    created_vehicle.value(), aggregate::AggregateAuthority::kCommand);

  ASSERT_TRUE(scene_->DestroyNode(node));
  scene_->SyncObservers();

  EXPECT_FALSE(module_->HasAggregateForNode(node.GetHandle()));
  EXPECT_EQ(FakeState().vehicle_destroy_calls, 1U);
  EXPECT_EQ(FakeState().aggregate_destroy_calls, 0U);
  EXPECT_TRUE(FakeState().vehicles.empty());
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, DestroyNodeDestroysTrackedSoftBodyAggregate)
{
  auto node = scene_->CreateNode("soft-body-destroy-node");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();

  auto& soft_bodies = fake_physics_->SoftBodies();
  const std::array<uint8_t, 1> soft_body_blob { 0x1U };
  const auto created_soft_body
    = soft_bodies.CreateSoftBody(module_->GetWorldId(),
      softbody::SoftBodyDesc {
        .settings_blob = soft_body_blob,
      });
  ASSERT_HAS_VALUE(created_soft_body);
  module_->RegisterNodeAggregateMapping(node.GetHandle(),
    created_soft_body.value(), aggregate::AggregateAuthority::kSimulation);

  ASSERT_TRUE(scene_->DestroyNode(node));
  scene_->SyncObservers();

  EXPECT_FALSE(module_->HasAggregateForNode(node.GetHandle()));
  EXPECT_EQ(FakeState().soft_body_destroy_calls, 1U);
  EXPECT_EQ(FakeState().aggregate_destroy_calls, 0U);
  EXPECT_TRUE(FakeState().soft_bodies.empty());
}

NOLINT_TEST_F(PhysicsModuleSyncTest, SceneSwitchDestroysPreviousSceneAggregates)
{
  auto scene_a = scene_;
  auto node_a = scene_a->CreateNode("scene-a-aggregate");
  ASSERT_TRUE(node_a.IsValid());
  RunFrameStart();
  scene_a->Update();

  auto& aggregates = module_->Aggregates();
  const auto aggregate_a = aggregates.CreateAggregate(module_->GetWorldId());
  ASSERT_HAS_VALUE(aggregate_a);
  module_->RegisterNodeAggregateMapping(node_a.GetHandle(), aggregate_a.value(),
    aggregate::AggregateAuthority::kSimulation);
  ASSERT_EQ(FakeState().aggregates.size(), 1U);

  auto scene_b = std::make_shared<scene::Scene>("SceneBAggregate");
  auto node_b = scene_b->CreateNode("scene-b-aggregate");
  ASSERT_TRUE(node_b.IsValid());
  SetActiveScene(scene_b);
  RunFrameStart();

  EXPECT_TRUE(FakeState().aggregates.empty());
  EXPECT_EQ(FakeState().aggregate_destroy_calls, 1U);
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, SceneSwitchDestroysPreviousSceneVehicleAggregates)
{
  auto scene_a = scene_;
  auto node_a = scene_a->CreateNode("scene-a-vehicle");
  ASSERT_TRUE(node_a.IsValid());
  RunFrameStart();
  scene_a->Update();

  body::BodyDesc body_desc {};
  body_desc.type = body::BodyType::kDynamic;
  const auto chassis
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  const auto wheel_left
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  const auto wheel_right
    = fake_physics_->Bodies().CreateBody(module_->GetWorldId(), body_desc);
  ASSERT_HAS_VALUE(chassis);
  ASSERT_HAS_VALUE(wheel_left);
  ASSERT_HAS_VALUE(wheel_right);

  auto& vehicles = fake_physics_->Vehicles();
  const std::array<vehicle::VehicleWheelDesc, 2> wheel_descs {
    vehicle::VehicleWheelDesc {
      .body_id = wheel_left.value(),
      .axle_index = 0U,
      .side = vehicle::VehicleWheelSide::kLeft,
    },
    vehicle::VehicleWheelDesc {
      .body_id = wheel_right.value(),
      .axle_index = 0U,
      .side = vehicle::VehicleWheelSide::kRight,
    },
  };
  const std::array<uint8_t, 1> vehicle_blob { 0x1U };
  const auto vehicle = vehicles.CreateVehicle(module_->GetWorldId(),
    vehicle::VehicleDesc {
      .chassis_body_id = chassis.value(),
      .wheels = wheel_descs,
      .constraint_settings_blob = vehicle_blob,
    });
  ASSERT_HAS_VALUE(vehicle);
  module_->RegisterNodeAggregateMapping(node_a.GetHandle(), vehicle.value(),
    aggregate::AggregateAuthority::kCommand);
  ASSERT_EQ(FakeState().vehicles.size(), 1U);

  auto scene_b = std::make_shared<scene::Scene>("SceneBVehicle");
  auto node_b = scene_b->CreateNode("scene-b-vehicle");
  ASSERT_TRUE(node_b.IsValid());
  SetActiveScene(scene_b);
  RunFrameStart();

  EXPECT_TRUE(FakeState().vehicles.empty());
  EXPECT_EQ(FakeState().vehicle_destroy_calls, 1U);
  EXPECT_EQ(FakeState().aggregate_destroy_calls, 0U);
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, SceneSwitchDestroysPreviousSceneSoftBodyAggregates)
{
  auto scene_a = scene_;
  auto node_a = scene_a->CreateNode("scene-a-soft-body");
  ASSERT_TRUE(node_a.IsValid());
  RunFrameStart();
  scene_a->Update();

  auto& soft_bodies = fake_physics_->SoftBodies();
  const std::array<uint8_t, 1> soft_body_blob { 0x1U };
  const auto soft_body = soft_bodies.CreateSoftBody(module_->GetWorldId(),
    softbody::SoftBodyDesc {
      .settings_blob = soft_body_blob,
    });
  ASSERT_HAS_VALUE(soft_body);
  module_->RegisterNodeAggregateMapping(node_a.GetHandle(), soft_body.value(),
    aggregate::AggregateAuthority::kSimulation);
  ASSERT_EQ(FakeState().soft_bodies.size(), 1U);

  auto scene_b = std::make_shared<scene::Scene>("SceneBSoftBody");
  auto node_b = scene_b->CreateNode("scene-b-soft-body");
  ASSERT_TRUE(node_b.IsValid());
  SetActiveScene(scene_b);
  RunFrameStart();

  EXPECT_TRUE(FakeState().soft_bodies.empty());
  EXPECT_EQ(FakeState().soft_body_destroy_calls, 1U);
  EXPECT_EQ(FakeState().aggregate_destroy_calls, 0U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, DestroyAndReattachSameFrameKeepsStateValid)
{
  auto node = scene_->CreateNode("replace-node");
  ASSERT_TRUE(node.IsValid());
  ASSERT_HAS_VALUE(AttachBody(node, body::BodyType::kDynamic));
  EXPECT_EQ(FakeState().bodies.size(), 1U);

  ASSERT_TRUE(scene_->DestroyNode(node));
  scene_->SyncObservers();
  EXPECT_EQ(FakeState().bodies.size(), 0U);

  auto replacement = scene_->CreateNode("replace-node");
  ASSERT_TRUE(replacement.IsValid());
  ASSERT_HAS_VALUE(AttachBody(replacement, body::BodyType::kDynamic));
  EXPECT_EQ(FakeState().bodies.size(), 1U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, DestroyNodeDestroysTrackedCharacter)
{
  auto node = scene_->CreateNode("character-node");
  ASSERT_TRUE(node.IsValid());
  RunFrameStart();
  scene_->Update();
  const auto character = ScenePhysics::AttachCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, node,
    character::CharacterSettings {});
  ASSERT_HAS_VALUE(character);
  ASSERT_EQ(FakeState().characters.size(), 1U);

  ASSERT_TRUE(scene_->DestroyNode(node));
  scene_->SyncObservers();

  EXPECT_TRUE(FakeState().characters.empty());
  EXPECT_EQ(FakeState().character_destroy_calls, 1U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, BatchAttachDestroyLeavesNoBodies)
{
  std::vector<scene::SceneNode> nodes;
  constexpr size_t kCount = 24;
  nodes.reserve(kCount);
  for (size_t i = 0; i < kCount; ++i) {
    auto node = scene_->CreateNode("batch");
    ASSERT_TRUE(node.IsValid());
    ASSERT_HAS_VALUE(AttachBody(node, body::BodyType::kDynamic));
    nodes.push_back(node);
  }
  EXPECT_EQ(FakeState().bodies.size(), kCount);

  for (auto& node : nodes) {
    ASSERT_TRUE(scene_->DestroyNode(node));
  }
  scene_->SyncObservers();
  EXPECT_EQ(FakeState().bodies.size(), 0U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest,
  DestroyNodeBeforeFirstGameplayBindDoesNotCreateBodyState)
{
  auto node = scene_->CreateNode("ephemeral");
  ASSERT_TRUE(node.IsValid());
  ASSERT_TRUE(scene_->DestroyNode(node));
  scene_->SyncObservers();

  RunPhysicsStep();
  EXPECT_TRUE(FakeState().bodies.empty());
}

NOLINT_TEST_F(PhysicsModuleSyncTest, DynamicConflictSameFrameDynamicWins)
{
  auto node = scene_->CreateNode("dynamic-conflict");
  ASSERT_TRUE(node.IsValid());
  const auto body = AttachBody(node, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body);

  ASSERT_TRUE(node.GetTransform().SetLocalPosition({ 1.0F, 1.0F, 1.0F }));
  scene_->Update();
  scene_->SyncObservers();

  FakeState().active_transforms = {
    system::ActiveBodyTransform {
      .body_id = *body,
      .position = Vec3 { 9.0F, 8.0F, 7.0F },
      .rotation = Quat { 1.0F, 0.0F, 0.0F, 0.0F },
    },
  };

  RunPhysicsStep();

  const auto local = node.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  ExpectVec3Eq(*local, Vec3(9.0F, 8.0F, 7.0F));
}

NOLINT_TEST_F(PhysicsModuleSyncTest, SceneMutationDoesNotPullKinematicBody)
{
  auto node = scene_->CreateNode("kinematic-no-pull");
  ASSERT_TRUE(node.IsValid());
  const auto body = AttachBody(node, body::BodyType::kKinematic);
  ASSERT_HAS_VALUE(body);

  ASSERT_TRUE(node.GetTransform().SetLocalPosition({ 4.0F, 5.0F, 6.0F }));
  scene_->Update();

  FakeState().active_transforms = {
    system::ActiveBodyTransform {
      .body_id = *body,
      .position = Vec3 { 100.0F, 200.0F, 300.0F },
      .rotation = Quat { 1.0F, 0.0F, 0.0F, 0.0F },
    },
  };

  RunPhysicsStep();

  const auto local = node.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  ExpectVec3Eq(*local, Vec3(4.0F, 5.0F, 6.0F));
}

NOLINT_TEST_F(PhysicsModuleSyncTest, SceneMutationDoesNotPullStaticBody)
{
  auto node = scene_->CreateNode("static-no-pull");
  ASSERT_TRUE(node.IsValid());
  const auto body = AttachBody(node, body::BodyType::kStatic);
  ASSERT_HAS_VALUE(body);

  ASSERT_TRUE(node.GetTransform().SetLocalPosition({ 2.0F, 3.0F, 4.0F }));
  scene_->Update();

  FakeState().active_transforms = {
    system::ActiveBodyTransform {
      .body_id = *body,
      .position = Vec3 { -10.0F, -20.0F, -30.0F },
      .rotation = Quat { 1.0F, 0.0F, 0.0F, 0.0F },
    },
  };

  RunPhysicsStep();

  const auto local = node.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  ExpectVec3Eq(*local, Vec3(2.0F, 3.0F, 4.0F));
}

NOLINT_TEST_F(PhysicsModuleSyncTest, ParentScaleZeroComponentDoesNotProduceNaN)
{
  auto parent = scene_->CreateNode("parent-zero-scale");
  ASSERT_TRUE(parent.IsValid());
  ASSERT_TRUE(parent.GetTransform().SetLocalScale({ 0.0F, 2.0F, 2.0F }));

  auto child_opt = scene_->CreateChildNode(parent, "child");
  ASSERT_HAS_VALUE(child_opt);
  auto child = *child_opt;
  ASSERT_TRUE(child.IsValid());
  scene_->Update();

  const auto body = AttachBody(child, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body);

  FakeState().active_transforms = {
    system::ActiveBodyTransform {
      .body_id = *body,
      .position = Vec3 { 10.0F, 5.0F, 2.0F },
      .rotation = Quat { 1.0F, 0.0F, 0.0F, 0.0F },
    },
  };

  RunPhysicsStep();
  const auto local = child.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  EXPECT_TRUE(std::isfinite(local->x));
  EXPECT_TRUE(std::isfinite(local->y));
  EXPECT_TRUE(std::isfinite(local->z));
}

NOLINT_TEST_F(PhysicsModuleSyncTest, ParentRotationConvertsWorldToLocal)
{
  auto parent = scene_->CreateNode("rot-parent");
  ASSERT_TRUE(parent.IsValid());
  const auto rot90z
    = glm::angleAxis(glm::half_pi<float>(), Vec3 { 0.0F, 0.0F, 1.0F });
  ASSERT_TRUE(parent.GetTransform().SetLocalRotation(rot90z));
  auto child_opt = scene_->CreateChildNode(parent, "rot-child");
  ASSERT_HAS_VALUE(child_opt);
  auto child = *child_opt;
  ASSERT_TRUE(child.IsValid());
  scene_->Update();

  const auto body = AttachBody(child, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body);

  FakeState().active_transforms = {
    system::ActiveBodyTransform {
      .body_id = *body,
      .position = Vec3 { 0.0F, 1.0F, 0.0F },
      .rotation = rot90z,
    },
  };

  RunPhysicsStep();
  const auto local = child.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  ExpectVec3Near(*local, Vec3 { 1.0F, 0.0F, 0.0F });
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, DeepHierarchyDynamicPullComputesLocalFromWorld)
{
  auto root = scene_->CreateNode("root");
  ASSERT_TRUE(root.IsValid());
  ASSERT_TRUE(root.GetTransform().SetLocalPosition({ 3.0F, 0.0F, 0.0F }));
  auto p1_opt = scene_->CreateChildNode(root, "p1");
  ASSERT_HAS_VALUE(p1_opt);
  auto p1 = *p1_opt;
  ASSERT_TRUE(p1.IsValid());
  ASSERT_TRUE(p1.GetTransform().SetLocalPosition({ 2.0F, 0.0F, 0.0F }));
  auto p2_opt = scene_->CreateChildNode(p1, "p2");
  ASSERT_HAS_VALUE(p2_opt);
  auto p2 = *p2_opt;
  ASSERT_TRUE(p2.IsValid());
  ASSERT_TRUE(p2.GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F }));
  scene_->Update();

  const auto body = AttachBody(p2, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body);

  FakeState().active_transforms = {
    system::ActiveBodyTransform {
      .body_id = *body,
      .position = Vec3 { 9.0F, 0.0F, 0.0F },
      .rotation = Quat { 1.0F, 0.0F, 0.0F, 0.0F },
    },
  };

  RunPhysicsStep();
  const auto local = p2.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  ExpectVec3Eq(*local, Vec3 { 4.0F, 0.0F, 0.0F });
}

NOLINT_TEST_F(
  PhysicsModuleSyncTest, DynamicPullUsesParentLocalChainWhenParentIsDirty)
{
  auto parent = scene_->CreateNode("dirty-parent");
  ASSERT_TRUE(parent.IsValid());
  auto child_opt = scene_->CreateChildNode(parent, "dirty-child");
  ASSERT_HAS_VALUE(child_opt);
  auto child = *child_opt;
  ASSERT_TRUE(child.IsValid());
  scene_->Update();

  const auto body = AttachBody(child, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body);

  ASSERT_TRUE(parent.GetTransform().SetLocalPosition({ 5.0F, 0.0F, 0.0F }));

  FakeState().active_transforms = {
    system::ActiveBodyTransform {
      .body_id = *body,
      .position = Vec3 { 8.0F, 0.0F, 0.0F },
      .rotation = Quat { 1.0F, 0.0F, 0.0F, 0.0F },
    },
  };

  RunPhysicsStep();
  const auto local = child.GetTransform().GetLocalPosition();
  ASSERT_HAS_VALUE(local);
  ExpectVec3Eq(*local, Vec3 { 3.0F, 0.0F, 0.0F });
}

NOLINT_TEST_F(PhysicsModuleSyncTest, SceneMutationDrainsAndMapsPhysicsEvents)
{
  auto node_a = scene_->CreateNode("event-a");
  auto node_b = scene_->CreateNode("event-b");
  ASSERT_TRUE(node_a.IsValid());
  ASSERT_TRUE(node_b.IsValid());
  const auto body_a = AttachBody(node_a, body::BodyType::kDynamic);
  const auto body_b = AttachBody(node_b, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body_a);
  ASSERT_HAS_VALUE(body_b);

  FakeState().pending_events = {
    events::PhysicsEvent {
      .type = events::PhysicsEventType::kContactBegin,
      .body_a = *body_a,
      .body_b = *body_b,
    },
  };

  RunPhysicsStep();
  const auto scene_events = module_->ConsumeSceneEvents();
  ASSERT_EQ(scene_events.size(), 1U);
  const auto& event = scene_events.front();
  EXPECT_EQ(event.type, events::PhysicsEventType::kContactBegin);
  ASSERT_HAS_VALUE(event.node_a);
  ASSERT_HAS_VALUE(event.node_b);
  EXPECT_EQ(event.node_a.value(), node_a.GetHandle());
  EXPECT_EQ(event.node_b.value(), node_b.GetHandle());

  const auto stats = module_->GetSyncDiagnostics();
  EXPECT_EQ(stats.event_drain_calls, 1U);
  EXPECT_EQ(stats.event_drain_count, 1U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, ConsumeSceneEventsDrainsBuffer)
{
  auto node_a = scene_->CreateNode("event-drain-a");
  auto node_b = scene_->CreateNode("event-drain-b");
  ASSERT_TRUE(node_a.IsValid());
  ASSERT_TRUE(node_b.IsValid());
  const auto body_a = AttachBody(node_a, body::BodyType::kDynamic);
  const auto body_b = AttachBody(node_b, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body_a);
  ASSERT_HAS_VALUE(body_b);

  FakeState().pending_events = {
    events::PhysicsEvent {
      .type = events::PhysicsEventType::kContactBegin,
      .body_a = *body_a,
      .body_b = *body_b,
    },
  };

  RunPhysicsStep();
  const auto first = module_->ConsumeSceneEvents();
  ASSERT_EQ(first.size(), 1U);
  const auto second = module_->ConsumeSceneEvents();
  EXPECT_TRUE(second.empty());

  FakeState().pending_events = {
    events::PhysicsEvent {
      .type = events::PhysicsEventType::kContactEnd,
      .body_a = *body_a,
      .body_b = *body_b,
    },
  };
  RunPhysicsStep();
  const auto third = module_->ConsumeSceneEvents();
  ASSERT_EQ(third.size(), 1U);
  EXPECT_EQ(third[0].type, events::PhysicsEventType::kContactEnd);
}

NOLINT_TEST_F(PhysicsModuleSyncTest,
  SceneMutationMapsAggregateNodeFromEventUserDataWhenBodyMappingIsMissing)
{
  auto soft_node = scene_->CreateNode("soft-event-node");
  ASSERT_TRUE(soft_node.IsValid());
  RunFrameStart();
  scene_->Update();

  const std::array<uint8_t, 1> soft_body_blob { 1U };
  auto soft_body_desc = softbody::SoftBodyDesc {};
  soft_body_desc.settings_blob = std::span<const uint8_t> {
    soft_body_blob.data(),
    soft_body_blob.size(),
  };
  const auto created_soft_body = module_->SoftBodies().CreateSoftBody(
    module_->GetWorldId(), soft_body_desc);
  ASSERT_HAS_VALUE(created_soft_body);
  const auto aggregate_id = created_soft_body.value();
  module_->RegisterNodeAggregateMapping(soft_node.GetHandle(), aggregate_id,
    aggregate::AggregateAuthority::kSimulation);

  FakeState().pending_events = {
    events::PhysicsEvent {
      .type = events::PhysicsEventType::kTriggerBegin,
      .body_a = BodyId { 777U },
      .body_b = BodyId { 888U },
      .user_data_a = static_cast<uint64_t>(aggregate_id.get()),
      .user_data_b = 0U,
    },
  };

  RunPhysicsStep();
  const auto scene_events = module_->ConsumeSceneEvents();
  ASSERT_EQ(scene_events.size(), 1U);
  const auto& event = scene_events.front();
  ASSERT_HAS_VALUE(event.node_a);
  EXPECT_EQ(event.node_a.value(), soft_node.GetHandle());
  EXPECT_FALSE(event.node_b.has_value());
}

//! The bodies of characters are among those that are awake, and are no nodes of
//! rigid bodies.
NOLINT_TEST_F(PhysicsModuleSyncTest, CharactersDoNotCrowdOutBodies)
{
  auto sailor = scene_->CreateNode("sailor");
  auto crate = scene_->CreateNode("crate");
  const auto body = AttachBody(crate, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(body);
  ASSERT_HAS_VALUE(
    ScenePhysics::AttachCharacter(observer_ptr<PhysicsModule> { module_.get() },
      sailor, character::CharacterSettings {}));

  constexpr auto kBodyOfSailor = BodyId { 1000U };
  constexpr auto kPlace = Vec3 { 0.0F, 0.0F, 3.0F };
  FakeState().active_transforms = {
    { .body_id = kBodyOfSailor },
    { .body_id = *body, .position = kPlace },
  };
  RunPhysicsStep();
  EXPECT_EQ(crate.GetTransform().GetLocalPosition(), kPlace);
}

//! The scene has not computed the places of these nodes yet.
NOLINT_TEST_F(PhysicsModuleSyncTest, CharacterStartsWhereItsNodeWasPutNow)
{
  auto ship = scene_->CreateNode("ship");
  RunFrameStart();
  scene_->Update();
  ASSERT_TRUE(ship.GetTransform().SetLocalPosition({ 10.0F, 0.0F, 0.0F }));
  auto sailor = scene_->CreateChildNode(ship, "sailor");
  ASSERT_HAS_VALUE(sailor);
  ASSERT_TRUE(sailor->GetTransform().SetLocalPosition({ 0.0F, 2.0F, 0.0F }));

  const auto attached = ScenePhysics::AttachCharacter(
    observer_ptr<PhysicsModule> { module_.get() }, *sailor,
    character::CharacterSettings {});
  ASSERT_HAS_VALUE(attached);
  EXPECT_EQ(
    FakeState().characters.at(*attached).position, Vec3(10.0F, 2.0F, 0.0F));
}

//! Also in a scene without any rigid body.
NOLINT_TEST_F(PhysicsModuleSyncTest, SoftBodyKeepsTheTurnOfThisFrame)
{
  auto sail = scene_->CreateNode("sail");
  RunFrameStart();
  scene_->Update();
  constexpr auto kSettings = std::array<uint8_t, 1U> { 0x1U };
  const auto soft_body
    = module_->SoftBodies().CreateSoftBody(module_->GetWorldId(),
      softbody::SoftBodyDesc {
        .settings_blob = kSettings,
      });
  ASSERT_HAS_VALUE(soft_body);
  module_->RegisterNodeAggregateMapping(sail.GetHandle(), soft_body.value(),
    aggregate::AggregateAuthority::kSimulation);
  FakeState().soft_bodies.at(soft_body.value()).state.center_of_mass
    = Vec3 { 0.0F, 0.0F, 3.0F };

  constexpr auto kTurned = Quat { 0.0F, 0.0F, 0.0F, 1.0F };
  ASSERT_TRUE(sail.GetTransform().SetLocalRotation(kTurned));
  RunPhysicsStep();

  EXPECT_EQ(sail.GetTransform().GetLocalPosition(), Vec3(0.0F, 0.0F, 3.0F));
  EXPECT_EQ(sail.GetTransform().GetLocalRotation(), kTurned);
}

#ifndef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, OnFrameStartWrongPhase_Death)
{
  frame_.SetCurrentPhase(
    core::PhaseId::kSceneMutation, engine::internal::EngineTagFactory::Get());
  NOLINT_EXPECT_DEATH(
    module_->OnFrameStart(observer_ptr<engine::FrameContext> { &frame_ }),
    ".*");
}
#endif

#ifndef NDEBUG
NOLINT_TEST_F(PhysicsModuleSyncTest, OnPhysicsStepWrongPhase_Death)
{
  frame_.SetCurrentPhase(
    core::PhaseId::kGameplay, engine::internal::EngineTagFactory::Get());
  NOLINT_EXPECT_DEATH(co::Run(loop_,
                        [&]() -> co::Co<> {
                          co_await module_->OnPhysicsStep(
                            observer_ptr<engine::FrameContext> { &frame_ });
                          co_return;
                        }),
    ".*");
}
#endif

} // namespace oxygen::physics::test
