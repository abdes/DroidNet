//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <functional>
#include <optional>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/Atmosphere.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/Background.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Environment/SkySphere.h>
#include <Oxygen/Scene/Environment/VolumetricClouds.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SettingsInterface.h>

// How the environment of a scene is changed. There is one interface for each
// system, which `Scene` gives out, for example with `GetFog()`. It gives the
// system to the scene, exchanges it, changes it and takes it away.

namespace oxygen::scene {

template <EnvironmentSystemType T>
auto Scene::Read() const noexcept
  -> std::optional<std::reference_wrapper<const T>>
{
  const auto system = environment_->TryGetSystem<T>();
  return system != nullptr ? std::optional { std::cref(*system) }
                           : std::nullopt;
}

//! The background of a scene.
class BackgroundInterface final : public SettingsInterface<BackgroundInterface,
                                    Scene, environment::Background> {
public:
  explicit BackgroundInterface(Scene& scene) noexcept
    : SettingsInterface(scene)
  {
  }

  auto SetEnabled(const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::enabled, value, error);
  }
  auto SetColorRgb(const Vec3& value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::color_rgb, value, error);
  }
};

//! The fog of a scene.
/*!
 ```cpp
 auto fog = scene.GetFog();
 fog.Attach({ .enable_volumetric_fog = true });
 fog.SetExtinctionSigmaTPerMeter(0.02F);
 ```
*/
class FogInterface final
  : public SettingsInterface<FogInterface, Scene, environment::Fog> {
public:
  explicit FogInterface(Scene& scene) noexcept
    : SettingsInterface(scene)
  {
  }

  auto SetEnabled(const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::enabled, value, error);
  }
  auto SetEnableHeightFog(const bool value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::enable_height_fog, value, error);
  }
  auto SetEnableVolumetricFog(
    const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::enable_volumetric_fog, value, error);
  }
  auto SetExtinctionSigmaTPerMeter(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::extinction_sigma_t_per_m, value, error);
  }
  auto SetHeightFalloffPerMeter(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::height_falloff_per_m, value, error);
  }
  auto SetHeightOffsetMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::height_offset_m, value, error);
  }
  auto SetStartDistanceMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::start_distance_m, value, error);
  }
  auto SetSecondFogDensity(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::second_fog_density, value, error);
  }
  auto SetSecondFogHeightFalloff(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::second_fog_height_falloff, value, error);
  }
  auto SetSecondFogHeightOffset(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::second_fog_height_offset, value, error);
  }
  auto SetMaxOpacity(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::max_opacity, value, error);
  }
  auto SetSingleScatteringAlbedoRgb(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::single_scattering_albedo_rgb, value, error);
  }
  auto SetFogInscatteringLuminance(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::fog_inscattering_luminance, value, error);
  }
  auto SetSkyAtmosphereAmbientContributionColorScale(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      &Settings::sky_atmosphere_ambient_contribution_color_scale, value, error);
  }
  auto SetInscatteringColorCubemapResource(const content::ResourceKey& value,
    EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::inscattering_color_cubemap_resource, value, error);
  }
  auto SetInscatteringColorCubemapAngle(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::inscattering_color_cubemap_angle, value, error);
  }
  auto SetInscatteringTextureTint(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::inscattering_texture_tint, value, error);
  }
  auto SetFullyDirectionalInscatteringColorDistance(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      &Settings::fully_directional_inscattering_color_distance, value, error);
  }
  auto SetNonDirectionalInscatteringColorDistance(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      &Settings::non_directional_inscattering_color_distance, value, error);
  }
  auto SetDirectionalInscatteringLuminance(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::directional_inscattering_luminance, value, error);
  }
  auto SetDirectionalInscatteringExponent(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::directional_inscattering_exponent, value, error);
  }
  auto SetDirectionalInscatteringStartDistance(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      &Settings::directional_inscattering_start_distance, value, error);
  }
  auto SetEndDistanceMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::end_distance_m, value, error);
  }
  auto SetFogCutoffDistanceMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::fog_cutoff_distance_m, value, error);
  }
  auto SetAnisotropy(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::anisotropy_g, value, error);
  }
  auto SetVolumetricFogScatteringDistribution(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      &Settings::volumetric_fog_scattering_distribution, value, error);
  }
  auto SetVolumetricFogAlbedo(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::volumetric_fog_albedo, value, error);
  }
  auto SetVolumetricFogEmissive(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::volumetric_fog_emissive, value, error);
  }
  auto SetVolumetricFogExtinctionScale(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::volumetric_fog_extinction_scale, value, error);
  }
  auto SetVolumetricFogDistance(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::volumetric_fog_distance, value, error);
  }
  auto SetVolumetricFogStartDistance(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::volumetric_fog_start_distance, value, error);
  }
  auto SetVolumetricFogNearFadeInDistance(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      &Settings::volumetric_fog_near_fade_in_distance, value, error);
  }
  auto SetVolumetricFogStaticLightingScatteringIntensity(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      &Settings::volumetric_fog_static_lighting_scattering_intensity, value,
      error);
  }
  auto SetOverrideLightColorsWithFogInscatteringColors(
    const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::override_light_colors_with_fog_inscattering_colors,
      value, error);
  }
  auto SetHoldout(const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::holdout, value, error);
  }
  auto SetRenderInMainPass(
    const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::render_in_main_pass, value, error);
  }
  auto SetVisibleInReflectionCaptures(
    const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::visible_in_reflection_captures, value, error);
  }
  auto SetVisibleInRealTimeSkyCaptures(
    const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::visible_in_real_time_sky_captures, value, error);
  }

  //! Switches the height fog on, and the volumetric fog on or off.
  auto SetModel(const environment::FogModel model,
    EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      [model](Settings& to) -> void {
        to.enable_height_fog = true;
        to.enable_volumetric_fog = model == environment::FogModel::kVolumetric;
      },
      error);
  }
};

//! The post processing of a scene.
class PostProcessVolumeInterface final
  : public SettingsInterface<PostProcessVolumeInterface, Scene,
      environment::PostProcessVolume> {
public:
  explicit PostProcessVolumeInterface(Scene& scene) noexcept
    : SettingsInterface(scene)
  {
  }

  auto SetEnabled(const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::enabled, value, error);
  }
  auto SetToneMapper(
    const engine::ToneMapper value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::tone_mapper, value, error);
  }
  auto SetExposureSettings(
    const ExposureSettings& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::exposure, value, error);
  }
  auto SetBloomIntensity(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::bloom_intensity, value, error);
  }
  auto SetBloomThreshold(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::bloom_threshold, value, error);
  }
  auto SetSaturation(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::saturation, value, error);
  }
  auto SetContrast(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::contrast, value, error);
  }
  auto SetVignetteIntensity(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::vignette_intensity, value, error);
  }
  auto SetDisplayGamma(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::display_gamma, value, error);
  }
};

//! The atmosphere of a scene.
class SkyAtmosphereInterface final
  : public SettingsInterface<SkyAtmosphereInterface, Scene,
      environment::SkyAtmosphere> {
public:
  explicit SkyAtmosphereInterface(Scene& scene) noexcept
    : SettingsInterface(scene)
  {
  }

  auto SetEnabled(const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::enabled, value, error);
  }
  auto SetTransformMode(const environment::SkyAtmosphereTransformMode value,
    EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::transform_mode, value, error);
  }
  auto SetPlanetRadiusMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::planet_radius_m, value, error);
  }
  auto SetAtmosphereHeightMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::atmosphere_height_m, value, error);
  }
  auto SetPlanetAnchorWorldPosition(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::planet_anchor_position_ws, value, error);
  }
  auto SetGroundAlbedoRgb(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::ground_albedo_rgb, value, error);
  }
  auto SetRayleighScatteringRgb(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::rayleigh_scattering_rgb, value, error);
  }
  auto SetRayleighScaleHeightMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::rayleigh_scale_height_m, value, error);
  }
  auto SetMieScatteringRgb(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::mie_scattering_rgb, value, error);
  }
  auto SetMieAbsorptionRgb(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::mie_absorption_rgb, value, error);
  }
  auto SetMieScaleHeightMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::mie_scale_height_m, value, error);
  }
  auto SetMieAnisotropy(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::mie_anisotropy, value, error);
  }
  auto SetOzoneAbsorptionRgb(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::ozone_absorption_rgb, value, error);
  }
  auto SetOzoneDensityProfile(const engine::atmos::DensityProfile& value,
    EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::ozone_density, value, error);
  }
  auto SetMultiScatteringFactor(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::multi_scattering_factor, value, error);
  }
  auto SetSkyLuminanceFactorRgb(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::sky_luminance_factor_rgb, value, error);
  }
  auto SetSkyAndAerialPerspectiveLuminanceFactorRgb(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      &Settings::sky_and_aerial_perspective_luminance_factor_rgb, value, error);
  }
  auto SetSunDiskEnabled(const bool value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::sun_disk_enabled, value, error);
  }
  auto SetAerialPerspectiveDistanceScale(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::aerial_perspective_distance_scale, value, error);
  }
  auto SetAerialPerspectiveStartDepthMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::aerial_perspective_start_depth_m, value, error);
  }
  auto SetAerialScatteringStrength(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::aerial_scattering_strength, value, error);
  }
  auto SetHeightFogContribution(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::height_fog_contribution, value, error);
  }
  auto SetTraceSampleCountScale(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::trace_sample_count_scale, value, error);
  }
  auto SetTransmittanceMinLightElevationDeg(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(
      &Settings::transmittance_min_light_elevation_deg, value, error);
  }
  auto SetHoldout(const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::holdout, value, error);
  }
  auto SetRenderInMainPass(
    const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::render_in_main_pass, value, error);
  }
};

//! The sky light of a scene.
class SkyLightInterface final
  : public SettingsInterface<SkyLightInterface, Scene, environment::SkyLight> {
public:
  explicit SkyLightInterface(Scene& scene) noexcept
    : SettingsInterface(scene)
  {
  }

  auto SetEnabled(const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::enabled, value, error);
  }
  auto SetSource(const environment::SkyLightSource value,
    EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::source, value, error);
  }
  auto SetCubemapResource(const content::ResourceKey& value,
    EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::cubemap_resource, value, error);
  }
  auto SetIlluminanceLux(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::illuminance_lux, value, error);
  }
  auto SetIntensityMul(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::intensity_mul, value, error);
  }
  auto SetTintRgb(const Vec3& value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::tint_rgb, value, error);
  }
  auto SetDiffuseIntensity(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::diffuse_intensity, value, error);
  }
  auto SetSpecularIntensity(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::specular_intensity, value, error);
  }
  auto SetSourceCubemapAngleRadians(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::source_cubemap_angle_radians, value, error);
  }
  auto SetLowerHemisphereColor(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::lower_hemisphere_color, value, error);
  }
  auto SetLowerHemisphereIsSolidColor(
    const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::lower_hemisphere_is_solid_color, value, error);
  }
  auto SetLowerHemisphereBlendAlpha(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::lower_hemisphere_blend_alpha, value, error);
  }
  auto SetVolumetricScatteringIntensity(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::volumetric_scattering_intensity, value, error);
  }
  auto SetAffectReflections(
    const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::affect_reflections, value, error);
  }
};

//! The sky sphere of a scene.
class SkySphereInterface final : public SettingsInterface<SkySphereInterface,
                                   Scene, environment::SkySphere> {
public:
  explicit SkySphereInterface(Scene& scene) noexcept
    : SettingsInterface(scene)
  {
  }

  auto SetEnabled(const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::enabled, value, error);
  }
  auto SetSource(const environment::SkySphereSource value,
    EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::source, value, error);
  }
  auto SetCubemapResource(const content::ResourceKey& value,
    EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::cubemap_resource, value, error);
  }
  auto SetIlluminanceLux(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::illuminance_lux, value, error);
  }
  auto SetSolidColorRgb(const Vec3& value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::solid_color_rgb, value, error);
  }
  auto SetIntensity(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::intensity, value, error);
  }
  auto SetRotationRadians(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::rotation_radians, value, error);
  }
  auto SetTintRgb(const Vec3& value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::tint_rgb, value, error);
  }
};

//! The clouds of a scene.
class VolumetricCloudsInterface final
  : public SettingsInterface<VolumetricCloudsInterface, Scene,
      environment::VolumetricClouds> {
public:
  explicit VolumetricCloudsInterface(Scene& scene) noexcept
    : SettingsInterface(scene)
  {
  }

  auto SetEnabled(const bool value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::enabled, value, error);
  }
  auto SetBaseAltitudeMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::base_altitude_m, value, error);
  }
  auto SetLayerThicknessMeters(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::layer_thickness_m, value, error);
  }
  auto SetCoverage(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::coverage, value, error);
  }
  auto SetExtinctionSigmaTPerMeter(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::extinction_sigma_t_per_m, value, error);
  }
  auto SetSingleScatteringAlbedoRgb(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::single_scattering_albedo_rgb, value, error);
  }
  auto SetPhaseAnisotropy(
    const float value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::phase_g, value, error);
  }
  auto SetWindDirectionWs(
    const Vec3& value, EditError* error = nullptr) noexcept -> bool
  {
    return Change(&Settings::wind_dir_ws, value, error);
  }
  auto SetWindSpeedMps(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::wind_speed_mps, value, error);
  }
  auto SetShadowStrength(const float value, EditError* error = nullptr) noexcept
    -> bool
  {
    return Change(&Settings::shadow_strength, value, error);
  }
};

} // namespace oxygen::scene
