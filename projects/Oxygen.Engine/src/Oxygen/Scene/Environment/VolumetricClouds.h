//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene::environment {

struct VolumetricCloudsSettings {
  bool enabled = true;
  float base_altitude_m = 1500.0F;
  float layer_thickness_m = 4000.0F;
  //! From 0 to 1.
  float coverage = 0.5F;
  float extinction_sigma_t_per_m = 1.0e-3F;
  Vec3 single_scattering_albedo_rgb { 0.9F };
  //! From -1 to 1.
  float phase_g = 0.6F;
  //! Of any length: it is not normalized.
  Vec3 wind_dir_ws { 1.0F, 0.0F, 0.0F };
  float wind_speed_mps = 10.0F;
  //! From 0 to 1.
  float shadow_strength = 0.8F;

  auto operator==(const VolumetricCloudsSettings&) const -> bool = default;
};

OXGN_SCN_NDAPI auto ValidateSettings(const VolumetricCloudsSettings& settings)
  -> std::optional<EditError>;

//! A layer of volumetric clouds.
class VolumetricClouds final
  : public EnvironmentSystem<VolumetricClouds, VolumetricCloudsSettings> {
  OXYGEN_COMPONENT(VolumetricClouds)

public:
  VolumetricClouds() = default;
  explicit VolumetricClouds(const VolumetricCloudsSettings& settings)
    : EnvironmentSystem(settings)
  {
  }

  ~VolumetricClouds() override = default;

  OXYGEN_MAKE_NON_COPYABLE(VolumetricClouds)
  OXYGEN_MAKE_NON_MOVABLE(VolumetricClouds)

  [[nodiscard]] auto GetBaseAltitudeMeters() const noexcept -> float
  {
    return GetSettings().base_altitude_m;
  }

  [[nodiscard]] auto GetLayerThicknessMeters() const noexcept -> float
  {
    return GetSettings().layer_thickness_m;
  }

  [[nodiscard]] auto GetCoverage() const noexcept -> float
  {
    return GetSettings().coverage;
  }

  [[nodiscard]] auto GetExtinctionSigmaTPerMeter() const noexcept -> float
  {
    return GetSettings().extinction_sigma_t_per_m;
  }

  [[nodiscard]] auto GetSingleScatteringAlbedoRgb() const noexcept
    -> const Vec3&
  {
    return GetSettings().single_scattering_albedo_rgb;
  }

  [[nodiscard]] auto GetPhaseAnisotropy() const noexcept -> float
  {
    return GetSettings().phase_g;
  }

  [[nodiscard]] auto GetWindDirectionWs() const noexcept -> const Vec3&
  {
    return GetSettings().wind_dir_ws;
  }

  [[nodiscard]] auto GetWindSpeedMps() const noexcept -> float
  {
    return GetSettings().wind_speed_mps;
  }

  [[nodiscard]] auto GetShadowStrength() const noexcept -> float
  {
    return GetSettings().shadow_strength;
  }
};

} // namespace oxygen::scene::environment
