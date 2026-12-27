//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/Background.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h> // IWYU pragma: keep
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Environment/SkySphere.h>
#include <Oxygen/Scene/Environment/VolumetricClouds.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/SceneInstantiation/EnvironmentHydration.h>

namespace oxygen::instantiation {

namespace {
  namespace env = scene::environment;
  namespace world = data::pak::world;

  //! The record, when it is present and enabled.
  template <typename Record>
  auto Enabled(const std::optional<Record>& record)
    -> observer_ptr<const Record>
  {
    return record.has_value() && record->enabled != 0U
      ? observer_ptr { &*record }
      : nullptr;
  }

  auto ToVec3(const float (&rgb)[3]) -> Vec3 // NOLINT(*-avoid-c-arrays)
  {
    return { rgb[0], rgb[1], rgb[2] };
  }

  auto SettingsOf(const world::BackgroundEnvironmentRecord& source)
    -> env::BackgroundSettings
  {
    return { .color_rgb = ToVec3(source.color_rgb) };
  }

  auto SettingsOf(const world::SkyAtmosphereEnvironmentRecord& source)
    -> env::SkyAtmosphereSettings
  {
    // The format has one height for the absorption, and the lighting has a
    // fixed profile with two layers. So the height is ignored, and the profile
    // stays the default one.
    return {
      .planet_radius_m = source.planet_radius_m,
      .atmosphere_height_m = source.atmosphere_height_m,
      .ground_albedo_rgb = ToVec3(source.ground_albedo_rgb),
      .rayleigh_scattering_rgb = ToVec3(source.rayleigh_scattering_rgb),
      .rayleigh_scale_height_m = source.rayleigh_scale_height_m,
      .mie_scattering_rgb = ToVec3(source.mie_scattering_rgb),
      .mie_absorption_rgb = ToVec3(source.mie_absorption_rgb),
      .mie_scale_height_m = source.mie_scale_height_m,
      .mie_anisotropy = source.mie_g,
      .ozone_absorption_rgb = ToVec3(source.absorption_rgb),
      .multi_scattering_factor = source.multi_scattering_factor,
      .sky_luminance_factor_rgb = ToVec3(source.sky_luminance_factor_rgb),
      .sky_and_aerial_perspective_luminance_factor_rgb
      = ToVec3(source.sky_and_aerial_perspective_luminance_factor_rgb),
      .sun_disk_enabled = source.sun_disk_enabled != 0U,
      .aerial_perspective_distance_scale
      = source.aerial_perspective_distance_scale,
      .aerial_perspective_start_depth_m
      = source.aerial_perspective_start_depth_m,
      .aerial_scattering_strength = source.aerial_scattering_strength,
      .height_fog_contribution = source.height_fog_contribution,
      .trace_sample_count_scale = source.trace_sample_count_scale,
      .transmittance_min_light_elevation_deg
      = source.transmittance_min_light_elevation_deg,
      .holdout = source.holdout != 0U,
      .render_in_main_pass = source.render_in_main_pass != 0U,
    };
  }

  auto SettingsOf(const world::SkySphereEnvironmentRecord& source,
    const content::ResourceKey cubemap) -> env::SkySphereSettings
  {
    const bool has_cubemap = source.source == world::SkySphereSource::kCubemap;
    if (has_cubemap && cubemap.get() == 0U) {
      LOG_F(WARNING, "SkySphere uses a cubemap source but binds no cubemap");
    }
    return {
      .source = static_cast<env::SkySphereSource>(source.source),
      .cubemap_resource = has_cubemap ? cubemap : content::ResourceKey {},
      .illuminance_lux = source.illuminance_lux,
      .solid_color_rgb = ToVec3(source.solid_color_rgb),
      .intensity = source.intensity,
      .rotation_radians = source.rotation_radians,
      .tint_rgb = ToVec3(source.tint_rgb),
    };
  }

  auto SettingsOf(const world::FogEnvironmentRecord& source,
    const content::ResourceKey cubemap) -> env::FogSettings
  {
    return {
      .enable_height_fog = source.enable_height_fog != 0U,
      .enable_volumetric_fog = source.enable_volumetric_fog != 0U,
      .extinction_sigma_t_per_m = source.extinction_sigma_t_per_m,
      .height_falloff_per_m = source.height_falloff_per_m,
      .height_offset_m = source.height_offset_m,
      .start_distance_m = source.start_distance_m,
      .second_fog_density = source.second_fog_density,
      .second_fog_height_falloff = source.second_fog_height_falloff,
      .second_fog_height_offset = source.second_fog_height_offset,
      .max_opacity = source.max_opacity,
      .single_scattering_albedo_rgb
      = ToVec3(source.single_scattering_albedo_rgb),
      .fog_inscattering_luminance = ToVec3(source.fog_inscattering_luminance),
      .sky_atmosphere_ambient_contribution_color_scale
      = ToVec3(source.sky_atmosphere_ambient_contribution_color_scale),
      .inscattering_color_cubemap_resource = cubemap,
      .inscattering_color_cubemap_angle
      = source.inscattering_color_cubemap_angle,
      .inscattering_texture_tint = ToVec3(source.inscattering_texture_tint),
      .fully_directional_inscattering_color_distance
      = source.fully_directional_inscattering_color_distance,
      .non_directional_inscattering_color_distance
      = source.non_directional_inscattering_color_distance,
      .directional_inscattering_luminance
      = ToVec3(source.directional_inscattering_luminance),
      .directional_inscattering_exponent
      = source.directional_inscattering_exponent,
      .directional_inscattering_start_distance
      = source.directional_inscattering_start_distance,
      .end_distance_m = source.end_distance_m,
      .fog_cutoff_distance_m = source.fog_cutoff_distance_m,
      .anisotropy_g = source.anisotropy_g,
      .volumetric_fog_scattering_distribution
      = source.volumetric_fog_scattering_distribution,
      .volumetric_fog_albedo = ToVec3(source.volumetric_fog_albedo),
      .volumetric_fog_emissive = ToVec3(source.volumetric_fog_emissive),
      .volumetric_fog_extinction_scale = source.volumetric_fog_extinction_scale,
      .volumetric_fog_distance = source.volumetric_fog_distance,
      .volumetric_fog_start_distance = source.volumetric_fog_start_distance,
      .volumetric_fog_near_fade_in_distance
      = source.volumetric_fog_near_fade_in_distance,
      .volumetric_fog_static_lighting_scattering_intensity
      = source.volumetric_fog_static_lighting_scattering_intensity,
      .override_light_colors_with_fog_inscattering_colors
      = source.override_light_colors_with_fog_inscattering_colors != 0U,
      .holdout = source.holdout != 0U,
      .render_in_main_pass = source.render_in_main_pass != 0U,
      .visible_in_reflection_captures
      = source.visible_in_reflection_captures != 0U,
      .visible_in_real_time_sky_captures
      = source.visible_in_real_time_sky_captures != 0U,
    };
  }

  auto SettingsOf(const world::SkyLightEnvironmentRecord& source,
    const content::ResourceKey cubemap) -> env::SkyLightSettings
  {
    if (source.source == world::SkyLightSource::kSpecifiedCubemap
      && cubemap.get() == 0U) {
      LOG_F(WARNING, "SkyLight uses a specified cubemap but binds no cubemap");
    }
    return {
      .source = static_cast<env::SkyLightSource>(source.source),
      .cubemap_resource = cubemap,
      .illuminance_lux = source.illuminance_lux,
      .intensity_mul = source.intensity,
      .tint_rgb = ToVec3(source.tint_rgb),
      .diffuse_intensity = source.diffuse_intensity,
      .specular_intensity = source.specular_intensity,
      .source_cubemap_angle_radians = source.source_cubemap_angle_radians,
      .lower_hemisphere_color = ToVec3(source.lower_hemisphere_color),
      .lower_hemisphere_is_solid_color
      = source.lower_hemisphere_is_solid_color != 0U,
      .lower_hemisphere_blend_alpha = source.lower_hemisphere_blend_alpha,
      .volumetric_scattering_intensity = source.volumetric_scattering_intensity,
      .affect_reflections = source.affect_reflections != 0U,
    };
  }

  auto SettingsOf(const world::VolumetricCloudsEnvironmentRecord& source)
    -> env::VolumetricCloudsSettings
  {
    return {
      .base_altitude_m = source.base_altitude_m,
      .layer_thickness_m = source.layer_thickness_m,
      .coverage = source.coverage,
      .extinction_sigma_t_per_m = source.extinction_sigma_t_per_m,
      .single_scattering_albedo_rgb
      = ToVec3(source.single_scattering_albedo_rgb),
      .phase_g = source.phase_g,
      .wind_dir_ws = ToVec3(source.wind_dir_ws),
      .wind_speed_mps = source.wind_speed_mps,
      .shadow_strength = source.shadow_strength,
    };
  }

  auto SettingsOf(const world::PostProcessVolumeEnvironmentRecord& source,
    const std::span<const world::ExposureCompensationKeyRecord> curve,
    const content::ResourceKey metering_mask) -> env::PostProcessVolumeSettings
  {
    auto exposure = scene::ExposureSettings {
      .enabled = source.exposure_enabled != 0U,
      .mode = source.exposure_mode,
      .manual_ev = source.manual_exposure_ev,
      .compensation_ev = source.exposure_compensation_ev,
      .key = source.exposure_key,
      .min_ev = source.auto_exposure_min_ev,
      .max_ev = source.auto_exposure_max_ev,
      .speed_up = source.auto_exposure_speed_up,
      .speed_down = source.auto_exposure_speed_down,
      .metering_mode = source.auto_exposure_metering_mode,
      .low_percentile = source.auto_exposure_low_percentile,
      .high_percentile = source.auto_exposure_high_percentile,
      .min_log_luminance = source.auto_exposure_min_log_luminance,
      .log_luminance_range = source.auto_exposure_log_luminance_range,
      .target_luminance = source.auto_exposure_target_luminance,
      .spot_meter_radius = source.auto_exposure_spot_meter_radius,
      .black_influence = source.auto_exposure_black_influence,
      .transition_distance = source.auto_exposure_transition_distance_ev,
      .metering_mask = metering_mask,
    };
    exposure.compensation_curve.reserve(curve.size());
    for (const auto& key : curve) {
      exposure.compensation_curve.push_back({
        .metered_ev = key.metered_ev,
        .compensation_ev = key.compensation_ev,
      });
    }
    return {
      .tone_mapper = source.tone_mapper,
      .exposure = std::move(exposure),
      .bloom_intensity = source.bloom_intensity,
      .bloom_threshold = source.bloom_threshold,
      .saturation = source.saturation,
      .contrast = source.contrast,
      .vignette_intensity = source.vignette_intensity,
      .display_gamma = source.display_gamma,
    };
  }

} // namespace

auto HydrateEnvironment(scene::Scene& target,
  const data::SceneAsset& source_asset, const EnvironmentTextureKeys& textures)
  -> std::vector<scene::EditError>
{
  const auto require_binding
    = [](const bool authored, const content::ResourceKey key,
        const char* message) -> void {
    if (authored != (key.get() != 0U)) {
      throw std::invalid_argument(message);
    }
  };
  const auto post_record = source_asset.TryGetPostProcessVolumeEnvironment();
  require_binding(post_record
      && post_record->auto_exposure_metering_mask != data::kNoResourceReference,
    textures.metering_mask,
    "Scene exposure mask requires a resolved source resource key");
  const auto fog_binding = source_asset.TryGetFogEnvironment();
  require_binding(fog_binding
      && fog_binding->inscattering_color_cubemap != data::kNoResourceReference,
    textures.fog_cubemap,
    "Scene fog cubemap requires a resolved source resource key");
  const auto sky_light_binding = source_asset.TryGetSkyLightEnvironment();
  require_binding(sky_light_binding
      && sky_light_binding->cubemap != data::kNoResourceReference,
    textures.sky_light_cubemap,
    "Scene sky light cubemap requires a resolved source resource key");
  const auto sky_sphere_binding = source_asset.TryGetSkySphereEnvironment();
  require_binding(sky_sphere_binding
      && sky_sphere_binding->cubemap != data::kNoResourceReference,
    textures.sky_sphere_cubemap,
    "Scene sky sphere cubemap requires a resolved source resource key");
  auto refusals = std::vector<scene::EditError> {};
  // Gives the scene the system of an enabled record, and otherwise none.
  const auto apply
    = [&](auto system, const auto record, const auto&... bindings) -> void {
    if (record == nullptr) {
      system.Detach();
      return;
    }
    auto refusal = scene::EditError {};
    if (!system.Replace(SettingsOf(*record, bindings...), &refusal)) {
      refusals.push_back(std::move(refusal));
    }
  };

  const auto background = source_asset.TryGetBackgroundEnvironment();
  const auto atmosphere = source_asset.TryGetSkyAtmosphereEnvironment();
  const auto clouds = source_asset.TryGetVolumetricCloudsEnvironment();
  const auto atmosphere_record = Enabled(atmosphere);
  auto sky_sphere_record = Enabled(sky_sphere_binding);
  if (atmosphere_record != nullptr && sky_sphere_record != nullptr) {
    LOG_F(WARNING,
      "Both SkyAtmosphere and SkySphere are enabled in the scene. They are "
      "mutually exclusive; SkyAtmosphere will be used.");
    sky_sphere_record = nullptr;
  }

  apply(target.GetBackground(), Enabled(background));
  apply(target.GetSkyAtmosphere(), atmosphere_record);
  apply(target.GetSkySphere(), sky_sphere_record, textures.sky_sphere_cubemap);
  apply(target.GetFog(), Enabled(fog_binding), textures.fog_cubemap);
  apply(target.GetSkyLight(), Enabled(sky_light_binding),
    textures.sky_light_cubemap);
  apply(target.GetVolumetricClouds(), Enabled(clouds));
  const auto post = Enabled(post_record);
  apply(target.GetPostProcessVolume(), post,
    source_asset.GetPostProcessCompensationCurve(), textures.metering_mask);
  if (post != nullptr) {
    LOG_F(INFO,
      "Scene exposure applied: asset={} mode={} mask={} curve_keys={}",
      data::to_string(source_asset.GetAssetKey()),
      engine::to_string(post->exposure_mode),
      post->auto_exposure_metering_mask.get(), post->curve_key_count);
  }
  return refusals;
}

auto HydrateEnvironment(scene::Scene& target, const data::SceneAsset& asset,
  content::IAssetLoader& loader) -> std::vector<scene::EditError>
{
  const auto resolve
    = [&loader, &asset](const data::ResourceReferenceIndex reference,
        const char* what) -> content::ResourceKey {
    if (reference == data::kNoResourceReference) {
      return {};
    }
    const auto key = loader.MakeTextureResourceKeyForAsset(asset, reference);
    if (!key) {
      throw std::runtime_error(std::string("Scene ") + what
        + " binding failed: scene=" + data::to_string(asset.GetAssetKey())
        + " texture_reference=" + std::to_string(reference.get()));
    }
    return *key;
  };
  auto textures = EnvironmentTextureKeys {};
  if (const auto post = asset.TryGetPostProcessVolumeEnvironment()) {
    textures.metering_mask
      = resolve(post->auto_exposure_metering_mask, "exposure mask");
  }
  if (const auto fog = asset.TryGetFogEnvironment()) {
    textures.fog_cubemap
      = resolve(fog->inscattering_color_cubemap, "fog cubemap");
  }
  if (const auto sky_light = asset.TryGetSkyLightEnvironment()) {
    textures.sky_light_cubemap
      = resolve(sky_light->cubemap, "sky light cubemap");
  }
  if (const auto sky_sphere = asset.TryGetSkySphereEnvironment()) {
    textures.sky_sphere_cubemap
      = resolve(sky_sphere->cubemap, "sky sphere cubemap");
  }
  return HydrateEnvironment(target, asset, textures);
}

} // namespace oxygen::instantiation
