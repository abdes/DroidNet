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

//! Sky background source, from the catalog the cooked scene format shares.
enum class SkySphereSource : std::uint8_t {
// NOLINTNEXTLINE(*-macro-*)
#define OXSCN_SKY_SPHERE_SOURCE(name, value) name = value,
#include <Oxygen/Core/Meta/Scene/Environment.inc>
#undef OXSCN_SKY_SPHERE_SOURCE // NOLINT
};

struct SkySphereSettings {
  bool enabled = true;
  SkySphereSource source = SkySphereSource::kCubemap;
  //! For `SkySphereSource::kCubemap`.
  content::ResourceKey cubemap_resource;
  //! The illuminance, in lux, that the sky delivers on an upward-facing
  //! surface. The renderer scales its radiance to it, before intensity and
  //! tint. Zero uses the radiance as imported.
  /*!
   Imported HDR images rarely carry physical units: a typical one delivers a few
   lux, while a daylight sun delivers tens of thousands. A clear-day sky
   delivers roughly 10,000 to 25,000 lux, an overcast one 1,000 to 10,000.
  */
  float illuminance_lux = 0.0F;
  //! For `SkySphereSource::kSolidColor`, linear RGB.
  Vec3 solid_color_rgb { 0.0F };
  //! Multiplies the radiance of the background. Normalized HDR images often
  //! need a large one to be bright under a daylight exposure.
  float intensity = 1.0F;
  //! Around the up axis of the world.
  float rotation_radians = 0.0F;
  Vec3 tint_rgb { 1.0F };

  auto operator==(const SkySphereSettings&) const -> bool = default;
};

OXGN_SCN_NDAPI auto ValidateSettings(const SkySphereSettings& settings)
  -> std::optional<EditError>;

//! A cubemap or a color around the scene.
/*!
 It is meant for a scene without a procedural atmosphere. The renderer chooses
 between the two.
*/
class SkySphere final : public EnvironmentSystem<SkySphere, SkySphereSettings> {
  OXYGEN_COMPONENT(SkySphere)

public:
  SkySphere() = default;
  explicit SkySphere(const SkySphereSettings& settings)
    : EnvironmentSystem(settings)
  {
  }

  ~SkySphere() override = default;

  OXYGEN_MAKE_NON_COPYABLE(SkySphere)
  OXYGEN_MAKE_NON_MOVABLE(SkySphere)

  [[nodiscard]] auto GetSource() const noexcept -> SkySphereSource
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

  [[nodiscard]] auto GetSolidColorRgb() const noexcept -> const Vec3&
  {
    return GetSettings().solid_color_rgb;
  }

  [[nodiscard]] auto GetIntensity() const noexcept -> float
  {
    return GetSettings().intensity;
  }

  [[nodiscard]] auto GetRotationRadians() const noexcept -> float
  {
    return GetSettings().rotation_radians;
  }

  [[nodiscard]] auto GetTintRgb() const noexcept -> const Vec3&
  {
    return GetSettings().tint_rgb;
  }
};

} // namespace oxygen::scene::environment
