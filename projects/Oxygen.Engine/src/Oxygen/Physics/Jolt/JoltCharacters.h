//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Jolt/Jolt.h> // IWYU pragma: keep (must always be first)

#include <cstdint>
#include <mutex>
#include <unordered_map>

#include <Jolt/Core/Reference.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/PhysicsError.h>
#include <Oxygen/Physics/System/ICharacterApi.h>

namespace oxygen::physics::jolt {

class JoltWorld;

//! Characters, moved by the character controller of Jolt.
/*!
 The controller is no body: it moves by asking what is in the way. So that rays,
 zones and moving bodies meet the character too, it comes with a kinematic body
 that is put where the controller is after each move.
*/
class JoltCharacters final : public system::ICharacterApi {
public:
  explicit JoltCharacters(JoltWorld& world);
  ~JoltCharacters() override = default;

  OXYGEN_MAKE_NON_COPYABLE(JoltCharacters)
  OXYGEN_MAKE_NON_MOVABLE(JoltCharacters)

  auto CreateCharacter(WorldId world_id, const character::CharacterDesc& desc)
    -> PhysicsResult<CharacterId> override;
  auto DestroyCharacter(WorldId world_id, CharacterId character_id)
    -> PhysicsResult<void> override;

  auto MoveCharacter(WorldId world_id, CharacterId character_id,
    const character::CharacterMoveInput& input, float delta_time)
    -> PhysicsResult<character::CharacterMoveResult> override;

private:
  struct Character final {
    WorldId world_id { kInvalidWorldId };
    JPH::Ref<JPH::CharacterVirtual> controller;
    JPH::BodyID body_id;
    JPH::ObjectLayer object_layer { JPH::cObjectLayerInvalid };
    float step_height { 0.0F };
    float step_down_distance { 0.0F };
  };

  [[nodiscard]] auto FindCharacter(WorldId world_id, CharacterId character_id)
    -> PhysicsResult<Character>;

  observer_ptr<JoltWorld> world_;
  mutable std::mutex mutex_;
  uint32_t next_character_id_ { 1U };
  std::unordered_map<CharacterId, Character> characters_;
};

} // namespace oxygen::physics::jolt
