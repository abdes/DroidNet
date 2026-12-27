//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include <glm/vec3.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {
class DirectionalLight;
class Scene;
class SceneNodeImpl;
enum class AtmosphereLightSlot : std::uint8_t;

class ResolvedDirectionalLightView final {
public:
  OXGN_SCN_API ResolvedDirectionalLightView(NodeHandle node_handle,
    const SceneNodeImpl& node, const DirectionalLight& light,
    const glm::vec3& emitted_ray_direction_ws) noexcept;

  [[nodiscard]] auto NodeHandle() const noexcept -> scene::NodeHandle
  {
    return node_handle_;
  }

  [[nodiscard]] auto Node() const noexcept -> const SceneNodeImpl&
  {
    return node_.get();
  }

  [[nodiscard]] auto Light() const noexcept -> const DirectionalLight&
  {
    return light_.get();
  }

  [[nodiscard]] auto EmittedRayDirectionWs() const noexcept -> glm::vec3
  {
    return emitted_ray_direction_ws_;
  }

  //! The opposite of the emitted ray: from the receiver toward the light.
  [[nodiscard]] auto DirectionToLightWs() const noexcept -> glm::vec3
  {
    return -emitted_ray_direction_ws_;
  }

private:
  scene::NodeHandle node_handle_;
  std::reference_wrapper<const SceneNodeImpl> node_;
  std::reference_wrapper<const DirectionalLight> light_;
  glm::vec3 emitted_ray_direction_ws_ { 0.0F, -1.0F, 0.0F };
};

//! Knows which directional lights of a scene shine, which of them are the sun
//! and the moon, and in which direction.
/*!
 It is right after the update of the scene. Before it, one gets the lights of
 the last picture. Whoever asks makes it compare the revision of the directional
 lights, and it looks at them again only when that is another one.

 What it gives out is only for the moment. A light that was destroyed since the
 update is not found.
*/
class DirectionalLightResolver final {
public:
  //! The lights of the sky: the primary one, and the secondary one.
  using AtmosphereLights
    = std::array<std::optional<ResolvedDirectionalLightView>, 2>;

  explicit DirectionalLightResolver(const Scene& scene) noexcept
    : scene_(scene)
  {
  }
  ~DirectionalLightResolver() = default;

  OXYGEN_MAKE_NON_COPYABLE(DirectionalLightResolver)
  OXYGEN_MAKE_NON_MOVABLE(DirectionalLightResolver)

  OXGN_SCN_NDAPI auto ResolvePrimarySun() const
    -> std::optional<ResolvedDirectionalLightView>;
  OXGN_SCN_NDAPI auto ResolveSecondarySun() const
    -> std::optional<ResolvedDirectionalLightView>;
  OXGN_SCN_NDAPI auto ResolveAtmosphereLights() const -> AtmosphereLights;
  OXGN_SCN_NDAPI auto ResolveDirectionalLights() const
    -> std::vector<ResolvedDirectionalLightView>;

private:
  struct KnownLight {
    NodeHandle node;
    AtmosphereLightSlot slot;
    glm::vec3 emitted_ray_direction_ws;
  };

  [[nodiscard]] auto KnownLights() const -> const std::vector<KnownLight>&;
  [[nodiscard]] auto Find(const KnownLight& known) const
    -> std::optional<ResolvedDirectionalLightView>;
  [[nodiscard]] auto FindInSlot(AtmosphereLightSlot slot) const
    -> std::optional<ResolvedDirectionalLightView>;

  std::reference_wrapper<const Scene> scene_;
  mutable std::vector<KnownLight> known_lights_;
  //! That of the known lights.
  mutable LightRevision seen_;
};

} // namespace oxygen::scene
