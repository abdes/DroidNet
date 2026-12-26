//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <optional>

#include <Oxygen/Composition/Component.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Detail/SettingsOwner.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene::environment {

//! What an author says about a local fog volume.
struct LocalFogVolumeSettings {
  bool enabled = true;
  float radial_fog_extinction = 1.0F;
  float height_fog_extinction = 1.0F;
  float height_fog_falloff = 1000.0F;
  float height_fog_offset = 0.0F;
  float fog_phase_g = 0.2F;
  Vec3 fog_albedo { 1.0F, 1.0F, 1.0F };
  Vec3 fog_emissive { 0.0F, 0.0F, 0.0F };
  int sort_priority = 0;

  auto operator==(const LocalFogVolumeSettings&) const -> bool = default;
};

//! Why these settings are not valid; empty when they are.
OXGN_SCN_NDAPI auto ValidateSettings(const LocalFogVolumeSettings& settings)
  -> std::optional<EditError>;

//! Node-attached local fog volume authoring component.
/*!
 It is read here, and set through `SceneNode::GetLocalFog()`.
*/
class LocalFogVolume final
  : public Component,
    public detail::SettingsOwner<LocalFogVolumeSettings, detail::NotNoted> {
  OXYGEN_COMPONENT(LocalFogVolume)
  OXYGEN_COMPONENT_REQUIRES(detail::TransformComponent)
  OXYGEN_COMPONENT_LISTED

public:
  static constexpr float kBaseVolumeRadiusMeters = 5.0F;

  LocalFogVolume() = default;
  explicit LocalFogVolume(const LocalFogVolumeSettings& settings)
    : SettingsOwner(settings)
  {
  }

  ~LocalFogVolume() override = default;

  LocalFogVolume(const LocalFogVolume&) = default;
  LocalFogVolume(LocalFogVolume&&) = default;
  // To assign would go around the interface of the node.
  auto operator=(const LocalFogVolume&) -> LocalFogVolume& = delete;
  auto operator=(LocalFogVolume&&) -> LocalFogVolume& = delete;

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<LocalFogVolume>(*this);
  }

  [[nodiscard]] auto IsEnabled() const noexcept -> bool
  {
    return GetSettings().enabled;
  }

  [[nodiscard]] auto GetRadialFogExtinction() const noexcept -> float
  {
    return GetSettings().radial_fog_extinction;
  }

  [[nodiscard]] auto GetHeightFogExtinction() const noexcept -> float
  {
    return GetSettings().height_fog_extinction;
  }

  [[nodiscard]] auto GetHeightFogFalloff() const noexcept -> float
  {
    return GetSettings().height_fog_falloff;
  }

  [[nodiscard]] auto GetHeightFogOffset() const noexcept -> float
  {
    return GetSettings().height_fog_offset;
  }

  [[nodiscard]] auto GetFogPhaseG() const noexcept -> float
  {
    return GetSettings().fog_phase_g;
  }

  [[nodiscard]] auto GetFogAlbedo() const noexcept -> const Vec3&
  {
    return GetSettings().fog_albedo;
  }

  [[nodiscard]] auto GetFogEmissive() const noexcept -> const Vec3&
  {
    return GetSettings().fog_emissive;
  }

  [[nodiscard]] auto GetSortPriority() const noexcept -> int
  {
    return GetSettings().sort_priority;
  }
};

} // namespace oxygen::scene::environment
