//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <limits>
#include <numbers>
#include <tuple>

#include <glm/ext/quaternion_trigonometric.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Character/CharacterController.h>
#include <Oxygen/Physics/CollisionLayers.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/PhysicsError.h>
#include <Oxygen/Physics/Query/Raycast.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/Physics/Shape/PlacedShape.h>
#include <Oxygen/Physics/World/WorldDesc.h>
#include <Oxygen/Physics/test/Jolt/Jolt_test_fixture.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::physics::test::jolt {
namespace {

  constexpr auto kDeltaTime = 1.0F / 60.0F;
  constexpr auto kSecond = 60;
  constexpr auto kRadius = 0.3F;
  constexpr auto kHalfCylinder = 0.6F;
  //! From the middle of the character to its feet.
  constexpr auto kFeet = kRadius + kHalfCylinder;
  constexpr auto kWalkSpeed = 2.0F;
  //! The gap that a character keeps to surfaces, and a little more.
  constexpr auto kTolerance = 0.05F;

  //! A character on a floor whose surface is at zero. It walks along +X.
  class JoltCharacterMovementTest : public JoltTestFixture {
  protected:
    auto SetUp() -> void override
    {
      JoltTestFixture::SetUp();
      AssertBackendAvailabilityContract();
      if (!HasBackend()) {
        GTEST_SKIP() << "No physics backend available.";
      }
      const auto world = System().Worlds().CreateWorld(world::WorldDesc {});
      ASSERT_HAS_VALUE(world);
      world_id_ = *world;
      AddBox({ 0.0F, 0.0F, -0.5F }, { .extents = { 20.0F, 20.0F, 0.5F } });
    }

    auto TearDown() -> void override
    {
      if (IsValid(world_id_)) {
        EXPECT_TRUE(System().Worlds().DestroyWorld(world_id_).has_value());
      }
    }

    auto AddBox(const Vec3& center, const BoxShape& box,
      const body::BodyDesc& settings = {}) -> BodyId
    {
      auto desc = settings;
      desc.shape = box;
      desc.initial_position = center;
      const auto body = System().Bodies().CreateBody(world_id_, desc);
      EXPECT_TRUE(body.has_value());
      return body.value_or(kInvalidBodyId);
    }

    static auto Settings() -> character::CharacterDesc
    {
      auto desc = character::CharacterDesc {};
      desc.shape.geometry
        = CapsuleShape { .radius = kRadius, .half_height = kHalfCylinder };
      desc.initial_position = { 0.0F, 0.0F, kFeet + kTolerance };
      return desc;
    }

    auto AddCharacter(const character::CharacterDesc& desc) -> CharacterId
    {
      const auto character
        = System().Characters().CreateCharacter(world_id_, desc);
      EXPECT_TRUE(character.has_value());
      return character.value_or(kInvalidCharacterId);
    }

    //! How fast it walks along +X, and for how many moves.
    struct Walking {
      float speed { 0.0F };
      int moves { 0 };
    };

    //! Moves as a game does: it walks, and falls as long as it does not stand.
    auto Walk(const CharacterId character, const Walking& walking)
      -> character::CharacterMoveResult
    {
      auto last = character::CharacterMoveResult {};
      for (auto i = 0; i < walking.moves; ++i) {
        const auto fall_speed
          = last.state.is_grounded ? 0.0F : last.state.velocity.z;
        const auto fall = fall_speed - (GravityMagnitude * kDeltaTime);
        const auto moved
          = System().Characters().MoveCharacter(world_id_, character,
            character::CharacterMoveInput {
              .desired_velocity = Vec3 { walking.speed, 0.0F, fall },
            },
            kDeltaTime);
        EXPECT_TRUE(moved.has_value());
        last = moved.value_or(character::CharacterMoveResult {});
      }
      return last;
    }

    [[nodiscard]] auto World() const -> WorldId { return world_id_; }

  private:
    WorldId world_id_ { kInvalidWorldId };
  };

} // namespace

NOLINT_TEST_F(JoltCharacterMovementTest, StandsOnTheFloor)
{
  auto desc = Settings();
  desc.initial_position.z = kFeet + 1.0F;
  const auto character = AddCharacter(desc);

  EXPECT_FALSE(
    Walk(character, { .speed = 0.0F, .moves = 1 }).state.is_grounded);
  const auto landed = Walk(character, { .speed = 0.0F, .moves = kSecond });

  EXPECT_TRUE(landed.state.is_grounded);
  EXPECT_NEAR(landed.state.position.z, kFeet, kTolerance);
  EXPECT_NEAR(landed.state.velocity.z, 0.0F, kTolerance);
  EXPECT_FALSE(landed.hit_body.has_value());
}

NOLINT_TEST_F(JoltCharacterMovementTest, FallsWhenTheFloorEnds)
{
  auto desc = Settings();
  desc.initial_position.x = 19.0F;
  const auto character = AddCharacter(desc);

  const auto moved
    = Walk(character, { .speed = kWalkSpeed, .moves = 2 * kSecond });

  EXPECT_FALSE(moved.state.is_grounded);
  EXPECT_LT(moved.state.position.z, 0.0F);
}

NOLINT_TEST_F(JoltCharacterMovementTest, StopsAtAWallAndNamesIt)
{
  const auto wall
    = AddBox({ 1.5F, 0.0F, 2.0F }, { .extents = { 0.5F, 5.0F, 2.0F } });
  const auto character = AddCharacter(Settings());

  const auto moved
    = Walk(character, { .speed = kWalkSpeed, .moves = 2 * kSecond });

  EXPECT_NEAR(moved.state.position.x, 1.0F - kRadius, kTolerance);
  EXPECT_NEAR(moved.state.velocity.x, 0.0F, kTolerance);
  EXPECT_TRUE(moved.state.is_grounded);
  ASSERT_HAS_VALUE(moved.hit_body);
  EXPECT_EQ(*moved.hit_body, wall);
}

NOLINT_TEST_F(JoltCharacterMovementTest, StopsAtAnotherCharacterWithoutAName)
{
  auto desc = Settings();
  desc.initial_position.x = 2.0F;
  std::ignore = AddCharacter(desc);
  const auto character = AddCharacter(Settings());

  const auto moved
    = Walk(character, { .speed = kWalkSpeed, .moves = 2 * kSecond });

  EXPECT_NEAR(moved.state.position.x, 2.0F - (2.0F * kRadius), kTolerance);
  EXPECT_FALSE(moved.hit_body.has_value());
}

NOLINT_TEST_F(JoltCharacterMovementTest, ClimbsStepsUpToItsStepHeight)
{
  constexpr auto kLow = 0.25F;
  constexpr auto kHigh = 0.8F;
  AddBox(
    { 3.0F, 0.0F, kLow / 2.0F }, { .extents = { 2.0F, 5.0F, kLow / 2.0F } });
  AddBox(
    { 5.0F, 0.0F, kHigh / 2.0F }, { .extents = { 2.0F, 5.0F, kHigh / 2.0F } });
  auto desc = Settings();
  desc.step_height = 0.3F;
  const auto character = AddCharacter(desc);

  const auto moved
    = Walk(character, { .speed = kWalkSpeed, .moves = 4 * kSecond });

  // It is on the low step, and stands in front of the high one.
  EXPECT_NEAR(moved.state.position.z, kLow + kFeet, kTolerance);
  EXPECT_NEAR(moved.state.position.x, 3.0F - kRadius, 2.0F * kTolerance);
  EXPECT_TRUE(moved.state.is_grounded);
}

NOLINT_TEST_F(JoltCharacterMovementTest, ClimbsOnlySlopesThatItMayWalkOn)
{
  // Comes out of the floor near the character, and rises along +X.
  constexpr auto kSlope = std::numbers::pi_v<float> / 6.0F;
  auto slope = body::BodyDesc {};
  slope.initial_rotation = glm::angleAxis(-kSlope, Vec3 { 0.0F, 1.0F, 0.0F });
  AddBox({ 1.0F, 0.0F, -0.5F }, { .extents = { 10.0F, 5.0F, 0.5F } }, slope);

  auto desc = Settings();
  desc.initial_position.z = kFeet + 1.0F;
  desc.step_height = 0.0F;
  desc.max_slope_angle_radians = kSlope + 0.1F;
  desc.collision_layer = CollisionLayer { 1U };
  desc.collision_mask = CollisionMask { 1U };
  const auto climber = AddCharacter(desc);
  desc.max_slope_angle_radians = kSlope - 0.1F;
  const auto other = AddCharacter(desc);

  const auto climbed
    = Walk(climber, { .speed = kWalkSpeed, .moves = 2 * kSecond });
  const auto stopped
    = Walk(other, { .speed = kWalkSpeed, .moves = 2 * kSecond });

  EXPECT_TRUE(climbed.state.is_grounded);
  EXPECT_GT(climbed.state.position.z, stopped.state.position.z + 0.5F);
}

NOLINT_TEST_F(JoltCharacterMovementTest, IsHeldDownWhereTheGroundGoesDown)
{
  constexpr auto kDrop = 0.2F;
  AddBox(
    { 0.0F, 0.0F, kDrop / 2.0F }, { .extents = { 1.0F, 5.0F, kDrop / 2.0F } });
  auto desc = Settings();
  desc.initial_position.z += kDrop;
  desc.collision_layer = CollisionLayer { 1U };
  desc.collision_mask = CollisionMask { 1U };
  desc.step_down_distance = 0.3F;
  const auto held = AddCharacter(desc);
  desc.step_down_distance = 0.0F;
  const auto falling = AddCharacter(desc);

  const auto moves_off_the_ground = [&](const CharacterId character) -> int {
    std::ignore = Walk(character, { .speed = 0.0F, .moves = 10 });
    auto off_the_ground = 0;
    for (auto i = 0; i < 2 * kSecond; ++i) {
      off_the_ground += Walk(character, { .speed = kWalkSpeed, .moves = 1 })
                          .state.is_grounded
        ? 0
        : 1;
    }
    return off_the_ground;
  };

  // The edge is too steep for its round foot during the last 9 cm, with slopes
  // of 45 degrees and the gap it keeps. That is less than three moves.
  constexpr auto kMovesOnTheEdge = 3;
  EXPECT_LE(moves_off_the_ground(held), kMovesOnTheEdge);
  EXPECT_GT(moves_off_the_ground(falling), kMovesOnTheEdge);
}

NOLINT_TEST_F(JoltCharacterMovementTest, AJumpLeavesTheGround)
{
  auto desc = Settings();
  desc.step_down_distance = 0.5F;
  const auto character = AddCharacter(desc);
  ASSERT_TRUE(
    Walk(character, { .speed = 0.0F, .moves = kSecond }).state.is_grounded);

  const auto jumped = System().Characters().MoveCharacter(World(), character,
    character::CharacterMoveInput {
      .desired_velocity = Vec3 { 0.0F, 0.0F, 5.0F },
      .keeps_to_ground = false,
    },
    kDeltaTime);

  ASSERT_HAS_VALUE(jumped);
  EXPECT_FALSE(jumped->state.is_grounded);
  EXPECT_FLOAT_EQ(jumped->state.velocity.z, 5.0F);
}

NOLINT_TEST_F(JoltCharacterMovementTest, WalksThroughWhatItsMaskLeavesOut)
{
  auto ghost = body::BodyDesc {};
  ghost.collision_layer = CollisionLayer { 3U };
  AddBox({ 1.5F, 0.0F, 2.0F }, { .extents = { 0.5F, 5.0F, 2.0F } }, ghost);
  auto desc = Settings();
  desc.collision_mask = CollisionMask { ~(1U << 3U) };
  const auto character = AddCharacter(desc);

  const auto moved
    = Walk(character, { .speed = kWalkSpeed, .moves = 2 * kSecond });

  EXPECT_GT(moved.state.position.x, 2.0F + kRadius);
  EXPECT_FALSE(moved.hit_body.has_value());
}

NOLINT_TEST_F(JoltCharacterMovementTest, PushesNoHarderThanItsStrength)
{
  const auto pushed_distance
    = [this](const float strength, const float lane) -> float {
    auto crate = body::BodyDesc {};
    crate.type = body::BodyType::kDynamic;
    crate.friction = 0.0F;
    const auto crate_id = AddBox(
      { 1.0F, lane, 0.25F }, { .extents = { 0.25F, 0.25F, 0.25F } }, crate);
    auto desc = Settings();
    desc.initial_position.y = lane;
    desc.max_strength = strength;
    desc.step_height = 0.0F;
    const auto character = AddCharacter(desc);
    for (auto i = 0; i < kSecond; ++i) {
      std::ignore = Walk(character, { .speed = kWalkSpeed, .moves = 1 });
      EXPECT_TRUE(
        System().Worlds().Step(World(), kDeltaTime, 1, kDeltaTime).has_value());
    }
    const auto position = System().Bodies().GetBodyPosition(World(), crate_id);
    EXPECT_TRUE(position.has_value());
    return position.value_or(Vec3 { 0.0F }).x - 1.0F;
  };

  EXPECT_NEAR(pushed_distance(0.0F, -5.0F), 0.0F, kTolerance);
  EXPECT_GT(pushed_distance(5000.0F, 5.0F), 4.0F * kTolerance);
}

NOLINT_TEST_F(JoltCharacterMovementTest, RaysMeetTheInnerShape)
{
  constexpr auto kInnerRadius = 0.1F;
  auto desc = Settings();
  desc.inner_shape = PlacedShape {
    .geometry = SphereShape { .radius = kInnerRadius },
  };
  const auto character = AddCharacter(desc);
  const auto moved = Walk(character, { .speed = kWalkSpeed, .moves = kSecond });

  const auto hit = System().Queries().Raycast(World(),
    query::RaycastDesc {
      .origin = moved.state.position + Vec3 { 0.0F, 3.0F, 0.0F },
      .direction = Vec3 { 0.0F, -1.0F, 0.0F },
      .max_distance = 5.0F,
    });

  ASSERT_HAS_VALUE(hit);
  ASSERT_HAS_VALUE(*hit);
  EXPECT_NEAR((*hit)->distance, 3.0F - kInnerRadius, 1.0e-3F);
}

NOLINT_TEST_F(JoltCharacterMovementTest, RefusesSettingsThatMakeNoSense)
{
  const auto error_of = [this](const auto& change) -> PhysicsError {
    auto desc = Settings();
    change(desc);
    const auto created = System().Characters().CreateCharacter(World(), desc);
    return created.has_value() ? PhysicsError::kNotImplemented
                               : created.error();
  };

  EXPECT_EQ(error_of([](auto& desc) -> void { desc.step_height = -0.1F; }),
    PhysicsError::kInvalidArgument);
  EXPECT_EQ(error_of([](auto& desc) -> void {
    desc.max_strength = std::numeric_limits<float>::quiet_NaN();
  }),
    PhysicsError::kInvalidArgument);
  EXPECT_EQ(
    error_of([](auto& desc) -> void { desc.max_slope_angle_radians = 2.0F; }),
    PhysicsError::kInvalidArgument);
}

NOLINT_TEST_F(JoltCharacterMovementTest, OutlivesItsWorld)
{
  auto& worlds = System().Worlds();
  const auto world = worlds.CreateWorld(world::WorldDesc {});
  ASSERT_HAS_VALUE(world);
  const auto character
    = System().Characters().CreateCharacter(*world, Settings());
  ASSERT_HAS_VALUE(character);

  EXPECT_TRUE(worlds.DestroyWorld(*world).has_value());

  EXPECT_TRUE(System()
      .Characters()
      .MoveCharacter(
        *world, *character, character::CharacterMoveInput {}, kDeltaTime)
      .has_error());
}

} // namespace oxygen::physics::test::jolt
