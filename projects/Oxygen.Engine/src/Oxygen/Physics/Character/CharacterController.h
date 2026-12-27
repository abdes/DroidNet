//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Physics/CollisionLayers.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/Physics/Shape/PlacedShape.h>

namespace oxygen::physics::character {

//! Settings of the solver of Jolt. Another backend does not read them.
struct JoltCharacterTuning final {
  //! How many contacts one move considers. Zero: as many as Jolt does.
  uint32_t max_num_hits { 0U };
  //! Cosine of the angle below which two contacts count as one. Zero: that of
  //! Jolt.
  float hit_reduction_cos_max_angle { 0.0F };
};

//! What a character is, and not where.
struct CharacterSettings {
  //! What stops it. A capsule fits best, since it has no edge that catches.
  PlacedShape shape {
    .geometry = CapsuleShape { .radius = 0.5F, .half_height = 1.0F },
  };
  //! What rays and moving bodies meet. Without it, they meet `shape`.
  std::optional<PlacedShape> inner_shape;
  //! How it presses on what it stands on.
  float mass_kg { 80.0F };
  //! The steepest ground it walks on. Steeper ground is a wall.
  float max_slope_angle_radians { 0.785398F }; // 45 degrees
  //! The highest step it climbs without a jump, in meters. A round foot gets
  //! over a little more, since it rolls over the edge.
  float step_height { 0.3F };
  //! How far it is held down when the ground goes down, in meters. With zero,
  //! it falls off each step.
  float step_down_distance { 0.0F };
  //! The largest force it pushes other bodies with, in newtons.
  float max_strength { 100.0F };
  //! The gap it keeps to surfaces, in meters.
  float character_padding { 0.02F };
  //! The part of an overlap that one move resolves, from 0 to 1.
  float penetration_recovery_speed { 1.0F };
  //! How far around itself it looks for what it may run into, in meters.
  float predictive_contact_distance { 0.1F };
  JoltCharacterTuning jolt {};
  CollisionLayer collision_layer { kCollisionLayerDefault };
  CollisionMask collision_mask { kCollisionMaskAll };
  uint64_t user_data { 0 };
};

//! A character and where it starts in the world.
struct CharacterDesc final : CharacterSettings {
  Vec3 initial_position { 0.0F, 0.0F, 0.0F };
  Quat initial_rotation { 1.0F, 0.0F, 0.0F, 0.0F };
};

//! What a character is to do for the time of one move.
struct CharacterMoveInput final {
  //! The whole velocity, in meters per second. Gravity is part of it: a
  //! character does not fall by itself.
  Vec3 desired_velocity { 0.0F, 0.0F, 0.0F };
  //! Whether it climbs steps, and is held down where the ground goes down. Not
  //! when it leaves the ground on purpose, or has none.
  bool keeps_to_ground { true };
};

struct CharacterState final {
  //! It stands on something that is not too steep for it.
  bool is_grounded { false };
  Vec3 position { 0.0F, 0.0F, 0.0F };
  Quat rotation { 1.0F, 0.0F, 0.0F, 0.0F };
  //! What is left of the desired velocity after all that stopped it: nothing
  //! downwards when it stands, and nothing into a wall.
  Vec3 velocity { 0.0F, 0.0F, 0.0F };
};

struct CharacterMoveResult final {
  CharacterState state {};
  //! The body it ran into, such as a wall. Ground that it can walk on does not
  //! count, and another character has no body that could be named.
  std::optional<BodyId> hit_body;
};

} // namespace oxygen::physics::character
