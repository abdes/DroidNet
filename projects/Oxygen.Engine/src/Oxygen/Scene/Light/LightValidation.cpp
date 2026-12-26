//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <Oxygen/Core/Lighting/LightPhotometry.h>
#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/LightValidation.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>

namespace oxygen::scene {
namespace {

  namespace schema = data::schema;

  // Scene records carry the scene schema's wire values of these enums; the
  // runtime enumerators are the schema members, member for member.
  static_assert(schema::kShadowResolutionHintMembers.size() == 4U);
  static_assert(std::to_underlying(ShadowResolutionHint::kLow)
    == std::to_underlying(schema::ShadowResolutionHint::kLow));
  static_assert(std::to_underlying(ShadowResolutionHint::kMedium)
    == std::to_underlying(schema::ShadowResolutionHint::kMedium));
  static_assert(std::to_underlying(ShadowResolutionHint::kHigh)
    == std::to_underlying(schema::ShadowResolutionHint::kHigh));
  static_assert(std::to_underlying(ShadowResolutionHint::kUltra)
    == std::to_underlying(schema::ShadowResolutionHint::kUltra));

  static_assert(schema::kAtmosphereLightSlotMembers.size() == 3U);
  static_assert(std::to_underlying(AtmosphereLightSlot::kNone)
    == std::to_underlying(schema::AtmosphereLightSlot::kNone));
  static_assert(std::to_underlying(AtmosphereLightSlot::kPrimary)
    == std::to_underlying(schema::AtmosphereLightSlot::kPrimary));
  static_assert(std::to_underlying(AtmosphereLightSlot::kSecondary)
    == std::to_underlying(schema::AtmosphereLightSlot::kSecondary));

  static_assert(schema::kDirectionalCsmSplitModeMembers.size() == 2U);
  static_assert(std::to_underlying(DirectionalCsmSplitMode::kGenerated)
    == std::to_underlying(schema::DirectionalCsmSplitMode::kGenerated));
  static_assert(std::to_underlying(DirectionalCsmSplitMode::kManualDistances)
    == std::to_underlying(schema::DirectionalCsmSplitMode::kManualDistances));

  auto Reject(std::string_view field, std::string_view message)
    -> std::optional<EditError>
  {
    return EditError {
      .field = std::string(field),
      .message = std::string(message),
    };
  }

  auto Nonnegative(float value) -> bool
  {
    return std::isfinite(value) && value >= 0.0F;
  }

  auto ValidateCommon(const CommonLightProperties& common)
    -> std::optional<EditError>
  {
    if (!Nonnegative(common.color_rgb.x) || !Nonnegative(common.color_rgb.y)
      || !Nonnegative(common.color_rgb.z)) {
      return Reject(
        "color_rgb", "Color components must be finite and nonnegative");
    }
    if (!std::isfinite(common.exposure_compensation_ev)) {
      return Reject(
        "exposure_compensation_ev", "Exposure compensation must be finite");
    }
    if (common.mobility != LightMobility::kRealtime) {
      return Reject("mobility", "Only realtime light authoring is supported");
    }
    if (!Nonnegative(common.shadow.bias)) {
      return Reject(
        "shadow.bias", "Shadow bias must be finite and nonnegative");
    }
    if (!Nonnegative(common.shadow.normal_bias)) {
      return Reject(
        "shadow.normal_bias", "Normal bias must be finite and nonnegative");
    }
    if (common.shadow.resolution_hint > ShadowResolutionHint::kUltra) {
      return Reject("shadow.resolution_hint", "Unknown shadow resolution hint");
    }
    return {};
  }

  auto Modifiers(const CommonLightProperties& common)
    -> lighting::LightPhotometryModifiers
  {
    return {
      .color_rgb = common.color_rgb,
      .exposure_compensation_ev = common.exposure_compensation_ev,
    };
  }

  auto ValidateLocal(float range, float source_radius)
    -> std::optional<EditError>
  {
    if (!Nonnegative(range)) {
      return Reject("range", "Range must be finite and nonnegative");
    }
    const auto inverse = range == 0.0F ? 0.0 : 1.0 / static_cast<double>(range);
    if (inverse > std::numeric_limits<float>::max()
      || (inverse > 0.0 && inverse < std::numeric_limits<float>::min())) {
      return Reject(
        "range", "Inverse range is not representable by the renderer");
    }
    if (!Nonnegative(source_radius)
      || static_cast<double>(range) + source_radius
        > std::numeric_limits<float>::max()) {
      return Reject("source_radius",
        "Source radius must be finite, nonnegative and representable");
    }
    return {};
  }

  auto ValidateDirectional(const DirectionalLightSettings& light)
    -> std::optional<EditError>
  {
    if (const auto error = ValidateCommon(light.common)) {
      return error;
    }
    const auto rgb = lighting::ResolveDirectionalIlluminanceRgb(
      light.intensity_lux, Modifiers(light.common));
    if (!rgb) {
      return Reject("intensity_lux",
        "Resolved RGB illuminance must be finite, nonnegative and "
        "representable");
    }
    const auto diameter = light.angular_size_radians;
    if (!Nonnegative(diameter) || diameter > std::numbers::pi_v<float>) {
      return Reject(
        "angular_size_radians", "Angular diameter must be in [0, pi]");
    }
    if (light.atmosphere_light_slot > AtmosphereLightSlot::kSecondary) {
      return Reject("atmosphere_light_slot", "Unknown atmosphere light slot");
    }
    const auto scale = light.atmosphere_disk_luminance_scale;
    const auto sine = std::sin(static_cast<double>(diameter) * 0.5);
    const auto projected_solid_angle = std::numbers::pi * sine * sine;
    for (int channel = 0; channel < 3; ++channel) {
      if (!Nonnegative(scale[channel])) {
        return Reject("atmosphere_disk_luminance_scale_rgb",
          "Disk scale must be finite and nonnegative");
      }
      if (diameter == 0.0F) {
        continue;
      }
      const auto radiance = static_cast<double>((*rgb)[channel])
        * scale[channel] / projected_solid_angle;
      if (!std::isfinite(radiance)
        || radiance > std::numeric_limits<float>::max()
        || (radiance > 0.0 && radiance < std::numeric_limits<float>::min())) {
        return Reject("atmosphere_disk_luminance_scale_rgb",
          "Resolved disk radiance is not representable");
      }
    }
    const auto& csm = light.cascaded_shadows;
    if (csm.cascade_count == 0U || csm.cascade_count > kMaxShadowCascades) {
      return Reject("cascade_count", "Cascade count must be in [1, 4]");
    }
    if (!IsValidDirectionalCsmSplitMode(csm.split_mode)) {
      return Reject("split_mode", "Unknown cascade split mode");
    }
    if (!std::isfinite(csm.max_shadow_distance)
      || csm.max_shadow_distance <= 0.0F) {
      return Reject(
        "max_shadow_distance", "Shadow distance must be finite and positive");
    }
    float previous = 0.0F;
    for (std::size_t i = 0U; i < csm.cascade_distances.size(); ++i) {
      const auto distance = csm.cascade_distances[i];
      if (!std::isfinite(distance)
        || (i < csm.cascade_count && distance <= previous)) {
        return Reject("cascade_distances",
          "Distances must be finite; active splits must be positive and "
          "increasing");
      }
      previous = distance;
    }
    if (!std::isfinite(csm.distribution_exponent)
      || csm.distribution_exponent < 1.0F) {
      return Reject("distribution_exponent",
        "Distribution exponent must be finite and at least one");
    }
    if (!Nonnegative(csm.transition_fraction)
      || csm.transition_fraction > 1.0F) {
      return Reject(
        "transition_fraction", "Transition fraction must be in [0, 1]");
    }
    if (!Nonnegative(csm.distance_fadeout_fraction)
      || csm.distance_fadeout_fraction > 1.0F) {
      return Reject(
        "distance_fadeout_fraction", "Fadeout fraction must be in [0, 1]");
    }
    return {};
  }
} // namespace

auto ValidateLight(const DirectionalLightSettings& light)
  -> std::optional<EditError>
{
  return ValidateDirectional(light);
}

auto ValidateLight(const PointLightSettings& light) -> std::optional<EditError>
{
  if (auto error = ValidateCommon(light.common)) {
    return error;
  }
  if (auto error = ValidateLocal(light.range, light.source_radius)) {
    return error;
  }
  if (!lighting::ResolvePointIntensityRgb(
        light.luminous_flux_lm, Modifiers(light.common))) {
    return Reject("luminous_flux_lm",
      "Resolved RGB candela must be finite, nonnegative and representable");
  }
  return {};
}

auto ValidateLight(const SpotLightSettings& light) -> std::optional<EditError>
{
  if (auto error = ValidateCommon(light.common)) {
    return error;
  }
  if (auto error = ValidateLocal(light.range, light.source_radius)) {
    return error;
  }
  const auto cone = lighting::ResolveSpotConeProfile(
    light.inner_cone_angle_radians, light.outer_cone_angle_radians);
  if (!cone) {
    return Reject("cone_angles",
      "Cone pair must be ordered, within a hemisphere and representable");
  }
  if (!lighting::ResolveSpotIntensityRgb(
        light.luminous_flux_lm, *cone, Modifiers(light.common))) {
    return Reject("luminous_flux_lm",
      "Resolved RGB candela must be finite, nonnegative and representable");
  }
  return {};
}

} // namespace oxygen::scene
