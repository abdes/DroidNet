//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <optional>

#include <Oxygen/Composition/Component.h>
#include <Oxygen/Scene/Detail/LightSettingsOwner.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {

//! What an author says about a spot light.
struct SpotLightSettings {
  static constexpr float kDefaultRange = 10.0F;
  static constexpr float kDefaultLuminousFluxLm = 800.0F;
  static constexpr float kDefaultSourceRadius = 0.0F;
  static constexpr float kDefaultInnerConeAngle = 0.4F;
  static constexpr float kDefaultOuterConeAngle = 0.6F;

  CommonLightProperties common {};

  //! Maximum reach of the light in world units.
  //! Scale: linear (meters).
  //! Variation: Small changes affect the falloff volume; determines shader
  //! culling.
  float range = kDefaultRange;

  //! Angle of the inner cone where attenuation starts.
  //! Scale: radians. Must be <= outer angle.
  //! Variation: Small changes affect the sharpness of the light cone's edge.
  float inner_cone_angle_radians = kDefaultInnerConeAngle;

  //! Angle of the outer cone where light reaches zero.
  //! Scale: radians. Must be >= inner angle.
  //! Variation: Small changes affect the overall spread of the spot.
  float outer_cone_angle_radians = kDefaultOuterConeAngle;

  //! Radius of the emission disk in world units.
  //! Scale: linear (meters).
  //! Variation: Small changes affect the softness of specular highlights and
  //! contact shadows.
  float source_radius = kDefaultSourceRadius;

  //! Total light power in lumens (lm).
  //! Scale: linear. Typical: 800 (60W bulb), 1600 (100W bulb).
  //! Variation: Large strides (e.g. 500+) are needed for noticeable brightness
  //! changes.
  float luminous_flux_lm = kDefaultLuminousFluxLm;

  auto operator==(const SpotLightSettings&) const -> bool = default;
};

//! Why these settings are not valid together; empty when they are.
OXGN_SCN_NDAPI auto ValidateSettings(const SpotLightSettings& settings)
  -> std::optional<EditError>;

//! Spot light component for scene nodes.
/*!
 Represents a local cone light emitted from the owning node's world position.
 The light direction is derived from the owning node's transform.

 It is read here, and set through `SceneNode::GetLight<SpotLight>()`.
*/
class SpotLight final
  : public Component,
    public detail::LightSettingsOwner<SpotLight, SpotLightSettings> {
  OXYGEN_COMPONENT(SpotLight)
  OXYGEN_COMPONENT_REQUIRES(detail::TransformComponent)
  OXYGEN_COMPONENT_LISTED

public:
  SpotLight() = default;
  explicit SpotLight(const SpotLightSettings& settings)
    : LightSettingsOwner(settings)
  {
  }

  ~SpotLight() override = default;

  SpotLight(const SpotLight&) = default;
  SpotLight(SpotLight&&) = default;
  // To assign would change it without the scene knowing.
  auto operator=(const SpotLight&) -> SpotLight& = delete;
  auto operator=(SpotLight&&) -> SpotLight& = delete;

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<SpotLight>(GetSettings());
  }

  //! Gets the effective range of the light in world units.
  [[nodiscard]] auto GetRange() const noexcept -> float
  {
    return GetSettings().range;
  }

  //! Gets the source radius in world units.
  [[nodiscard]] auto GetSourceRadius() const noexcept -> float
  {
    return GetSettings().source_radius;
  }

  //! Gets the light's luminous flux in lumens.
  [[nodiscard]] auto GetLuminousFluxLm() const noexcept -> float
  {
    return GetSettings().luminous_flux_lm;
  }

  //! Gets the inner cone angle in radians.
  [[nodiscard]] auto GetInnerConeAngleRadians() const noexcept -> float
  {
    return GetSettings().inner_cone_angle_radians;
  }

  //! Gets the outer cone angle in radians.
  [[nodiscard]] auto GetOuterConeAngleRadians() const noexcept -> float
  {
    return GetSettings().outer_cone_angle_radians;
  }
};

} // namespace oxygen::scene
