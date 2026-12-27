//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <Oxygen/Physics/SoftBody/SoftBodyDesc.h>

// Prepared data in the form that the backend of this build reads. Without a
// backend, the data is a single byte.

namespace oxygen::physics::test {

//! A soft cube with sides of about 25 cm.
struct SoftCube final {
  std::uint32_t points_per_side { 4U };
  float volume_compliance { 1.0e-6F };
};

[[nodiscard]] auto MakeSoftBodySettingsBlob(const SoftCube& cube = {})
  -> std::vector<std::uint8_t>;

//! A hollow soft ball with a radius of 50 cm. It has the compliances of
//! `params` for its edges, shear and bends.
[[nodiscard]] auto MakeSoftBallSettingsBlob(
  const softbody::SoftBodyMaterialParams& params) -> std::vector<std::uint8_t>;

//! The engine drives the first two wheels, when there are two.
[[nodiscard]] auto MakeVehicleConstraintSettingsBlob(std::size_t wheel_count)
  -> std::vector<std::uint8_t>;

//! Wheels are on the left and on the right in turn. There are at least two, and
//! the first one of each side drives its track.
[[nodiscard]] auto MakeTrackedVehicleConstraintSettingsBlob(
  std::size_t wheel_count) -> std::vector<std::uint8_t>;

} // namespace oxygen::physics::test
