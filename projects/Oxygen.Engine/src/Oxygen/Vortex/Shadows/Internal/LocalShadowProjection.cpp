//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ranges>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Core/Types/ViewHelpers.h>
#include <Oxygen/Vortex/Shadows/Internal/LightReach.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::shadows::internal {
namespace {

  // UE's point coefficient is relative to a one-unit projection near plane.
  // Scale by our metric near plane before publishing a clip-space bias.
  constexpr float kPointShadowDepthBiasScale = 0.02F;
  // Oxygen's retained linear-depth profile, not UE's projected-depth bias.
  constexpr float kSpotShadowDepthBiasScale = 3.0F;
  constexpr float kMinSpotRange = 0.1F;

  constexpr auto kPointFaceDirections = std::array {
    glm::vec3 { -1.0F, 0.0F, 0.0F },
    glm::vec3 { 1.0F, 0.0F, 0.0F },
    glm::vec3 { 0.0F, -1.0F, 0.0F },
    glm::vec3 { 0.0F, 1.0F, 0.0F },
    glm::vec3 { 0.0F, 0.0F, -1.0F },
    glm::vec3 { 0.0F, 0.0F, 1.0F },
  };

  constexpr auto kPointFaceUps = std::array {
    glm::vec3 { 0.0F, -1.0F, 0.0F },
    glm::vec3 { 0.0F, -1.0F, 0.0F },
    glm::vec3 { 0.0F, 0.0F, 1.0F },
    glm::vec3 { 0.0F, 0.0F, -1.0F },
    glm::vec3 { 0.0F, -1.0F, 0.0F },
    glm::vec3 { 0.0F, -1.0F, 0.0F },
  };

  //! Where the depth of the map begins. It ends at the range of the light.
  [[nodiscard]] auto NearPlaneOf(const LocalLight& light) -> float
  {
    constexpr auto kFarthest = 0.1F;
    constexpr auto kPartOfRange = 0.01F;
    return (std::min)(kFarthest, light.range * kPartOfRange);
  }

  //! What the author asked for, within limits. Zero when it makes no sense.
  [[nodiscard]] auto DepthBiasOf(const LocalLight& light) -> float
  {
    constexpr auto kMost = 10.0F;
    return std::isfinite(light.shadow_bias)
      ? std::clamp(light.shadow_bias, 0.0F, kMost)
      : 0.0F;
  }

  [[nodiscard]] auto InverseResolution(const std::uint32_t resolution) -> float
  {
    return resolution > 0U ? 1.0F / static_cast<float>(resolution) : 0.0F;
  }

  [[nodiscard]] auto ComputePointDepthBias(
    const LocalLight& light, const std::uint32_t resolution) -> float
  {
    const auto safe_resolution = (std::max)(resolution, 1U);
    return kPointShadowDepthBiasScale * NearPlaneOf(light) * 512.0F
      / static_cast<float>(safe_resolution) * 2.0F * DepthBiasOf(light);
  }

  [[nodiscard]] auto NormalizeOrFallback(
    const glm::vec3 direction, const glm::vec3 fallback) -> glm::vec3
  {
    const auto length_sq = glm::dot(direction, direction);
    return length_sq > 1.0e-8F ? direction / std::sqrt(length_sq) : fallback;
  }

  //! From the light in the direction that it shines.
  [[nodiscard]] auto BuildSpotViewMatrix(const LocalLight& light) -> glm::mat4
  {
    const auto forward
      = NormalizeOrFallback(light.direction, glm::vec3 { 0.0F, -1.0F, 0.0F });
    auto up = glm::vec3 { 0.0F, 1.0F, 0.0F };
    if (std::abs(glm::dot(up, forward)) > 0.98F) {
      up = glm::vec3 { 0.0F, 0.0F, 1.0F };
    }
    return glm::lookAtRH(light.position, light.position + forward, up);
  }

  [[nodiscard]] auto ComputeSpotDepthBias(
    const LocalLight& light, const std::uint32_t resolution) -> float
  {
    const auto safe_depth_span
      = (std::max)(light.range - NearPlaneOf(light), kMinSpotRange);
    const auto safe_resolution = (std::max)(resolution, 1U);
    const auto bias = kSpotShadowDepthBiasScale * 512.0F
      / (safe_depth_span * static_cast<float>(safe_resolution)) * 2.0F
      * DepthBiasOf(light);
    return std::clamp(bias, 0.0F, 0.1F);
  }

} // namespace

/*!
 What is seen on a side is a pyramid with its tip at the light. The sphere
 touches it when it touches the nearest of its four planes.
*/
auto FindTouchedSides(const LocalLight& light, const glm::vec4& sphere)
  -> ShadowSides
{
  const auto is_cube = UsesCubeLocalShadow(light);
  if (!HasKnownSize(sphere)) {
    return AllSides(is_cube);
  }
  const auto middle = glm::vec3 { sphere };
  const auto radius = WithMargin(sphere).w;
  // The sides of a cube are 90 degrees wide.
  constexpr auto kOfHalfSide = glm::one_over_root_two<float>();
  const auto half_angle = light.outer_cone_half_angle_radians;
  const auto sine = is_cube ? kOfHalfSide : std::sin(half_angle);
  const auto cosine = is_cube ? kOfHalfSide : std::cos(half_angle);
  const auto touches = [&](const float ahead, const glm::vec3 aside) -> bool {
    const auto farthest = (std::max)({
      std::abs(aside.x),
      std::abs(aside.y),
      std::abs(aside.z),
    });
    return (farthest * cosine) - (ahead * sine) <= radius;
  };

  auto touched = ShadowSides {};
  if (!is_cube) {
    const auto seen
      = glm::vec3 { BuildSpotViewMatrix(light) * glm::vec4 { middle, 1.0F } };
    // The view looks along its negative Z.
    touched.set(0U, touches(-seen.z, { seen.x, seen.y, 0.0F }));
    return touched;
  }
  const auto apart = middle - light.position;
  for (const auto& [side, direction] :
    std::views::enumerate(kPointFaceDirections)) {
    const auto ahead = glm::dot(apart, direction);
    touched.set(static_cast<std::size_t>(side),
      touches(ahead, apart - (ahead * direction)));
  }
  return touched;
}

auto HasSameShadowDepth(const LocalLight& left, const LocalLight& right) -> bool
{
  const auto is_cube = UsesCubeLocalShadow(left);
  if (is_cube != UsesCubeLocalShadow(right) || left.position != right.position
    || left.range != right.range) {
    return false;
  }
  // The sides of a cube always look the same way, and have no bias in them.
  return is_cube
    || (left.direction == right.direction
      && left.outer_cone_half_angle_radians
        == right.outer_cone_half_angle_radians
      && left.shadow_bias == right.shadow_bias);
}

auto HasSameShadow(const LocalLight& left, const LocalLight& right) -> bool
{
  return HasSameShadowDepth(left, right)
    && left.shadow_bias == right.shadow_bias
    && left.shadow_normal_bias == right.shadow_normal_bias;
}

auto DescribeShadowDepth(
  const LocalLight& light, const std::uint32_t resolution) -> LocalShadowDepth
{
  constexpr auto kSlopeBiasScale = 3.0F;
  auto depth = LocalShadowDepth {
    .resolution = resolution,
    .is_cube = UsesCubeLocalShadow(light),
    .position_and_inverse_range
    = glm::vec4 { light.position, 1.0F / light.range },
  };
  if (depth.is_cube) {
    depth.matrices
      = PreparePointProjection(light, resolution).face_light_view_projection;
  } else {
    const auto spot = PrepareSpotProjection(light, resolution);
    depth.matrices.front() = spot.light_view_projection;
    depth.bias = glm::vec4 {
      spot.depth_bias,
      spot.depth_bias * kSlopeBiasScale,
      1.0F,
      0.0F,
    };
    depth.direction = glm::vec4 {
      glm::vec3 { glm::row(spot.light_view_projection, 3) },
      0.0F,
    };
  }
  return depth;
}

auto PreparePointProjection(const LocalLight& light, std::uint32_t resolution)
  -> CubeLocalShadowRecord
{
  const auto range = light.range;
  const auto near_plane = NearPlaneOf(light);
  const auto projection = MakeReversedZPerspectiveProjectionRH_ZO(
    glm::half_pi<float>(), 1.0F, near_plane, range);
  const auto depth_bias = ComputePointDepthBias(light, resolution);
  const auto world_texel_size
    = (2.0F * range) / static_cast<float>((std::max)(resolution, 1U));

  auto point = CubeLocalShadowRecord {};
  // Native cube sampling uses receiver-to-light, so each physical face
  // looks along the negative cube axis. These RH bases preserve winding.
  for (std::size_t face_index = 0U; face_index < kPointFaceDirections.size();
    ++face_index) {
    const auto view = glm::lookAtRH(light.position,
      light.position + kPointFaceDirections[face_index],
      kPointFaceUps[face_index]);
    point.face_light_view_projection[face_index] = projection * view;
  }
  point.shadow_origin_ws = light.position;
  point.near_plane_m = near_plane;
  point.far_plane_m = range;
  point.normal_bias_m = (std::max)(light.shadow_normal_bias, 0.0F);
  point.depth_bias = depth_bias;
  point.world_texel_size = world_texel_size;
  point.inverse_resolution = glm::vec2 { InverseResolution(resolution) };
  return point;
}

auto PrepareSpotProjection(const LocalLight& light, std::uint32_t resolution)
  -> ProjectedLocalShadowRecord
{
  const auto range = light.range;
  const auto near_plane = NearPlaneOf(light);
  const auto outer_angle = light.outer_cone_half_angle_radians;
  const auto outer_cos = std::cos(outer_angle);
  const auto view = BuildSpotViewMatrix(light);
  const auto projection = MakeReversedZPerspectiveProjectionRH_ZO(
    2.0F * outer_angle, 1.0F, near_plane, range);
  const auto depth_bias = ComputeSpotDepthBias(light, resolution);
  const auto outer_sine
    = std::sqrt((std::max)(0.0F, 1.0F - (outer_cos * outer_cos)));
  const auto outer_tangent = outer_sine / outer_cos;
  const auto world_texel_size = (2.0F * range * outer_tangent)
    / static_cast<float>((std::max)(resolution, 1U));

  auto spot = ProjectedLocalShadowRecord {};
  spot.light_view_projection = projection * view;
  spot.shadow_origin_ws = light.position;
  spot.near_plane_m = near_plane;
  spot.far_plane_m = range;
  spot.normal_bias_m = (std::max)(light.shadow_normal_bias, 0.0F);
  spot.depth_bias = depth_bias;
  spot.world_texel_size = world_texel_size;
  spot.inverse_resolution = glm::vec2 { InverseResolution(resolution) };
  return spot;
}

} // namespace oxygen::vortex::shadows::internal
