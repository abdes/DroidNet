//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "pch.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <Commands/EditRefusal.h>
#include <Commands/SetEnvironmentCommand.h>

#include <Oxygen/Core/Types/Atmosphere.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/Background.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Environment/SkySphere.h>
#include <Oxygen/Scene/Scene.h>

namespace {

namespace env = oxygen::scene::environment;

//! Refuses settings that the scene would refuse, before anything is changed.
template <typename Settings> auto Require(const Settings& settings) -> void
{
  if (const auto error = ValidateSettings(settings)) {
    oxygen::interop::module::ThrowRefused(*error);
  }
}

auto MapExposureMode(const int value) -> oxygen::engine::ExposureMode
{
  switch (value) {
  case 0: return oxygen::engine::ExposureMode::kManual;
  case 1: return oxygen::engine::ExposureMode::kManualCamera;
  case 2: return oxygen::engine::ExposureMode::kAuto;
  default: throw std::invalid_argument("Unknown exposure mode");
  }
}

auto MapMeteringMode(const int value) -> oxygen::engine::MeteringMode
{
  switch (value) {
  case 1: return oxygen::engine::MeteringMode::kCenterWeighted;
  case 2: return oxygen::engine::MeteringMode::kSpot;
  case 0: return oxygen::engine::MeteringMode::kAverage;
  default: throw std::invalid_argument("Unknown exposure metering mode");
  }
}

auto MapToneMapper(const int value) -> oxygen::engine::ToneMapper
{
  switch (value) {
  case 0: return oxygen::engine::ToneMapper::kNone;
  case 2: return oxygen::engine::ToneMapper::kFilmic;
  case 3: return oxygen::engine::ToneMapper::kReinhard;
  case 1: return oxygen::engine::ToneMapper::kAcesFitted;
  default: throw std::invalid_argument("Unknown tone mapper");
  }
}

// Each of these writes what the editor has over the settings that the scene has
// now. The rest stays.

auto Write(const oxygen::interop::module::SkyAtmosphereParams& params,
  env::SkyAtmosphereSettings& settings) -> void
{
  namespace atmos = oxygen::engine::atmos;

  settings.enabled = params.enabled;
  settings.transform_mode = env::SkyAtmosphereTransformMode::kPlanetTopAtAbsoluteWorldOrigin;
  settings.render_in_main_pass = true;
  settings.planet_radius_m = params.planet_radius_m;
  settings.atmosphere_height_m = params.atmosphere_height_m;
  settings.ground_albedo_rgb = params.ground_albedo_rgb;
  settings.rayleigh_scattering_rgb = atmos::kDefaultRayleighScatteringRgb;
  settings.rayleigh_scale_height_m = params.rayleigh_scale_height_m;
  settings.mie_scattering_rgb = atmos::kDefaultMieScatteringRgb;
  settings.mie_absorption_rgb = atmos::kDefaultMieAbsorptionRgb;
  settings.mie_scale_height_m = params.mie_scale_height_m;
  settings.mie_anisotropy = params.mie_anisotropy;
  settings.ozone_absorption_rgb = atmos::kDefaultOzoneAbsorptionRgb;
  settings.ozone_density = atmos::kDefaultOzoneDensityProfile;
  settings.multi_scattering_factor = 1.0F;
  settings.sky_luminance_factor_rgb = params.sky_luminance_factor_rgb;
  settings.sky_and_aerial_perspective_luminance_factor_rgb = params.sky_luminance_factor_rgb;
  settings.sun_disk_enabled = params.sun_disk_enabled;
  settings.aerial_perspective_distance_scale = params.aerial_perspective_distance_scale;
  settings.aerial_scattering_strength = params.aerial_scattering_strength;
  settings.aerial_perspective_start_depth_m = params.aerial_perspective_start_depth_m;
  settings.height_fog_contribution = params.height_fog_contribution;
  settings.trace_sample_count_scale = 1.0F;
  settings.transmittance_min_light_elevation_deg = -90.0F;
  settings.holdout = false;
}

auto Write(const oxygen::interop::module::SkySphereParams& authored,
  env::SkySphereSettings& settings) -> void
{
  settings.enabled = authored.enabled;
  settings.source = static_cast<env::SkySphereSource>(authored.source);
  settings.solid_color_rgb = authored.solid_color_rgb;
  settings.illuminance_lux = authored.illuminance_lux;
  settings.intensity = authored.intensity;
  settings.rotation_radians = authored.rotation_radians;
  settings.tint_rgb = authored.tint_rgb;
}

auto Write(const oxygen::interop::module::SkyLightParams& authored,
  env::SkyLightSettings& settings) -> void
{
  settings.enabled = authored.enabled;
  settings.source = static_cast<env::SkyLightSource>(authored.source);
  settings.illuminance_lux = authored.illuminance_lux;
  settings.intensity_mul = authored.intensity;
  settings.tint_rgb = authored.tint_rgb;
  settings.diffuse_intensity = authored.diffuse_intensity;
  settings.specular_intensity = authored.specular_intensity;
  settings.source_cubemap_angle_radians = authored.cubemap_angle_radians;
  settings.lower_hemisphere_color = authored.lower_hemisphere_color;
  settings.lower_hemisphere_is_solid_color = authored.lower_hemisphere_is_solid_color;
  settings.lower_hemisphere_blend_alpha = authored.lower_hemisphere_blend_alpha;
  settings.volumetric_scattering_intensity = authored.volumetric_scattering_intensity;
  settings.affect_reflections = authored.affect_reflections;
}

auto Write(const oxygen::interop::module::FogParams& params, env::FogSettings& settings)
  -> void
{
  settings.enabled = params.enabled;
  settings.enable_height_fog = params.height_fog_enabled;
  settings.extinction_sigma_t_per_m = params.density;
  settings.height_falloff_per_m = params.height_falloff;
  settings.height_offset_m = params.height_offset_meters;
  settings.max_opacity = params.max_opacity;
  settings.fog_inscattering_luminance = params.inscattering_luminance_rgb;
  settings.sky_atmosphere_ambient_contribution_color_scale = params.sky_ambient_scale_rgb;
  settings.second_fog_density = params.second_density;
  settings.second_fog_height_falloff = params.second_height_falloff;
  settings.second_fog_height_offset = params.second_height_offset_meters;
  settings.start_distance_m = params.start_distance_meters;
  settings.end_distance_m = params.end_distance_meters;
  settings.fog_cutoff_distance_m = params.cutoff_distance_meters;
  settings.directional_inscattering_luminance = params.directional_inscattering_luminance_rgb;
  settings.directional_inscattering_exponent = params.directional_inscattering_exponent;
  settings.directional_inscattering_start_distance = params.directional_inscattering_start_distance_meters;
  settings.enable_volumetric_fog = params.volumetric_fog_enabled;
  settings.volumetric_fog_scattering_distribution = params.volumetric_scattering_distribution;
  settings.volumetric_fog_albedo = params.volumetric_albedo_rgb;
  settings.volumetric_fog_emissive = params.volumetric_emissive_rgb;
  settings.volumetric_fog_extinction_scale = params.volumetric_extinction_scale;
  settings.volumetric_fog_distance = params.volumetric_distance_meters;
  settings.volumetric_fog_start_distance = params.volumetric_start_distance_meters;
  settings.volumetric_fog_near_fade_in_distance = params.volumetric_near_fade_in_distance_meters;
  settings.volumetric_fog_static_lighting_scattering_intensity = params.volumetric_static_lighting_scattering_intensity;
  settings.override_light_colors_with_fog_inscattering_colors = params.override_light_colors_with_fog_inscattering;
  settings.render_in_main_pass = params.render_in_main_pass;
  settings.holdout = params.holdout;
  settings.visible_in_reflection_captures = params.visible_in_reflection_captures;
  settings.visible_in_real_time_sky_captures = params.visible_in_real_time_sky_captures;
}

auto Write(const oxygen::interop::module::PostProcessParams& params,
  env::PostProcessVolumeSettings& settings) -> void
{
  settings.exposure = {
    .enabled = params.exposure_enabled,
    .mode = MapExposureMode(params.exposure_mode),
    .manual_ev = params.manual_exposure_ev,
    .compensation_ev = params.exposure_compensation_ev,
    .key = params.exposure_key,
    .min_ev = params.auto_exposure_min_ev,
    .max_ev = params.auto_exposure_max_ev,
    .speed_up = params.auto_exposure_speed_up,
    .speed_down = params.auto_exposure_speed_down,
    .metering_mode = MapMeteringMode(params.auto_exposure_metering_mode),
    .low_percentile = params.auto_exposure_low_percentile,
    .high_percentile = params.auto_exposure_high_percentile,
    .min_log_luminance = params.auto_exposure_min_log_luminance,
    .log_luminance_range = params.auto_exposure_log_luminance_range,
    .target_luminance = params.auto_exposure_target_luminance,
    .spot_meter_radius = params.auto_exposure_spot_meter_radius,
    .black_influence = params.auto_exposure_black_influence,
    .transition_distance = params.auto_exposure_transition_distance_ev,
    .compensation_curve = params.auto_exposure_compensation_curve,
  };
  settings.tone_mapper = MapToneMapper(params.tone_mapper);
  settings.bloom_intensity = params.bloom_intensity;
  settings.bloom_threshold = params.bloom_threshold;
  settings.saturation = params.saturation;
  settings.contrast = params.contrast;
  settings.vignette_intensity = params.vignette_intensity;
  settings.display_gamma = params.display_gamma;
}

//! What a system is to have after the edit. Throws when it is not valid.
template <typename Interface, typename Params>
auto Edited(const Interface& system, const Params& params) ->
  typename Interface::Settings
{
  auto settings
    = system.GetSettings().value_or(typename Interface::Settings {});
  Write(params, settings);
  Require(settings);
  return settings;
}

template <typename Interface, typename Settings>
auto ReplaceSystem(Interface system, const Settings& settings) -> void
{
  auto error = oxygen::scene::EditError {};
  if (!system.Replace(settings, &error)) {
    oxygen::interop::module::ThrowRefused(error);
  }
}

//! The schema of a scene has no lower bound for these colors, the editor has.
auto RequireNoNegativeColors(const oxygen::interop::module::SkyParams& sky) -> void
{
  for (const auto& rgb : {
         sky.sky_sphere.solid_color_rgb,
         sky.sky_sphere.tint_rgb,
         sky.sky_light.tint_rgb,
         sky.sky_light.lower_hemisphere_color,
       }) {
    if (rgb.x < 0.0F || rgb.y < 0.0F || rgb.z < 0.0F) {
      throw std::invalid_argument("Colors of the sky must not be negative");
    }
  }
}

} // namespace

namespace oxygen::interop::module {

  void SetEnvironmentCommand::Execute(CommandContext& context)
  {
    if (!context.Scene) {
      return;
    }

    // All is checked before the first system changes, and before textures load.
    RequireNoNegativeColors(sky_);
    auto& edited = *context.Scene;
    const auto background = env::BackgroundSettings {
      .enabled = sky_.background.enabled,
      .color_rgb = sky_.background.color_rgb,
    };
    Require(background);
    auto apply = [background, enabled = atmosphere_.enabled,
                   atmosphere = Edited(edited.GetSkyAtmosphere(), atmosphere_),
                   sphere = Edited(edited.GetSkySphere(), sky_.sky_sphere),
                   light = Edited(edited.GetSkyLight(), sky_.sky_light),
                   post = Edited(edited.GetPostProcessVolume(), post_process_),
                   fog = Edited(edited.GetFog(), fog_)](scene::Scene& scene,
                   const EnvironmentTextureKeys& textures) mutable {
      const auto texture = [&](const EnvironmentTextureSlot slot) {
        return textures.at(static_cast<std::size_t>(slot));
      };
      sphere.cubemap_resource
        = texture(EnvironmentTextureSlot::kSkySphereCubemap);
      light.cubemap_resource
        = texture(EnvironmentTextureSlot::kSkyLightCubemap);
      post.exposure.metering_mask
        = texture(EnvironmentTextureSlot::kMeteringMask);

      // An atmosphere that is off keeps its values, and is not made for that.
      if (enabled) {
        ReplaceSystem(scene.GetSkyAtmosphere(), atmosphere);
      } else if (scene.GetSkyAtmosphere().GetSettings()) {
        scene.GetSkyAtmosphere().SetEnabled(false);
      }
      ReplaceSystem(scene.GetSkySphere(), sphere);
      ReplaceSystem(scene.GetSkyLight(), light);
      ReplaceSystem(scene.GetBackground(), background);
      ReplaceSystem(scene.GetPostProcessVolume(), post);
      ReplaceSystem(scene.GetFog(), fog);
      scene.Update();
    };
    auto sources = EnvironmentTextureSources {};
    sources.at(static_cast<std::size_t>(EnvironmentTextureSlot::kMeteringMask))
      = { .virtual_path = post_process_.auto_exposure_metering_mask };
    sources.at(
      static_cast<std::size_t>(EnvironmentTextureSlot::kSkySphereCubemap))
      = { .virtual_path = sky_.sky_sphere.cubemap.virtual_path };
    sources.at(static_cast<std::size_t>(EnvironmentTextureSlot::kSkyLightCubemap))
      = { .virtual_path = sky_.sky_light.cubemap.virtual_path };
    if (context.AssetRequests) {
      context.AssetRequests->SetEnvironmentTextures(*context.Scene,
        std::move(sources), std::move(apply), std::move(failure_callback_),
        std::move(success_callback_));
    } else if (std::ranges::any_of(sources,
                 [](const auto& source) { return source.virtual_path.has_value(); })) {
      throw std::logic_error(
        "Environment textures require scene asset request state");
    } else {
      apply(*context.Scene, {});
    }
  }

} // namespace oxygen::interop::module
