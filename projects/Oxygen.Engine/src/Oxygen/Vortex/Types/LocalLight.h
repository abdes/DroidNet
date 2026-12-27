//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <span>

#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>

namespace oxygen::vortex {

enum class LocalLightKind : std::uint8_t {
  kPoint = 0U,
  kSpot = 1U,
};

//! A point or spot light as it was authored, at its place in the world.
struct LocalLight {
  scene::NodeHandle source_node;
  LocalLightKind kind { LocalLightKind::kPoint };

  glm::vec3 position { 0.0F };
  float range { 0.0F };

  glm::vec3 color { 1.0F, 1.0F, 1.0F };
  float luminous_flux_lm { 0.0F };
  float exposure_compensation_ev { 0.0F };

  glm::vec3 direction { 0.0F, -1.0F, 0.0F };

  float inner_cone_half_angle_radians {
    scene::SpotLightSettings::kDefaultInnerConeAngle,
  };
  float outer_cone_half_angle_radians {
    scene::SpotLightSettings::kDefaultOuterConeAngle,
  };
  float source_radius { 0.0F };
  std::uint32_t flags { 0U };

  float shadow_bias { 0.0F };
  float shadow_normal_bias { 0.02F };
  scene::ShadowResolutionHint shadow_resolution_hint {
    scene::ShadowResolutionHint::kMedium,
  };

  auto operator==(const LocalLight&) const -> bool = default;
};

//! Another one whenever something of any light is different. Zero is none.
using LocalLightsRevision = NamedType<std::uint64_t,
  struct LocalLightsRevisionTag, Comparable, Printable, DefaultInitialized>;

//! The point and spot lights of a scene that shine now.
struct LocalLights {
  //! Those of all lights, also of those that are off, at their
  //! `LocalLightIndex`.
  std::span<const LocalLight> rows;
  std::span<const LocalLightIndex> active;
  LocalLightsRevision revision;

  [[nodiscard]] auto At(const LocalLightIndex light) const -> const LocalLight&
  {
    return rows[light.get()];
  }
};

} // namespace oxygen::vortex
