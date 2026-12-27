//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <numbers>

#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::shadows::internal {

//! Ordinary spots use a projected shadow; hemispheres require six-face
//! coverage.
[[nodiscard]] inline auto UsesCubeLocalShadow(const LocalLight& light) -> bool
{
  return light.kind == LocalLightKind::kPoint
    || light.outer_cone_half_angle_radians == std::numbers::pi_v<float> / 2.0F;
}

//! How the six sides of a cube around a light are drawn and read, for a map of
//! this resolution.
OXGN_VRTX_NDAPI auto PreparePointProjection(
  const LocalLight& light, std::uint32_t resolution) -> CubeLocalShadowRecord;

//! How the one side that a spot light shines on is drawn and read, for a map of
//! this resolution.
OXGN_VRTX_NDAPI auto PrepareSpotProjection(const LocalLight& light,
  std::uint32_t resolution) -> ProjectedLocalShadowRecord;

} // namespace oxygen::vortex::shadows::internal
