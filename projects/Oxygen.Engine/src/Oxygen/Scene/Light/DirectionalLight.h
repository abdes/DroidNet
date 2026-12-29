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

// TODO(post-v0.1, EV01-ATM-COUNT): More than two atmosphere contributors need
// coordinated scene, GPU payload, LUT and shader changes. Keep
// Primary/Secondary. Scope:
// ROADMAP.md#ev01-atm-count
enum class AtmosphereLightSlot : std::uint8_t {
  kNone,
  kPrimary,
  kSecondary,
};

//! What an author says about a directional light.
struct DirectionalLightSettings {
  CommonLightProperties common {};

  // TODO(post-v0.1, EV01-LIGHT-FINITE-SOURCE): Add finite-source surface
  // shading and variable shadow softness under an explicit renderer contract.
  // Scope:
  // ROADMAP.md#ev01-light-finite-source

  //! Full source angle / angular diameter of the light source in radians.
  //! Scale: 0 to pi (radians).
  //! Variation: Changes the analytic atmosphere disk's apparent diameter. It
  //! does not control the current conventional shadow filter or finite-source
  //! surface highlights.
  float angular_size_radians = 0.0F;

  //! Illuminance in lux (lm/m^2).
  //! Scale: linear (base 10). Typical: 100,000 (sun), 1,000 (office).
  //! Variation: Large strides (e.g. 10x) are needed for significant shifts in
  //! mood or time-of-day.
  float intensity_lux = 100000.0F;

  //! Which light of the sky it is, if any. The sun is the primary one. Only
  //! one light of a scene can have each place.
  AtmosphereLightSlot atmosphere_light_slot = AtmosphereLightSlot::kNone;
  //! Whether each pixel looks up how much light the air lets through,
  //! instead of once for the whole scene.
  bool use_per_pixel_atmosphere_transmittance = false;
  //! Makes the disk of the light in the sky brighter or tints it.
  Vec3 atmosphere_disk_luminance_scale { 1.0F, 1.0F, 1.0F };
  //! How its shadows are spread over the distance.
  CascadedShadowSettings cascaded_shadows {};

  auto operator==(const DirectionalLightSettings&) const -> bool = default;
};

//! Why these settings are not valid together; empty when they are.
/*!
 Whether another light of a scene has the same atmosphere slot is for the
 interface of the node to say, which knows the scene.
*/
OXGN_SCN_NDAPI auto ValidateSettings(const DirectionalLightSettings& settings)
  -> std::optional<EditError>;

//! Directional light component for scene nodes.
/*!
 Represents a light at infinity (e.g. sun/moon). The light direction is derived
 from the owning node's transform (see `oxygen::space::node::Forward` in the
 lighting design).

 It is read here, and set through `SceneNode::GetLight<DirectionalLight>()`.
*/
// TODO(post-v0.1, EV01-CELESTIAL-MOTION): Celestial orbit/calendar controllers
// should drive node transforms; the light resolver is not an orbital simulator.
// Scope:
// ROADMAP.md#ev01-celestial-motion
class DirectionalLight final
  : public Component,
    public detail::LightSettingsOwner<DirectionalLight,
      DirectionalLightSettings> {
  OXYGEN_COMPONENT(DirectionalLight)
  OXYGEN_COMPONENT_REQUIRES(detail::TransformComponent)
  OXYGEN_COMPONENT_LISTED

public:
  DirectionalLight() = default;
  explicit DirectionalLight(const DirectionalLightSettings& settings)
    : LightSettingsOwner(settings)
  {
  }

  ~DirectionalLight() override = default;

  DirectionalLight(const DirectionalLight&) = default;
  DirectionalLight(DirectionalLight&&) = default;
  // To assign would change it without the scene knowing.
  auto operator=(const DirectionalLight&) -> DirectionalLight& = delete;
  auto operator=(DirectionalLight&&) -> DirectionalLight& = delete;

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<DirectionalLight>(GetSettings());
  }

  //! Gets the light source angle in radians.
  [[nodiscard]] auto GetAngularSizeRadians() const noexcept -> float
  {
    return GetSettings().angular_size_radians;
  }

  //! Gets the light's intensity in lux (lm/m²).
  [[nodiscard]] auto GetIntensityLux() const noexcept -> float
  {
    return GetSettings().intensity_lux;
  }

  //! Which light of the sky it is, if any.
  [[nodiscard]] auto GetAtmosphereLightSlot() const noexcept
    -> AtmosphereLightSlot
  {
    return GetSettings().atmosphere_light_slot;
  }

  //! Whether each pixel looks up how much light the air lets through.
  [[nodiscard]] auto GetUsePerPixelAtmosphereTransmittance() const noexcept
    -> bool
  {
    return GetSettings().use_per_pixel_atmosphere_transmittance;
  }

  //! Gets the scale of the luminance of its disk in the sky.
  [[nodiscard]] auto GetAtmosphereDiskLuminanceScale() const noexcept
    -> const Vec3&
  {
    return GetSettings().atmosphere_disk_luminance_scale;
  }

  //! Gets the cascaded shadow settings.
  [[nodiscard]] auto CascadedShadows() const noexcept
    -> const CascadedShadowSettings&
  {
    return GetSettings().cascaded_shadows;
  }
};

} // namespace oxygen::scene
