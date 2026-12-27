//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <numbers>

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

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

//! Sides of a shadow map, one bit for each. A spot has only the first one.
using ShadowSides = std::bitset<kCubeLocalShadowFaceCount>;

//! All that a map with six sides, or with one, has.
[[nodiscard]] constexpr auto AllSides(const bool is_cube) -> ShadowSides
{
  return is_cube ? ~ShadowSides {} : ShadowSides { 1U };
}

//! The sides on which something in the sphere can be seen from the light.
/*!
 \param sphere It is in the range of the light. It is on all sides when nobody
 knows how large it is.
*/
OXGN_VRTX_NDAPI auto FindTouchedSides(
  const LocalLight& light, const glm::vec4& sphere) -> ShadowSides;

//! Whether maps of the two have the same depths in them.
OXGN_VRTX_NDAPI auto HasSameShadowDepth(
  const LocalLight& left, const LocalLight& right) -> bool;

//! Whether maps of the two have the same depths, and are also read in the same
//! way.
OXGN_VRTX_NDAPI auto HasSameShadow(
  const LocalLight& left, const LocalLight& right) -> bool;

//! How the depths of a map are drawn.
struct LocalShadowDepth {
  std::uint32_t resolution { 0U };
  bool is_cube { false };
  //! One for each side that there is.
  std::array<glm::mat4, kCubeLocalShadowFaceCount> matrices {};
  glm::vec4 bias { 0.0F };
  glm::vec4 direction { 0.0F };
  glm::vec4 position_and_inverse_range { 0.0F };
};

OXGN_VRTX_NDAPI auto DescribeShadowDepth(
  const LocalLight& light, std::uint32_t resolution) -> LocalShadowDepth;

//! How the six sides of a cube around a light are drawn and read, for a map of
//! this resolution.
OXGN_VRTX_NDAPI auto PreparePointProjection(
  const LocalLight& light, std::uint32_t resolution) -> CubeLocalShadowRecord;

//! How the one side that a spot light shines on is drawn and read, for a map of
//! this resolution.
OXGN_VRTX_NDAPI auto PrepareSpotProjection(const LocalLight& light,
  std::uint32_t resolution) -> ProjectedLocalShadowRecord;

} // namespace oxygen::vortex::shadows::internal
