//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <functional>
#include <optional>
#include <vector>

#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>

namespace oxygen::scene {

namespace {

  auto ResolveWorldRotation(const Scene& scene_ref, const SceneNodeImpl& node)
    -> glm::quat
  {
    const auto& transform = node.GetComponent<detail::TransformComponent>();
    const auto ignore_parent = node.GetFlags().GetEffectiveValue(
      SceneNodeFlags::kIgnoreParentTransform);
    auto rotation = transform.GetLocalRotation();
    if (const auto parent = node.AsGraphNode().GetParent();
      parent.IsValid() && !ignore_parent) {
      rotation
        = ResolveWorldRotation(scene_ref, scene_ref.GetNodeImplRef(parent))
        * rotation;
    }
    return rotation;
  }

  auto ComputeEmittedRayDirectionWs(
    const Scene& scene_ref, const SceneNodeImpl& node) -> glm::vec3
  {
    const auto direction
      = ResolveWorldRotation(scene_ref, node) * space::node::Forward;
    const auto length_sq = glm::dot(direction, direction);
    if (length_sq <= math::EpsilonDirection) {
      return space::node::Forward;
    }
    return glm::normalize(direction);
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
      if (node.IsVisible() && light.Common().affects_world) {
        known_lights_.push_back(KnownLight {
          .node = handle,
          .slot = light.GetAtmosphereLightSlot(),
          .emitted_ray_direction_ws = ComputeEmittedRayDirectionWs(scene, node),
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
