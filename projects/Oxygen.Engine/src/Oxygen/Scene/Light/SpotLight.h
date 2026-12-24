//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <functional>
#include <memory>

#include <Oxygen/Composition/Component.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {

//! Spot light component for scene nodes.
/*!
 Represents a local cone light emitted from the owning node's world position.
 The light direction is derived from the owning node's transform.

 The component stores authored properties and caches a pointer to the owning
 node's TransformComponent via the Composition dependency mechanism.
*/
class SpotLight final : public Component {
  OXYGEN_COMPONENT(SpotLight)
  OXYGEN_COMPONENT_REQUIRES(detail::TransformComponent)
  OXYGEN_COMPONENT_LISTED

public:
  static constexpr float kDefaultRange = 10.0F;
  static constexpr float kDefaultLuminousFluxLm = 800.0F;
  static constexpr float kDefaultInnerConeAngle = 0.4F;
  static constexpr float kDefaultOuterConeAngle = 0.6F;
  static constexpr float kDefaultSourceRadius = 0.0F;

  //! Creates a default spot light.
  SpotLight() = default;

  //! Virtual destructor.
  ~SpotLight() override = default;

  OXYGEN_DEFAULT_COPYABLE(SpotLight)
  OXYGEN_DEFAULT_MOVABLE(SpotLight)

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<SpotLight>(*this);
  }

  //! Gets the common light properties.
  OXGN_SCN_NDAPI auto Common() noexcept -> CommonLightProperties&
  {
    return common_;
  }

  //! Gets the common light properties.
  OXGN_SCN_NDAPI auto Common() const noexcept -> const CommonLightProperties&
  {
    return common_;
  }

  //! Sets the effective range (length) of the light in world units.
  auto SetRange(const float range) noexcept -> void { range_ = range; }

  //! Gets the effective range (length) of the light in world units.
  OXGN_SCN_NDAPI auto GetRange() const noexcept -> float { return range_; }

  //! Sets the inner cone angle in radians.
  auto SetInnerConeAngleRadians(const float inner_cone_angle_radians) noexcept
    -> void
  {
    inner_cone_angle_radians_ = inner_cone_angle_radians;
  }

  //! Sets the outer cone angle in radians.
  auto SetOuterConeAngleRadians(const float outer_cone_angle_radians) noexcept
    -> void
  {
    outer_cone_angle_radians_ = outer_cone_angle_radians;
  }

  //! Sets both authored angles on a detached candidate; attachment validates
  //! the pair.
  // Attachment refuses a pair in the wrong order.
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
  auto SetConeAnglesRadians(float inner, float outer) noexcept -> void
  {
    inner_cone_angle_radians_ = inner;
    outer_cone_angle_radians_ = outer;
  }

  //! Gets the inner cone angle in radians.
  OXGN_SCN_NDAPI auto GetInnerConeAngleRadians() const noexcept -> float
  {
    return inner_cone_angle_radians_;
  }

  //! Gets the outer cone angle in radians.
  OXGN_SCN_NDAPI auto GetOuterConeAngleRadians() const noexcept -> float
  {
    return outer_cone_angle_radians_;
  }

  //! Sets the source radius in world units.
  auto SetSourceRadius(const float source_radius) noexcept -> void
  {
    source_radius_ = source_radius;
  }
  //! Gets the source radius in world units.
  OXGN_SCN_NDAPI auto GetSourceRadius() const noexcept -> float
  {
    return source_radius_;
  }

  //! Sets the light's luminous flux in lumens.
  auto SetLuminousFluxLm(const float luminous_flux_lm) noexcept -> void
  {
    luminous_flux_lm_ = luminous_flux_lm;
  }

  //! Gets the light's luminous flux in lumens.
  //! Typical values: 800 lm (~60W incandescent), 1600 lm (~100W).
  OXGN_SCN_NDAPI auto GetLuminousFluxLm() const noexcept -> float
  {
    return luminous_flux_lm_;
  }

protected:
  OXGN_SCN_API auto UpdateDependencies(
    const std::function<Component&(TypeId)>& get_component) noexcept
    -> void override;

private:
  friend class SceneNode;
  // Commit only authored values; composition dependencies retain their
  // identity.
  void CopyPropertiesFrom(const SpotLight& candidate) noexcept
  {
    common_ = candidate.common_;
    range_ = candidate.range_;
    inner_cone_angle_radians_ = candidate.inner_cone_angle_radians_;
    outer_cone_angle_radians_ = candidate.outer_cone_angle_radians_;
    source_radius_ = candidate.source_radius_;
    luminous_flux_lm_ = candidate.luminous_flux_lm_;
  }

  CommonLightProperties common_ {};

  //! Maximum reach of the light in world units.
  //! Scale: linear (meters).
  //! Variation: Small changes affect the falloff volume; determines shader
  //! culling.
  //! Maximum reach of the light in world units.
  //! Scale: linear (meters).
  //! Variation: Small changes affect the falloff volume; determines shader
  //! culling.
  float range_ = kDefaultRange;

  //! Angle of the inner cone where attenuation starts.
  //! Scale: radians. Must be <= outer angle.
  //! Variation: Small changes affect the sharpness of the light cone's edge.
  float inner_cone_angle_radians_ = kDefaultInnerConeAngle;

  //! Angle of the outer cone where light reaches zero.
  //! Scale: radians. Must be >= inner angle.
  //! Variation: Small changes affect the overall spread of the spot.
  float outer_cone_angle_radians_ = kDefaultOuterConeAngle;

  //! Radius of the emission disk in world units.
  //! Scale: linear (meters).
  //! Variation: Small changes affect the softness of specular highlights and
  //! contact shadows.
  float source_radius_ = kDefaultSourceRadius;

  //! Total light power in lumens (lm).
  //! Scale: linear. Typical: 800 (60W bulb), 1600 (100W bulb).
  //! Variation: Large strides (e.g. 500+) are needed for noticeable brightness
  //! changes.
  float luminous_flux_lm_ = kDefaultLuminousFluxLm;

  detail::TransformComponent* transform_ { nullptr };
};

} // namespace oxygen::scene
