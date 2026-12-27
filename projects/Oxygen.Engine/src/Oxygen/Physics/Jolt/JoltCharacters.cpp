//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Jolt/Jolt.h> // IWYU pragma: keep (must always be first)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <numbers>
#include <optional>

#include <Jolt/Core/Reference.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/MotionQuality.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Character/CharacterBase.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>
#include <Jolt/Physics/EActivation.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Character/CharacterController.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/Jolt/Converters.h>
#include <Oxygen/Physics/Jolt/JoltCharacters.h>
#include <Oxygen/Physics/Jolt/JoltWorld.h>
#include <Oxygen/Physics/PhysicsError.h>
#include <Oxygen/Physics/Shape/PlacedShape.h>
#include <Oxygen/Physics/SimulationRange.h>

namespace {

namespace character = oxygen::physics::character;
namespace jolt = oxygen::physics::jolt;
using oxygen::Err;
using oxygen::Quat;
using oxygen::Vec3;
using oxygen::physics::PhysicsError;
using oxygen::physics::PhysicsResult;

auto UpAxis() -> JPH::Vec3 { return jolt::ToJoltVec3(oxygen::space::move::Up); }

auto AreSettingsValid(const character::CharacterDesc& desc) -> bool
{
  const auto is_positive_or_zero = [](const float value) -> bool {
    return std::isfinite(value) && value >= 0.0F;
  };
  const auto distances = std::array {
    desc.step_height,
    desc.step_down_distance,
    desc.character_padding,
    desc.predictive_contact_distance,
  };
  const auto has_valid_distances
    = std::ranges::all_of(distances, is_positive_or_zero);
  const auto has_valid_strength = is_positive_or_zero(desc.mass_kg)
    && is_positive_or_zero(desc.max_strength);
  const auto has_valid_slope = is_positive_or_zero(desc.max_slope_angle_radians)
    && desc.max_slope_angle_radians <= std::numbers::pi_v<float> / 2.0F;
  const auto has_valid_recovery
    = is_positive_or_zero(desc.penetration_recovery_speed)
    && desc.penetration_recovery_speed <= 1.0F;
  const auto has_valid_reduction
    = std::abs(desc.jolt.hit_reduction_cos_max_angle) <= 1.0F;
  return has_valid_distances && has_valid_strength && has_valid_slope
    && has_valid_recovery && has_valid_reduction;
}

auto MakePlacedShape(const oxygen::physics::PlacedShape& shape)
  -> PhysicsResult<JPH::RefConst<JPH::Shape>>
{
  if (jolt::MustBeStatic(shape.geometry)) {
    return Err(PhysicsError::kInvalidArgument);
  }
  const auto built = jolt::MakeShape(shape.geometry);
  if (built.has_error()) {
    return Err(built.error());
  }
  return jolt::ApplyShapeLocalTransform(
    shape.geometry, built.value(), shape.position, shape.rotation, shape.scale);
}

auto MakeControllerSettings(const character::CharacterDesc& desc,
  const JPH::RefConst<JPH::Shape>& shape) -> JPH::CharacterVirtualSettings
{
  auto settings = JPH::CharacterVirtualSettings {};
  settings.mUp = UpAxis();
  settings.mShape = shape;
  settings.mMaxSlopeAngle = desc.max_slope_angle_radians;
  settings.mMass = desc.mass_kg;
  settings.mMaxStrength = desc.max_strength;
  settings.mCharacterPadding = desc.character_padding;
  settings.mPenetrationRecoverySpeed = desc.penetration_recovery_speed;
  settings.mPredictiveContactDistance = desc.predictive_contact_distance;
  if (desc.jolt.max_num_hits != 0U) {
    settings.mMaxNumHits = desc.jolt.max_num_hits;
  }
  if (desc.jolt.hit_reduction_cos_max_angle != 0.0F) {
    settings.mHitReductionCosMaxAngle = desc.jolt.hit_reduction_cos_max_angle;
  }
  return settings;
}

//! Whether `contact` holds the character back. Zones only notice it.
auto IsStoppedBy(const JPH::CharacterVirtual::Contact& contact) -> bool
{
  return contact.mHadCollision && !contact.mWasDiscarded && !contact.mIsSensorB;
}

//! What is left of the velocity after the contacts have stopped a part of it.
auto RemainingVelocity(const JPH::CharacterVirtual& controller) -> JPH::Vec3
{
  auto velocity = controller.GetLinearVelocity();
  for (const auto& contact : controller.GetActiveContacts()) {
    if (!IsStoppedBy(contact)) {
      continue;
    }
    const auto into_contact
      = (velocity - contact.mLinearVelocity).Dot(contact.mContactNormal);
    if (into_contact < 0.0F) {
      velocity -= into_contact * contact.mContactNormal;
    }
  }
  return velocity;
}

//! The body that is most in the way of `desired_velocity`. Ground to walk on is
//! not in the way, and a body that `is_known` refuses has no name to give.
template <typename Predicate>
auto FindObstacle(const JPH::CharacterVirtual& controller,
  const JPH::Vec3 desired_velocity, const Predicate& is_known)
  -> std::optional<oxygen::physics::BodyId>
{
  auto obstacle = std::optional<oxygen::physics::BodyId> {};
  auto strongest = 0.0F;
  for (const auto& contact : controller.GetActiveContacts()) {
    const auto body_id = oxygen::physics::BodyId {
      contact.mBodyB.GetIndexAndSequenceNumber(),
    };
    const auto is_obstacle = IsStoppedBy(contact)
      && controller.IsSlopeTooSteep(contact.mSurfaceNormal)
      && is_known(body_id);
    const auto against = -desired_velocity.Dot(contact.mContactNormal);
    if (is_obstacle && against > strongest) {
      strongest = against;
      obstacle = body_id;
    }
  }
  return obstacle;
}

} // namespace

oxygen::physics::jolt::JoltCharacters::JoltCharacters(JoltWorld& world)
  : world_(&world)
{
}

auto oxygen::physics::jolt::JoltCharacters::CreateCharacter(
  const WorldId world_id, const character::CharacterDesc& desc)
  -> PhysicsResult<CharacterId>
{
  auto* world = world_.get();
  if (world == nullptr) {
    return Err(PhysicsError::kNotInitialized);
  }
  const auto simulation_lock = world->LockSimulationApi();
  const auto physics_system = world->TryGetPhysicsSystem(world_id);
  const auto body_interface = world->TryGetBodyInterface(world_id);
  if (physics_system == nullptr || body_interface == nullptr) {
    return Err(PhysicsError::kWorldNotFound);
  }
  if (!IsInSimulationRange(desc.initial_position)
    || !IsValidRotation(desc.initial_rotation) || !AreSettingsValid(desc)) {
    return Err(PhysicsError::kInvalidArgument);
  }

  const auto shape = MakePlacedShape(desc.shape);
  if (shape.has_error()) {
    return Err(shape.error());
  }
  auto body_shape = shape.value();
  if (desc.inner_shape.has_value()) {
    auto inner_shape = MakePlacedShape(*desc.inner_shape);
    if (inner_shape.has_error()) {
      return Err(inner_shape.error());
    }
    body_shape = inner_shape.move_value();
  }

  const auto object_layer
    = world->ResolveBodyObjectLayer(world_id, body::BodyType::kKinematic,
      desc.collision_layer, desc.collision_mask, false);
  if (object_layer.has_error()) {
    return Err(object_layer.error());
  }

  std::scoped_lock lock(mutex_);
  if (next_character_id_ == std::numeric_limits<uint32_t>::max()) {
    return Err(PhysicsError::kBackendInitFailed);
  }

  const auto position = ToJoltRVec3(desc.initial_position);
  const auto rotation = ToJoltQuat(NormalizeRotation(desc.initial_rotation));

  // Jolt can keep this body itself, but would then reach into the world when
  // the character goes, and a world may be destroyed before its characters.
  auto body_settings = JPH::BodyCreationSettings { body_shape, position,
    rotation, JPH::EMotionType::Kinematic, object_layer.value() };
  body_settings.mUserData = desc.user_data;
  body_settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
  // A zone notices only bodies that are awake.
  body_settings.mAllowSleeping = false;
  const auto body_id = body_interface->CreateAndAddBody(
    body_settings, JPH::EActivation::Activate);
  if (body_id.IsInvalid()) {
    return Err(PhysicsError::kBackendInitFailed);
  }

  const auto controller_settings = MakeControllerSettings(desc, shape.value());
  const auto character_id = CharacterId { next_character_id_++ };
  characters_.insert_or_assign(character_id,
    Character {
      .world_id = world_id,
      .controller = JPH::Ref<JPH::CharacterVirtual> {
        new JPH::CharacterVirtual(&controller_settings, position, rotation,
          desc.user_data, physics_system.get()),
      },
      .body_id = body_id,
      .object_layer = object_layer.value(),
      .step_height = desc.step_height,
      .step_down_distance = desc.step_down_distance,
    });
  return Ok(character_id);
}

auto oxygen::physics::jolt::JoltCharacters::DestroyCharacter(
  const WorldId world_id, const CharacterId character_id) -> PhysicsResult<void>
{
  auto* world = world_.get();
  if (world == nullptr) {
    return Err(PhysicsError::kNotInitialized);
  }
  const auto simulation_lock = world->LockSimulationApi();
  const auto found = FindCharacter(world_id, character_id);
  if (found.has_error()) {
    return Err(found.error());
  }
  {
    std::scoped_lock lock(mutex_);
    characters_.erase(character_id);
  }

  const auto body_interface = world->TryGetBodyInterface(world_id);
  if (body_interface == nullptr) {
    return Err(PhysicsError::kWorldNotFound);
  }
  body_interface->RemoveBody(found->body_id);
  body_interface->DestroyBody(found->body_id);
  return PhysicsResult<void>::Ok();
}

auto oxygen::physics::jolt::JoltCharacters::MoveCharacter(
  const WorldId world_id, const CharacterId character_id,
  const character::CharacterMoveInput& input, const float delta_time)
  -> PhysicsResult<character::CharacterMoveResult>
{
  const auto has_valid_time
    = IsInSimulationRange(delta_time) && delta_time > 0.0F;
  if (!has_valid_time || !IsInSimulationRange(input.desired_velocity)) {
    return Err(PhysicsError::kInvalidArgument);
  }
  auto* world = world_.get();
  if (world == nullptr) {
    return Err(PhysicsError::kNotInitialized);
  }
  const auto simulation_lock = world->LockSimulationApi();
  const auto physics_system = world->TryGetPhysicsSystem(world_id);
  const auto body_interface = world->TryGetBodyInterface(world_id);
  const auto temp_allocator = world->TryGetTempAllocator(world_id);
  if (physics_system == nullptr || body_interface == nullptr
    || temp_allocator == nullptr) {
    return Err(PhysicsError::kWorldNotFound);
  }
  const auto found = FindCharacter(world_id, character_id);
  if (found.has_error()) {
    return Err(found.error());
  }
  auto& controller = *found->controller;

  const auto desired_velocity = ToJoltVec3(input.desired_velocity);
  auto update = JPH::CharacterVirtual::ExtendedUpdateSettings {};
  update.mWalkStairsStepUp = input.keeps_to_ground
    ? UpAxis() * found->step_height
    : JPH::Vec3::sZero();
  update.mStickToFloorStepDown = input.keeps_to_ground
    ? -UpAxis() * found->step_down_distance
    : JPH::Vec3::sZero();
  controller.SetLinearVelocity(desired_velocity);
  controller.ExtendedUpdate(delta_time, physics_system->GetGravity(), update,
    physics_system->GetDefaultBroadPhaseLayerFilter(found->object_layer),
    physics_system->GetDefaultLayerFilter(found->object_layer),
    JPH::IgnoreSingleBodyFilter { found->body_id }, JPH::ShapeFilter {},
    *temp_allocator);

  const auto position = controller.GetPosition();
  const auto rotation = controller.GetRotation();
  body_interface->SetPositionAndRotation(
    found->body_id, position, rotation, JPH::EActivation::Activate);

  return Ok(character::CharacterMoveResult {
    .state = character::CharacterState {
      .is_grounded = controller.GetGroundState()
        == JPH::CharacterBase::EGroundState::OnGround,
      .position = ToOxygenVec3(position),
      .rotation = ToOxygenQuat(rotation),
      .velocity = ToOxygenVec3(RemainingVelocity(controller)),
    },
    .hit_body = FindObstacle(
      controller, desired_velocity, [&](const BodyId body_id) -> bool {
        return world->HasBody(world_id, body_id);
      }),
  });
}

auto oxygen::physics::jolt::JoltCharacters::FindCharacter(
  const WorldId world_id, const CharacterId character_id)
  -> PhysicsResult<Character>
{
  std::scoped_lock lock(mutex_);
  const auto it = characters_.find(character_id);
  if (it == characters_.end() || it->second.world_id != world_id) {
    return Err(PhysicsError::kCharacterNotFound);
  }
  return Ok(it->second);
}
