//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstdint>

#include <Oxygen/Core/Constants.h>

namespace oxygen::scene {

class DirectionalLight;
class PointLight;
class SpotLight;

//! The kinds of light that a node can have.
template <typename T>
concept LightType = std::same_as<T, DirectionalLight>
  || std::same_as<T, PointLight> || std::same_as<T, SpotLight>;

//! Enumerates how a light participates in runtime vs baked lighting workflows.
// TODO(post-v0.1, EV01-LIGHT-BAKING): Mixed/Baked authoring requires bake
// products and their publication/runtime workflow; the enum alone does not
// provide one. Scope:
// ROADMAP.md#ev01-light-baking
enum class LightMobility : std::uint8_t {
  kRealtime,
  kMixed,
  kBaked,
};

//! Hint for renderer shadow map resolution selection.
enum class ShadowResolutionHint : std::uint8_t {
  kLow,
  kMedium,
  kHigh,
  kUltra,
};

inline constexpr float kDefaultShadowBias = 0.0F;
inline constexpr float kDefaultShadowNormalBias = 0.02F;

//! Common shadow tuning knobs shared by all light types.
struct ShadowSettings {
  //! Moves the depth of the shadow map away from the light, against stripes
  //! on lit surfaces. Too much detaches a shadow from its caster.
  float bias = kDefaultShadowBias;
  //! Moves the receiving point along its normal, in meters. Too much makes
  //! thin shadows disappear.
  float normal_bias = kDefaultShadowNormalBias;
  //! Whether small shadows where things touch are added from the depth of
  //! the picture.
  bool contact_shadows = false;
  //! How fine the shadow map should be. The renderer may use less.
  ShadowResolutionHint resolution_hint = ShadowResolutionHint::kMedium;

  auto operator==(const ShadowSettings&) const -> bool = default;
};

//! Authored properties shared by all light types.
/*!
  This structure contains the common parameters for all light types in the
  engine. Intensity values with explicit physical units are stored in specific
  light classes, not here:
  - DirectionalLight: intensity_lux (lm/m²)
  - PointLight/SpotLight: luminous_flux_lm (lm)

  @see DirectionalLight, PointLight, SpotLight
*/
struct CommonLightProperties {
  //! Whether the light shines at all. It keeps its other settings meanwhile.
  bool affects_world = true;
  //! Linear RGB, multiplied with the intensity.
  Vec3 color_rgb { 1.0F, 1.0F, 1.0F };
  // intensity REMOVED - now in specific light classes with physical units

  //! Whether the light can change while the game runs. Only realtime works.
  LightMobility mobility = LightMobility::kRealtime;
  //! Whether things that the light hits throw shadows.
  bool casts_shadows = false;
  //! How its shadows are made, when it casts any.
  ShadowSettings shadow {};

  //! Exposure compensation in stops (EV).
  //! Scale: logarithmic (base 2).
  //! Variation: +/- 1.0 reflects a doubling/halving of perceived intensity.
  float exposure_compensation_ev = 0.0F;

  auto operator==(const CommonLightProperties&) const -> bool = default;
};

inline constexpr std::uint32_t kMaxShadowCascades = 4U;
inline constexpr std::array<float, kMaxShadowCascades>
  kDefaultDirectionalCascadeDistances { 8.0F, 24.0F, 64.0F, 160.0F };
inline constexpr float kDefaultDirectionalMaxShadowDistance = 160.0F;
inline constexpr float kDefaultDirectionalDistributionExponent = 3.0F;
inline constexpr float kDefaultDirectionalTransitionFraction = 0.1F;
inline constexpr float kDefaultDirectionalDistanceFadeoutFraction = 0.1F;

enum class DirectionalCsmSplitMode : std::uint8_t {
  kGenerated = 0,
  kManualDistances = 1,
};

[[nodiscard]] inline auto IsValidDirectionalCsmSplitMode(
  const DirectionalCsmSplitMode split_mode) noexcept -> bool
{
  switch (split_mode) {
  case DirectionalCsmSplitMode::kGenerated:
  case DirectionalCsmSplitMode::kManualDistances:
    return true;
  default:
    return false;
  }
}

//! Cascaded shadow map (CSM) configuration for directional lights.
struct CascadedShadowSettings {
  //! Into how many parts the distance is split, from 1 to 4.
  std::uint32_t cascade_count = kMaxShadowCascades;
  //! Whether the parts are computed, or given by the cascade distances.
  DirectionalCsmSplitMode split_mode = DirectionalCsmSplitMode::kGenerated;
  //! How far from the camera there are shadows, in meters.
  float max_shadow_distance = kDefaultDirectionalMaxShadowDistance;
  //! Where each part ends, in meters from the camera, in rising order. Used
  //! with manual distances.
  std::array<float, kMaxShadowCascades> cascade_distances
    = kDefaultDirectionalCascadeDistances;
  //! How much more of the computed parts lies near the camera. 1 makes all
  //! parts equally long.
  float distribution_exponent = kDefaultDirectionalDistributionExponent;
  //! The share of each part in which it blends into the next, from 0 to 1.
  float transition_fraction = kDefaultDirectionalTransitionFraction;
  //! The share of the whole distance in which shadows fade out, from 0 to 1.
  float distance_fadeout_fraction = kDefaultDirectionalDistanceFadeoutFraction;

  auto operator==(const CascadedShadowSettings&) const -> bool = default;
};

[[nodiscard]] inline auto CanonicalizeCascadedShadowSettings(
  CascadedShadowSettings settings) noexcept -> CascadedShadowSettings
{
  settings.cascade_count
    = std::clamp(settings.cascade_count, 1U, kMaxShadowCascades);
  if (!IsValidDirectionalCsmSplitMode(settings.split_mode)) {
    settings.split_mode = DirectionalCsmSplitMode::kGenerated;
  }

  if (!std::isfinite(settings.max_shadow_distance)
    || settings.max_shadow_distance <= 0.0F) {
    settings.max_shadow_distance = kDefaultDirectionalMaxShadowDistance;
  }

  bool has_valid_distances = true;
  float previous_distance = 0.0F;
  for (std::uint32_t i = 0U; i < settings.cascade_count; ++i) {
    const float distance = settings.cascade_distances[i];
    if (!std::isfinite(distance) || distance <= previous_distance) {
      has_valid_distances = false;
      break;
    }
    previous_distance = distance;
  }
  if (!has_valid_distances) {
    settings.cascade_distances = kDefaultDirectionalCascadeDistances;
  }

  if (!std::isfinite(settings.distribution_exponent)
    || settings.distribution_exponent < 1.0F) {
    settings.distribution_exponent = kDefaultDirectionalDistributionExponent;
  }

  if (!std::isfinite(settings.transition_fraction)) {
    settings.transition_fraction = kDefaultDirectionalTransitionFraction;
  }
  settings.transition_fraction
    = std::clamp(settings.transition_fraction, 0.0F, 1.0F);

  if (!std::isfinite(settings.distance_fadeout_fraction)) {
    settings.distance_fadeout_fraction
      = kDefaultDirectionalDistanceFadeoutFraction;
  }
  settings.distance_fadeout_fraction
    = std::clamp(settings.distance_fadeout_fraction, 0.0F, 1.0F);

  return settings;
}

} // namespace oxygen::scene
