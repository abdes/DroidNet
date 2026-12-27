//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene::environment {

//! Which kind of fog is on. It follows from the two switches of the fog.
enum class FogModel {
  kExponentialHeight,
  kVolumetric,
};

struct FogSettings {
  bool enabled = true;
  bool enable_height_fog = true;
  bool enable_volumetric_fog = false;
  //! The base extinction of the medium, per meter. Over a distance `d` in
  //! meters, a part of `exp(-extinction * d)` of the light comes through.
  float extinction_sigma_t_per_m = 0.002F;
  //! How fast it gets thinner with the height, per meter: at a height `h` the
  //! extinction is multiplied by `exp(-falloff * (h - height_offset))`.
  float height_falloff_per_m = 0.02F;
  float height_offset_m = 0.0F;
  float start_distance_m = 0.0F;
  float second_fog_density = 0.0F;
  float second_fog_height_falloff = 0.0F;
  float second_fog_height_offset = 0.0F;
  float max_opacity = 1.0F;
  //! The part of the extinction that is scattering, and not absorption.
  Vec3 single_scattering_albedo_rgb { 1.0F };
  Vec3 fog_inscattering_luminance { 0.0F };
  Vec3 sky_atmosphere_ambient_contribution_color_scale { 1.0F };
  content::ResourceKey inscattering_color_cubemap_resource;
  float inscattering_color_cubemap_angle = 0.0F;
  Vec3 inscattering_texture_tint { 1.0F };
  float fully_directional_inscattering_color_distance = 0.0F;
  float non_directional_inscattering_color_distance = 0.0F;
  Vec3 directional_inscattering_luminance { 0.0F };
  float directional_inscattering_exponent = 4.0F;
  float directional_inscattering_start_distance = 10000.0F;
  float end_distance_m = 0.0F;
  float fog_cutoff_distance_m = 0.0F;
  float anisotropy_g = 0.0F;
  float volumetric_fog_scattering_distribution = 0.0F;
  Vec3 volumetric_fog_albedo { 1.0F };
  Vec3 volumetric_fog_emissive { 0.0F };
  float volumetric_fog_extinction_scale = 1.0F;
  float volumetric_fog_distance = 0.0F;
  float volumetric_fog_start_distance = 0.0F;
  float volumetric_fog_near_fade_in_distance = 0.0F;
  float volumetric_fog_static_lighting_scattering_intensity = 1.0F;
  bool override_light_colors_with_fog_inscattering_colors = false;
  bool holdout = false;
  bool render_in_main_pass = true;
  bool visible_in_reflection_captures = true;
  bool visible_in_real_time_sky_captures = true;

  auto operator==(const FogSettings&) const -> bool = default;
};

OXGN_SCN_NDAPI auto ValidateSettings(const FogSettings& settings)
  -> std::optional<EditError>;

//! Scene-global fog.
/*!
 The height fog is an analytic one. The volumetric fog is a participating medium
 in a volume along the view. Both can be on together.
*/
class Fog final : public EnvironmentSystem<Fog, FogSettings> {
  OXYGEN_COMPONENT(Fog)

public:
  Fog() = default;
  explicit Fog(const FogSettings& settings)
    : EnvironmentSystem(settings)
  {
  }

  ~Fog() override = default;

  OXYGEN_MAKE_NON_COPYABLE(Fog)
  OXYGEN_MAKE_NON_MOVABLE(Fog)

  [[nodiscard]] auto GetEnableHeightFog() const noexcept -> bool
  {
    return GetSettings().enable_height_fog;
  }

  [[nodiscard]] auto GetEnableVolumetricFog() const noexcept -> bool
  {
    return GetSettings().enable_volumetric_fog;
  }

  [[nodiscard]] auto GetExtinctionSigmaTPerMeter() const noexcept -> float
  {
    return GetSettings().extinction_sigma_t_per_m;
  }

  [[nodiscard]] auto GetHeightFalloffPerMeter() const noexcept -> float
  {
    return GetSettings().height_falloff_per_m;
  }

  [[nodiscard]] auto GetHeightOffsetMeters() const noexcept -> float
  {
    return GetSettings().height_offset_m;
  }

  [[nodiscard]] auto GetStartDistanceMeters() const noexcept -> float
  {
    return GetSettings().start_distance_m;
  }

  [[nodiscard]] auto GetSecondFogDensity() const noexcept -> float
  {
    return GetSettings().second_fog_density;
  }

  [[nodiscard]] auto GetSecondFogHeightFalloff() const noexcept -> float
  {
    return GetSettings().second_fog_height_falloff;
  }

  [[nodiscard]] auto GetSecondFogHeightOffset() const noexcept -> float
  {
    return GetSettings().second_fog_height_offset;
  }

  [[nodiscard]] auto GetMaxOpacity() const noexcept -> float
  {
    return GetSettings().max_opacity;
  }

  [[nodiscard]] auto GetSingleScatteringAlbedoRgb() const noexcept
    -> const Vec3&
  {
    return GetSettings().single_scattering_albedo_rgb;
  }

  [[nodiscard]] auto GetFogInscatteringLuminance() const noexcept -> const Vec3&
  {
    return GetSettings().fog_inscattering_luminance;
  }

  [[nodiscard]] auto
  GetSkyAtmosphereAmbientContributionColorScale() const noexcept -> const Vec3&
  {
    return GetSettings().sky_atmosphere_ambient_contribution_color_scale;
  }

  [[nodiscard]] auto GetInscatteringColorCubemapResource() const noexcept
    -> const content::ResourceKey&
  {
    return GetSettings().inscattering_color_cubemap_resource;
  }

  [[nodiscard]] auto GetInscatteringColorCubemapAngle() const noexcept -> float
  {
    return GetSettings().inscattering_color_cubemap_angle;
  }

  [[nodiscard]] auto GetInscatteringTextureTint() const noexcept -> const Vec3&
  {
    return GetSettings().inscattering_texture_tint;
  }

  [[nodiscard]] auto
  GetFullyDirectionalInscatteringColorDistance() const noexcept -> float
  {
    return GetSettings().fully_directional_inscattering_color_distance;
  }

  [[nodiscard]] auto GetNonDirectionalInscatteringColorDistance() const noexcept
    -> float
  {
    return GetSettings().non_directional_inscattering_color_distance;
  }

  [[nodiscard]] auto GetDirectionalInscatteringLuminance() const noexcept
    -> const Vec3&
  {
    return GetSettings().directional_inscattering_luminance;
  }

  [[nodiscard]] auto GetDirectionalInscatteringExponent() const noexcept
    -> float
  {
    return GetSettings().directional_inscattering_exponent;
  }

  [[nodiscard]] auto GetDirectionalInscatteringStartDistance() const noexcept
    -> float
  {
    return GetSettings().directional_inscattering_start_distance;
  }

  [[nodiscard]] auto GetEndDistanceMeters() const noexcept -> float
  {
    return GetSettings().end_distance_m;
  }

  [[nodiscard]] auto GetFogCutoffDistanceMeters() const noexcept -> float
  {
    return GetSettings().fog_cutoff_distance_m;
  }

  [[nodiscard]] auto GetAnisotropy() const noexcept -> float
  {
    return GetSettings().anisotropy_g;
  }

  [[nodiscard]] auto GetVolumetricFogScatteringDistribution() const noexcept
    -> float
  {
    return GetSettings().volumetric_fog_scattering_distribution;
  }

  [[nodiscard]] auto GetVolumetricFogAlbedo() const noexcept -> const Vec3&
  {
    return GetSettings().volumetric_fog_albedo;
  }

  [[nodiscard]] auto GetVolumetricFogEmissive() const noexcept -> const Vec3&
  {
    return GetSettings().volumetric_fog_emissive;
  }

  [[nodiscard]] auto GetVolumetricFogExtinctionScale() const noexcept -> float
  {
    return GetSettings().volumetric_fog_extinction_scale;
  }

  [[nodiscard]] auto GetVolumetricFogDistance() const noexcept -> float
  {
    return GetSettings().volumetric_fog_distance;
  }

  [[nodiscard]] auto GetVolumetricFogStartDistance() const noexcept -> float
  {
    return GetSettings().volumetric_fog_start_distance;
  }

  [[nodiscard]] auto GetVolumetricFogNearFadeInDistance() const noexcept
    -> float
  {
    return GetSettings().volumetric_fog_near_fade_in_distance;
  }

  [[nodiscard]] auto
  GetVolumetricFogStaticLightingScatteringIntensity() const noexcept -> float
  {
    return GetSettings().volumetric_fog_static_lighting_scattering_intensity;
  }

  [[nodiscard]] auto
  GetOverrideLightColorsWithFogInscatteringColors() const noexcept -> bool
  {
    return GetSettings().override_light_colors_with_fog_inscattering_colors;
  }

  [[nodiscard]] auto GetHoldout() const noexcept -> bool
  {
    return GetSettings().holdout;
  }

  [[nodiscard]] auto GetRenderInMainPass() const noexcept -> bool
  {
    return GetSettings().render_in_main_pass;
  }

  [[nodiscard]] auto GetVisibleInReflectionCaptures() const noexcept -> bool
  {
    return GetSettings().visible_in_reflection_captures;
  }

  [[nodiscard]] auto GetVisibleInRealTimeSkyCaptures() const noexcept -> bool
  {
    return GetSettings().visible_in_real_time_sky_captures;
  }

  [[nodiscard]] auto GetModel() const noexcept -> FogModel
  {
    return GetSettings().enable_volumetric_fog ? FogModel::kVolumetric
                                               : FogModel::kExponentialHeight;
  }
};

} // namespace oxygen::scene::environment
