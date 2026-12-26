//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene::environment {

//! Sky light source, from the catalog the cooked scene format shares.
enum class SkyLightSource : std::uint8_t {
// NOLINTNEXTLINE(*-macro-*)
#define OXSCN_SKY_LIGHT_SOURCE(name, value) name = value,
#include <Oxygen/Core/Meta/Scene/Environment.inc>
#undef OXSCN_SKY_LIGHT_SOURCE // NOLINT
};

struct SkyLightSettings {
  bool enabled = true;
  SkyLightSource source = SkyLightSource::kCapturedScene;
  //! For `SkyLightSource::kSpecifiedCubemap`.
  content::ResourceKey cubemap_resource;
  //! The illuminance, in lux, that the cubemap delivers on an upward-facing
  //! surface. The renderer scales its radiance to it, before intensity and
  //! tint. Zero uses the radiance as imported.
  /*!
   Imported HDR images rarely carry physical units: a typical one delivers a few
   lux, while a daylight sun delivers tens of thousands. A clear-day sky
   delivers roughly 10,000 to 25,000 lux, an overcast one 1,000 to 10,000.
  */
  float illuminance_lux = 0.0F;
  float intensity_mul = 1.0F;
  Vec3 tint_rgb { 1.0F };
  float diffuse_intensity = 1.0F;
  float specular_intensity = 1.0F;
  float source_cubemap_angle_radians = 0.0F;
  Vec3 lower_hemisphere_color { 0.0F };
  bool lower_hemisphere_is_solid_color = true;
  float lower_hemisphere_blend_alpha = 1.0F;
  float volumetric_scattering_intensity = 1.0F;
  bool affect_reflections = true;

  auto operator==(const SkyLightSettings&) const -> bool = default;
};

OXGN_SCN_NDAPI auto ValidateSettings(const SkyLightSettings& settings)
  -> std::optional<EditError>;

//! The light that comes from the sky, diffuse and specular.
class SkyLight final : public EnvironmentSystem<SkyLight, SkyLightSettings> {
  OXYGEN_COMPONENT(SkyLight)

public:
  SkyLight() = default;
  explicit SkyLight(const SkyLightSettings& settings)
    : EnvironmentSystem(settings)
  {
  }

  ~SkyLight() override = default;

  OXYGEN_MAKE_NON_COPYABLE(SkyLight)
  OXYGEN_MAKE_NON_MOVABLE(SkyLight)

  [[nodiscard]] auto GetSource() const noexcept -> SkyLightSource
  {
    return GetSettings().source;
  }

  [[nodiscard]] auto GetCubemapResource() const noexcept
    -> const content::ResourceKey&
  {
    return GetSettings().cubemap_resource;
  }

  [[nodiscard]] auto GetIlluminanceLux() const noexcept -> float
  {
    return GetSettings().illuminance_lux;
  }

  [[nodiscard]] auto GetIntensityMul() const noexcept -> float
  {
    return GetSettings().intensity_mul;
  }

  [[nodiscard]] auto GetTintRgb() const noexcept -> const Vec3&
  {
    return GetSettings().tint_rgb;
  }

  [[nodiscard]] auto GetDiffuseIntensity() const noexcept -> float
  {
    return GetSettings().diffuse_intensity;
  }

  [[nodiscard]] auto GetSpecularIntensity() const noexcept -> float
  {
    return GetSettings().specular_intensity;
  }

  [[nodiscard]] auto GetSourceCubemapAngleRadians() const noexcept -> float
  {
    return GetSettings().source_cubemap_angle_radians;
  }

  [[nodiscard]] auto GetLowerHemisphereColor() const noexcept -> const Vec3&
  {
    return GetSettings().lower_hemisphere_color;
  }

  [[nodiscard]] auto GetLowerHemisphereIsSolidColor() const noexcept -> bool
  {
    return GetSettings().lower_hemisphere_is_solid_color;
  }

  [[nodiscard]] auto GetLowerHemisphereBlendAlpha() const noexcept -> float
  {
    return GetSettings().lower_hemisphere_blend_alpha;
  }

  [[nodiscard]] auto GetVolumetricScatteringIntensity() const noexcept -> float
  {
    return GetSettings().volumetric_scattering_intensity;
  }

  [[nodiscard]] auto GetAffectReflections() const noexcept -> bool
  {
    return GetSettings().affect_reflections;
  }
};

} // namespace oxygen::scene::environment
