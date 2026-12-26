//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

#include <Oxygen/Core/Types/Atmosphere.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/Background.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Environment/SkySphere.h>
#include <Oxygen/Scene/Environment/VolumetricClouds.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/Internal/SettingsRules.h>

// The ranges are those that the schema of a scene descriptor has, so that every
// scene that was cooked gets its environment.

namespace oxygen::scene::environment {

using internal::CheckRules;
using internal::kFinite;
using internal::kNotNegative;
using internal::kPositive;
using internal::kUnit;

auto ValidateSettings(const BackgroundSettings& settings)
  -> std::optional<EditError>
{
  return CheckRules({
    { "color_rgb", settings.color_rgb, kUnit },
  });
}

auto ValidateSettings(const FogSettings& settings) -> std::optional<EditError>
{
  return CheckRules({
    {
      "extinction_sigma_t_per_m",
      settings.extinction_sigma_t_per_m,
      kNotNegative,
    },
    { "height_falloff_per_m", settings.height_falloff_per_m, kFinite },
    { "height_offset_m", settings.height_offset_m, kFinite },
    { "start_distance_m", settings.start_distance_m, kNotNegative },
    { "second_fog_density", settings.second_fog_density, kNotNegative },
    {
      "second_fog_height_falloff",
      settings.second_fog_height_falloff,
      kFinite,
    },
    { "second_fog_height_offset", settings.second_fog_height_offset, kFinite },
    { "max_opacity", settings.max_opacity, kNotNegative },
    {
      "single_scattering_albedo_rgb",
      settings.single_scattering_albedo_rgb,
      kFinite,
    },
    {
      "fog_inscattering_luminance",
      settings.fog_inscattering_luminance,
      kFinite,
    },
    {
      "sky_atmosphere_ambient_contribution_color_scale",
      settings.sky_atmosphere_ambient_contribution_color_scale,
      kFinite,
    },
    {
      "inscattering_color_cubemap_angle",
      settings.inscattering_color_cubemap_angle,
      kFinite,
    },
    {
      "inscattering_texture_tint",
      settings.inscattering_texture_tint,
      kFinite,
    },
    {
      "fully_directional_inscattering_color_distance",
      settings.fully_directional_inscattering_color_distance,
      kNotNegative,
    },
    {
      "non_directional_inscattering_color_distance",
      settings.non_directional_inscattering_color_distance,
      kNotNegative,
    },
    {
      "directional_inscattering_luminance",
      settings.directional_inscattering_luminance,
      kFinite,
    },
    {
      "directional_inscattering_exponent",
      settings.directional_inscattering_exponent,
      kFinite,
    },
    {
      "directional_inscattering_start_distance",
      settings.directional_inscattering_start_distance,
      kNotNegative,
    },
    { "end_distance_m", settings.end_distance_m, kNotNegative },
    { "fog_cutoff_distance_m", settings.fog_cutoff_distance_m, kNotNegative },
    { "anisotropy_g", settings.anisotropy_g, kFinite },
    {
      "volumetric_fog_scattering_distribution",
      settings.volumetric_fog_scattering_distribution,
      kFinite,
    },
    { "volumetric_fog_albedo", settings.volumetric_fog_albedo, kFinite },
    { "volumetric_fog_emissive", settings.volumetric_fog_emissive, kFinite },
    {
      "volumetric_fog_extinction_scale",
      settings.volumetric_fog_extinction_scale,
      kNotNegative,
    },
    {
      "volumetric_fog_distance",
      settings.volumetric_fog_distance,
      kNotNegative,
    },
    {
      "volumetric_fog_start_distance",
      settings.volumetric_fog_start_distance,
      kNotNegative,
    },
    {
      "volumetric_fog_near_fade_in_distance",
      settings.volumetric_fog_near_fade_in_distance,
      kNotNegative,
    },
    {
      "volumetric_fog_static_lighting_scattering_intensity",
      settings.volumetric_fog_static_lighting_scattering_intensity,
      kNotNegative,
    },
  });
}

auto ValidateSettings(const PostProcessVolumeSettings& settings)
  -> std::optional<EditError>
{
  // Only the renderer knows the camera of a view.
  if (const auto resolved = ResolveExposureSettings(settings.exposure);
    !resolved && resolved.error() != ExposureSettingsError::kMissingCameraEv) {
    return EditError {
      .field = "exposure",
      .message = std::string(to_string(resolved.error())),
    };
  }
  constexpr auto kGamma
    = internal::FloatRange { .min = engine::kMinDisplayGamma };
  return CheckRules({
    { "tone_mapper", settings.tone_mapper <= engine::ToneMapper::kReinhard },
    { "bloom_intensity", settings.bloom_intensity, kNotNegative },
    { "bloom_threshold", settings.bloom_threshold, kNotNegative },
    { "saturation", settings.saturation, kNotNegative },
    { "contrast", settings.contrast, kNotNegative },
    { "vignette_intensity", settings.vignette_intensity, kUnit },
    { "display_gamma", settings.display_gamma, kGamma },
  });
}

namespace {
  auto IsFinite(const engine::atmos::DensityProfile& profile) -> bool
  {
    return std::ranges::all_of(profile.layers, [](const auto& layer) -> bool {
      return std::isfinite(layer.width_m) && std::isfinite(layer.exp_term)
        && std::isfinite(layer.linear_term)
        && std::isfinite(layer.constant_term);
    });
  }
} // namespace

auto ValidateSettings(const SkyAtmosphereSettings& settings)
  -> std::optional<EditError>
{
  return CheckRules({
    {
      "transform_mode",
      settings.transform_mode
        <= SkyAtmosphereTransformMode::kPlanetCenterAtComponentTransform,
    },
    { "planet_radius_m", settings.planet_radius_m, kPositive },
    { "atmosphere_height_m", settings.atmosphere_height_m, kPositive },
    {
      "planet_anchor_position_ws",
      settings.planet_anchor_position_ws,
      kFinite,
    },
    { "ground_albedo_rgb", settings.ground_albedo_rgb, kFinite },
    { "rayleigh_scattering_rgb", settings.rayleigh_scattering_rgb, kFinite },
    { "rayleigh_scale_height_m", settings.rayleigh_scale_height_m, kPositive },
    { "mie_scattering_rgb", settings.mie_scattering_rgb, kFinite },
    { "mie_absorption_rgb", settings.mie_absorption_rgb, kFinite },
    { "mie_scale_height_m", settings.mie_scale_height_m, kPositive },
    { "mie_anisotropy", settings.mie_anisotropy, kFinite },
    { "ozone_absorption_rgb", settings.ozone_absorption_rgb, kFinite },
    { "ozone_density", IsFinite(settings.ozone_density) },
    { "multi_scattering_factor", settings.multi_scattering_factor, kFinite },
    { "sky_luminance_factor_rgb", settings.sky_luminance_factor_rgb, kFinite },
    {
      "sky_and_aerial_perspective_luminance_factor_rgb",
      settings.sky_and_aerial_perspective_luminance_factor_rgb,
      kFinite,
    },
    {
      "aerial_perspective_distance_scale",
      settings.aerial_perspective_distance_scale,
      kFinite,
    },
    {
      "aerial_perspective_start_depth_m",
      settings.aerial_perspective_start_depth_m,
      kNotNegative,
    },
    {
      "aerial_scattering_strength",
      settings.aerial_scattering_strength,
      kFinite,
    },
    { "height_fog_contribution", settings.height_fog_contribution, kFinite },
    {
      "trace_sample_count_scale",
      settings.trace_sample_count_scale,
      kPositive,
    },
    {
      "transmittance_min_light_elevation_deg",
      settings.transmittance_min_light_elevation_deg,
      kFinite,
    },
  });
}

auto ValidateSettings(const SkyLightSettings& settings)
  -> std::optional<EditError>
{
  return CheckRules({
    { "source", settings.source <= SkyLightSource::kSpecifiedCubemap },
    { "illuminance_lux", settings.illuminance_lux, kNotNegative },
    { "intensity_mul", settings.intensity_mul, kNotNegative },
    { "tint_rgb", settings.tint_rgb, kFinite },
    { "diffuse_intensity", settings.diffuse_intensity, kNotNegative },
    { "specular_intensity", settings.specular_intensity, kNotNegative },
    {
      "source_cubemap_angle_radians",
      settings.source_cubemap_angle_radians,
      kFinite,
    },
    { "lower_hemisphere_color", settings.lower_hemisphere_color, kFinite },
    {
      "lower_hemisphere_blend_alpha",
      settings.lower_hemisphere_blend_alpha,
      kUnit,
    },
    {
      "volumetric_scattering_intensity",
      settings.volumetric_scattering_intensity,
      kNotNegative,
    },
  });
}

auto ValidateSettings(const SkySphereSettings& settings)
  -> std::optional<EditError>
{
  return CheckRules({
    { "source", settings.source <= SkySphereSource::kSolidColor },
    { "illuminance_lux", settings.illuminance_lux, kNotNegative },
    { "solid_color_rgb", settings.solid_color_rgb, kFinite },
    { "intensity", settings.intensity, kNotNegative },
    { "rotation_radians", settings.rotation_radians, kFinite },
    { "tint_rgb", settings.tint_rgb, kFinite },
  });
}

auto ValidateSettings(const VolumetricCloudsSettings& settings)
  -> std::optional<EditError>
{
  return CheckRules({
    { "base_altitude_m", settings.base_altitude_m, kFinite },
    { "layer_thickness_m", settings.layer_thickness_m, kNotNegative },
    { "coverage", settings.coverage, kUnit },
    {
      "extinction_sigma_t_per_m",
      settings.extinction_sigma_t_per_m,
      kNotNegative,
    },
    {
      "single_scattering_albedo_rgb",
      settings.single_scattering_albedo_rgb,
      kFinite,
    },
    { "phase_g", settings.phase_g, kFinite },
    { "wind_dir_ws", settings.wind_dir_ws, kFinite },
    { "wind_speed_mps", settings.wind_speed_mps, kFinite },
    { "shadow_strength", settings.shadow_strength, kUnit },
  });
}

} // namespace oxygen::scene::environment
