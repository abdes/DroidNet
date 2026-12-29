//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <functional>
#include <optional>
#include <vector>

#include <glm/ext/vector_float3.hpp>
#include <glm/gtc/quaternion.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/NodeHandle.h>

namespace oxygen::scene {

namespace {

  auto EmittedRayDirectionOf(const detail::TransformComponent& transform)
    -> glm::vec3
  {
    return transform.GetWorldRotation() * space::node::Forward;
  }

} // namespace

ResolvedDirectionalLightView::ResolvedDirectionalLightView(
  const scene::NodeHandle node_handle, const SceneNodeImpl& node,
  const DirectionalLight& light,
  const glm::vec3& emitted_ray_direction_ws) noexcept
  : node_handle_(node_handle)
  , node_(std::cref(node))
  , light_(std::cref(light))
  , emitted_ray_direction_ws_(emitted_ray_direction_ws)
{
}

auto DirectionalLightResolver::ResolvePrimarySun() const
  -> std::optional<ResolvedDirectionalLightView>
{
  return FindInSlot(AtmosphereLightSlot::kPrimary);
}

auto DirectionalLightResolver::ResolveSecondarySun() const
  -> std::optional<ResolvedDirectionalLightView>
{
  return FindInSlot(AtmosphereLightSlot::kSecondary);
}

auto DirectionalLightResolver::ResolveAtmosphereLights() const
  -> AtmosphereLights
{
  return { ResolvePrimarySun(), ResolveSecondarySun() };
}

auto DirectionalLightResolver::ResolveDirectionalLights() const
  -> std::vector<ResolvedDirectionalLightView>
{
  auto lights = std::vector<ResolvedDirectionalLightView> {};
  for (const auto& known : KnownLights()) {
    if (auto light = Find(known)) {
      lights.push_back(*light);
    }
  }
  return lights;
}

auto DirectionalLightResolver::KnownLights() const
  -> const std::vector<KnownLight>&
{
  const auto& scene = scene_.get();
  const auto revision = scene.GetLightRevision<DirectionalLight>();
  if (seen_ == revision) {
    return known_lights_;
  }
  known_lights_.clear();
  scene.ForEachNodeWith<DirectionalLight>(
    [&](const NodeHandle& handle, const SceneNodeImpl& node,
      const DirectionalLight& light) -> void {
      // TODO(post-v0.1, EV01-LIGHT-SKY-ONLY): Authored sky-only contribution
      // needs explicit destination semantics; affects_world remains the
      // master gate. Scope:
      // ROADMAP.md#ev01-light-sky-only
      const auto& transform = node.GetComponent<detail::TransformComponent>();
      // A light that no update has seen yet has no place in the world.
      if (transform.HasWorldTransform() && node.IsVisible()
        && light.Common().affects_world) {
        known_lights_.push_back(KnownLight {
          .node = handle,
          .slot = light.GetAtmosphereLightSlot(),
          .emitted_ray_direction_ws = EmittedRayDirectionOf(transform),
        });
      }
    });
  seen_ = revision;
  return known_lights_;
}

auto DirectionalLightResolver::Find(const KnownLight& known) const
  -> std::optional<ResolvedDirectionalLightView>
{
  const auto node = scene_.get().TryGetNodeImpl(known.node);
  if (node == nullptr || !node->HasComponent<DirectionalLight>()) {
    return std::nullopt;
  }
  return ResolvedDirectionalLightView { known.node, *node,
    node->GetComponent<DirectionalLight>(), known.emitted_ray_direction_ws };
}

auto DirectionalLightResolver::FindInSlot(const AtmosphereLightSlot slot) const
  -> std::optional<ResolvedDirectionalLightView>
{
  const auto& lights = KnownLights();
  const auto known = std::ranges::find(lights, slot, &KnownLight::slot);
  return known != lights.end() ? Find(*known) : std::nullopt;
}

} // namespace oxygen::scene
