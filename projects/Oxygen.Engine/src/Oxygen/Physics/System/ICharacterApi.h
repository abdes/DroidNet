//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Physics/Character/CharacterController.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/PhysicsError.h>

namespace oxygen::physics::system {

//! Character controller domain API.
/*!
 A character is given a velocity, and finds out how far it gets: it stops at
 walls, climbs steps and stays on slopes. It knows no gravity, no jumps and no
 keys. Those belong to whoever gives the velocity.
*/
class ICharacterApi {
public:
  ICharacterApi() = default;
  virtual ~ICharacterApi() = default;

  OXYGEN_MAKE_NON_COPYABLE(ICharacterApi)
  OXYGEN_MAKE_NON_MOVABLE(ICharacterApi)

  virtual auto CreateCharacter(WorldId world_id,
    const character::CharacterDesc& desc) -> PhysicsResult<CharacterId> = 0;
  virtual auto DestroyCharacter(WorldId world_id, CharacterId character_id)
    -> PhysicsResult<void> = 0;

  //! Moves a character at once, for `delta_time` seconds.
  /*!
   It goes as far as it gets with the velocity, and pushes what it is strong
   enough for. The bodies in its way are where the last step of the simulation
   has left them. Must not be called during a step.

   @return Where the character is now and what stopped it.
   `PhysicsError::kInvalidArgument` when the time is not above zero or the
   velocity is not finite.
  */
  virtual auto MoveCharacter(WorldId world_id, CharacterId character_id,
    const character::CharacterMoveInput& input, float delta_time)
    -> PhysicsResult<character::CharacterMoveResult> = 0;
};

} // namespace oxygen::physics::system
