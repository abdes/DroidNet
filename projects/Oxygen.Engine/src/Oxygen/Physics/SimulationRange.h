//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cmath>

#include <Oxygen/Core/Constants.h>

namespace oxygen::physics {

//! The largest number that the simulation takes along one axis: of a place, a
//! velocity, a force, an impulse or a torque, in its SI unit. The simulation
//! squares such numbers, also after dividing by a small mass, and the largest
//! float is 3e38.
inline constexpr auto kLargestAxisValue = 1.0e9F;

//! No part of a shape is further than this from the middle of its body, in
//! meters. Its inertia grows with the fifth power.
inline constexpr auto kLargestShapeReach = 1.0e6F;

//! Whether the simulation can take `value`. It can take nothing that is not a
//! finite number.
[[nodiscard]] inline auto IsInSimulationRange(const float value) noexcept
  -> bool
{
  return std::abs(value) <= kLargestAxisValue;
}

[[nodiscard]] inline auto IsInSimulationRange(const Vec3& value) noexcept
  -> bool
{
  return IsInSimulationRange(value.x) && IsInSimulationRange(value.y)
    && IsInSimulationRange(value.z);
}

} // namespace oxygen::physics
