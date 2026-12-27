//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string_view>

#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Character/CharacterController.h>
#include <Oxygen/Physics/SoftBody/SoftBodyDesc.h>
#include <Oxygen/Physics/api_export.h>

namespace oxygen::physics {

//! The name of the first setting whose value the simulation cannot take, or
//! nothing when it can take all of them.
/*!
 A simulation refuses what has such a setting. Whoever fills in the settings
 can ask first, to tell the author which one it is. Forms are not looked at.
*/
OXGN_PHYS_NDAPI auto FindInvalidSetting(
  const body::BodySettings& settings) noexcept
  -> std::optional<std::string_view>;
OXGN_PHYS_NDAPI auto FindInvalidSetting(
  const character::CharacterSettings& settings) noexcept
  -> std::optional<std::string_view>;
OXGN_PHYS_NDAPI auto FindInvalidSetting(
  const softbody::SoftBodyMaterialParams& settings) noexcept
  -> std::optional<std::string_view>;
OXGN_PHYS_NDAPI auto FindInvalidSetting(
  const softbody::SoftBodyDesc& settings) noexcept
  -> std::optional<std::string_view>;

} // namespace oxygen::physics
