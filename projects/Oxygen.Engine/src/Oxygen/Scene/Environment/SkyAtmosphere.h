//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/Atmosphere.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene::environment {

//! Defines how the planet anchor is resolved for the atmosphere.
enum class SkyAtmosphereTransformMode : std::uint8_t {
  kPlanetTopAtAbsoluteWorldOrigin,
  kPlanetTopAtComponentTransform,
  kPlanetCenterAtComponentTransform,
};

struct SkyAtmosphereSettings {
  bool enabled = true;
  SkyAtmosphereTransformMode transform_mode
    = SkyAtmosphereTransformMode::kPlanetTopAtAbsoluteWorldOrigin;
  float planet_radius_m = engine::atmos::kDefaultPlanetRadiusM;
  float atmosphere_height_m = engine::atmos::kDefaultAtmosphereHeightM;
  //! The anchor in the world, for the two modes that are relative to it.
  Vec3 planet_anchor_position_ws { 0.0F };
  Vec3 ground_albedo_rgb { 0.4F };
  Vec3 rayleigh_scattering_rgb { engine::atmos::kDefaultRayleighScatteringRgb };
  float rayleigh_scale_height_m = engine::atmos::kDefaultRayleighScaleHeightM;
  Vec3 mie_scattering_rgb { engine::atmos::kDefaultMieScatteringRgb };
  //! What is absorbed on top of the scattering. Together they are the
  //! extinction.
  Vec3 mie_absorption_rgb { engine::atmos::kDefaultMieAbsorptionRgb };
  float mie_scale_height_m = engine::atmos::kDefaultMieScaleHeightM;
  float mie_anisotropy = engine::atmos::kDefaultMieAnisotropyG;
  Vec3 ozone_absorption_rgb { engine::atmos::kDefaultOzoneAbsorptionRgb };
  engine::atmos::DensityProfile ozone_density
    = engine::atmos::kDefaultOzoneDensityProfile;
  float multi_scattering_factor = 1.0F;
  Vec3 sky_luminance_factor_rgb { 1.0F };
  Vec3 sky_and_aerial_perspective_luminance_factor_rgb { 1.0F };
  bool sun_disk_enabled = true;
  float aerial_perspective_distance_scale = 1.0F;
  float aerial_perspective_start_depth_m = 100.0F;
  //! How strong the aerial perspective is on the geometry. The scattering in
  //! the sky itself is `multi_scattering_factor`.
  float aerial_scattering_strength = 1.0F;
  float height_fog_contribution = 1.0F;
  float trace_sample_count_scale = 1.0F;
  float transmittance_min_light_elevation_deg = -90.0F;
  bool holdout = false;
  bool render_in_main_pass = true;

  auto operator==(const SkyAtmosphereSettings&) const -> bool = default;
};

OXGN_SCN_NDAPI auto ValidateSettings(const SkyAtmosphereSettings& settings)
  -> std::optional<EditError>;

//! A physically-based sky, with the colors of the Earth to begin with.
/*!
 Lengths are in meters, coefficients per meter, and colors linear RGB. The sun
 is a directional light of the scene, and not in here.
*/
class SkyAtmosphere final
  : public EnvironmentSystem<SkyAtmosphere, SkyAtmosphereSettings> {
  OXYGEN_COMPONENT(SkyAtmosphere)

public:
  SkyAtmosphere() = default;
  explicit SkyAtmosphere(const SkyAtmosphereSettings& settings)
    : EnvironmentSystem(settings)
  {
  }

  ~SkyAtmosphere() override = default;

  OXYGEN_MAKE_NON_COPYABLE(SkyAtmosphere)
  OXYGEN_MAKE_NON_MOVABLE(SkyAtmosphere)

  [[nodiscard]] auto GetTransformMode() const noexcept
    -> SkyAtmosphereTransformMode
  {
    return GetSettings().transform_mode;
  }

  [[nodiscard]] auto GetPlanetRadiusMeters() const noexcept -> float
  {
    return GetSettings().planet_radius_m;
  }

  [[nodiscard]] auto GetAtmosphereHeightMeters() const noexcept -> float
  {
    return GetSettings().atmosphere_height_m;
  }

  [[nodiscard]] auto GetPlanetAnchorWorldPosition() const noexcept
    -> const Vec3&
  {
    return GetSettings().planet_anchor_position_ws;
  }

  [[nodiscard]] auto GetGroundAlbedoRgb() const noexcept -> const Vec3&
  {
    return GetSettings().ground_albedo_rgb;
  }

  [[nodiscard]] auto GetRayleighScatteringRgb() const noexcept -> const Vec3&
  {
    return GetSettings().rayleigh_scattering_rgb;
  }

  [[nodiscard]] auto GetRayleighScaleHeightMeters() const noexcept -> float
  {
    return GetSettings().rayleigh_scale_height_m;
  }

  [[nodiscard]] auto GetMieScatteringRgb() const noexcept -> const Vec3&
  {
    return GetSettings().mie_scattering_rgb;
  }

  [[nodiscard]] auto GetMieAbsorptionRgb() const noexcept -> const Vec3&
  {
    return GetSettings().mie_absorption_rgb;
  }

  [[nodiscard]] auto GetMieScaleHeightMeters() const noexcept -> float
  {
    return GetSettings().mie_scale_height_m;
  }

  [[nodiscard]] auto GetMieAnisotropy() const noexcept -> float
  {
    return GetSettings().mie_anisotropy;
  }

  [[nodiscard]] auto GetOzoneAbsorptionRgb() const noexcept -> const Vec3&
  {
    return GetSettings().ozone_absorption_rgb;
  }

  [[nodiscard]] auto GetOzoneDensityProfile() const noexcept
    -> const engine::atmos::DensityProfile&
  {
    return GetSettings().ozone_density;
  }

  [[nodiscard]] auto GetMultiScatteringFactor() const noexcept -> float
  {
    return GetSettings().multi_scattering_factor;
  }

  [[nodiscard]] auto GetSkyLuminanceFactorRgb() const noexcept -> const Vec3&
  {
    return GetSettings().sky_luminance_factor_rgb;
  }

  [[nodiscard]] auto
  GetSkyAndAerialPerspectiveLuminanceFactorRgb() const noexcept -> const Vec3&
  {
    return GetSettings().sky_and_aerial_perspective_luminance_factor_rgb;
  }

  [[nodiscard]] auto GetSunDiskEnabled() const noexcept -> bool
  {
    return GetSettings().sun_disk_enabled;
  }

  [[nodiscard]] auto GetAerialPerspectiveDistanceScale() const noexcept -> float
  {
    return GetSettings().aerial_perspective_distance_scale;
  }

  [[nodiscard]] auto GetAerialPerspectiveStartDepthMeters() const noexcept
    -> float
  {
    return GetSettings().aerial_perspective_start_depth_m;
  }

  [[nodiscard]] auto GetAerialScatteringStrength() const noexcept -> float
  {
    return GetSettings().aerial_scattering_strength;
  }

  [[nodiscard]] auto GetHeightFogContribution() const noexcept -> float
  {
    return GetSettings().height_fog_contribution;
  }

  [[nodiscard]] auto GetTraceSampleCountScale() const noexcept -> float
  {
    return GetSettings().trace_sample_count_scale;
  }

  [[nodiscard]] auto GetTransmittanceMinLightElevationDeg() const noexcept
    -> float
  {
    return GetSettings().transmittance_min_light_elevation_deg;
  }

  [[nodiscard]] auto GetHoldout() const noexcept -> bool
  {
    return GetSettings().holdout;
  }

  [[nodiscard]] auto GetRenderInMainPass() const noexcept -> bool
  {
    return GetSettings().render_in_main_pass;
  }
};

} // namespace oxygen::scene::environment
