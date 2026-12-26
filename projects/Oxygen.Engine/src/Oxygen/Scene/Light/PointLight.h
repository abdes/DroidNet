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

//! What an author says about a point light.
struct PointLightSettings {
  static constexpr float kDefaultRange = 10.0F;
  static constexpr float kDefaultLuminousFluxLm = 800.0F;
  static constexpr float kDefaultSourceRadius = 0.0F;

  CommonLightProperties common {};

  //! Maximum reach of the light in world units.
  //! Scale: linear (meters).
  //! Variation: Small changes affect the falloff volume; determines shader
  //! culling.
  float range = kDefaultRange;

  //! Radius of the emission sphere in world units.
  //! Scale: linear (meters).
  //! Variation: Small changes affect the softness of specular highlights and
  //! contact shadows.
  float source_radius = kDefaultSourceRadius;

  //! Total light power in lumens (lm).
  //! Scale: linear. Typical: 800 (60W bulb), 1600 (100W bulb).
  //! Variation: Large strides (e.g. 500+) are needed for noticeable brightness
  //! changes.
  float luminous_flux_lm = kDefaultLuminousFluxLm;

  auto operator==(const PointLightSettings&) const -> bool = default;
};

//! Why these settings are not valid together; empty when they are.
OXGN_SCN_NDAPI auto ValidateSettings(const PointLightSettings& settings)
  -> std::optional<EditError>;

//! Point light component for scene nodes.
/*!
 Represents a local omnidirectional light emitted from the owning node's world
 position.

 It is read here, and set through `SceneNode::GetLight<PointLight>()`.
*/
class PointLight final
  : public Component,
    public detail::LightSettingsOwner<PointLight, PointLightSettings> {
  OXYGEN_COMPONENT(PointLight)
  OXYGEN_COMPONENT_REQUIRES(detail::TransformComponent)
  OXYGEN_COMPONENT_LISTED

public:
  PointLight() = default;
  explicit PointLight(const PointLightSettings& settings)
    : LightSettingsOwner(settings)
  {
  }

  ~PointLight() override = default;

  PointLight(const PointLight&) = default;
  PointLight(PointLight&&) = default;
  // To assign would change it without the scene knowing.
  auto operator=(const PointLight&) -> PointLight& = delete;
  auto operator=(PointLight&&) -> PointLight& = delete;

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<PointLight>(GetSettings());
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
};

} // namespace oxygen::scene
