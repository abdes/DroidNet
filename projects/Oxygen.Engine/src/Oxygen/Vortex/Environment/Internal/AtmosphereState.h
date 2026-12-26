//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include <glm/vec3.hpp>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Environment/Internal/AtmosphereLightState.h>
#include <Oxygen/Vortex/Environment/Types/EnvironmentViewProducts.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::environment::internal {

//! Sky Sphere inputs that a captured-scene sky light reads.
/*!
 Lighting captures the imported radiance: the cubemap texels or the solid
 color, with the rotation applied. The Sky Sphere's intensity and tint scale the
 display only, so they are not part of this model.
*/
struct SkySphereCaptureModel {
  bool enabled { false };
  bool solid_color { false };
  content::ResourceKey cubemap_resource {};
  glm::vec3 solid_color_rgb { 0.0F, 0.0F, 0.0F };
  float rotation_radians { 0.0F };
  //! Calibrated upward illuminance; zero keeps the imported radiance.
  float illuminance_lux { 0.0F };
};

struct StableAtmosphereState {
  environment::EnvironmentViewProducts view_products {};
  SkySphereCaptureModel sky_sphere {};
  std::array<scene::NodeHandle, environment::kAtmosphereLightSlotCount>
    capture_light_nodes {};
  std::uint64_t authored_hash { 0U };
  std::uint64_t atmosphere_revision { 0U };
  std::uint64_t light_revision { 0U };
  std::uint64_t stable_revision { 0U };
  scene::AuthoredRevision authored_revision;
};

//! Capture input identity, excluding surface gains and view-only visibility.
[[nodiscard]] OXGN_VRTX_API auto HashSkyCaptureInputs(
  const StableAtmosphereState& state) -> std::uint64_t;

class AtmosphereState {
public:
  [[nodiscard]] auto Update(const scene::Scene& scene,
    const ResolvedAtmosphereLightState& light_state) -> bool;
  auto Reset() -> void;

  [[nodiscard]] auto GetState() const noexcept -> const StableAtmosphereState&
  {
    return state_;
  }

private:
  //! What the state was made from.
  struct Source {
    scene::Scene::LifetimeId scene;
    scene::EnvironmentRevision atmosphere;
    scene::EnvironmentRevision fog;
    scene::EnvironmentRevision sky_light;
    scene::EnvironmentRevision sky_sphere;
    std::uint64_t lights { 0U };

    auto operator==(const Source&) const -> bool = default;
  };

  std::optional<Source> source_;
  StableAtmosphereState state_ {};
  std::uint64_t stable_hash_ { 0U };
};

} // namespace oxygen::vortex::environment::internal
