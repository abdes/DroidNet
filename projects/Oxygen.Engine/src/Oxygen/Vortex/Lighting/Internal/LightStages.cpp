//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <ranges>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Lighting/Internal/ActiveLights.h>
#include <Oxygen/Vortex/Lighting/Internal/LightEvaluationRecords.h>
#include <Oxygen/Vortex/Lighting/Internal/LightRows.h>
#include <Oxygen/Vortex/Lighting/Internal/LightStages.h>
#include <Oxygen/Vortex/Lighting/Internal/PreparedLights.h>
#include <Oxygen/Vortex/Types/ChangedRows.h>
#include <Oxygen/Vortex/Types/LightFlags.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::lighting::internal {

namespace {

  using scene::PointLight;
  using scene::SpotLight;
  using scene::detail::TransformComponent;

  auto WorldRotationOf(
    const scene::Scene& scene, const scene::SceneNodeImpl& node) -> glm::quat
  {
    const auto& transform = node.GetComponent<TransformComponent>();
    const auto ignores_parent = node.GetFlags().GetEffectiveValue(
      scene::SceneNodeFlags::kIgnoreParentTransform);
    const auto rotation = transform.GetLocalRotation();
    const auto parent = node.AsGraphNode().GetParent();
    return parent.IsValid() && !ignores_parent
      ? WorldRotationOf(scene, scene.GetNodeImplRef(parent)) * rotation
      : rotation;
  }

  auto WorldDirectionOf(
    const scene::Scene& scene, const scene::SceneNodeImpl& node) -> glm::vec3
  {
    const auto direction = WorldRotationOf(scene, node) * space::node::Forward;
    return glm::dot(direction, direction) > math::EpsilonDirection
      ? glm::normalize(direction)
      : space::node::Forward;
  }

  //! What both kinds of light have.
  auto ReadCommon(const OutdatedLight& outdated,
    const scene::CommonLightProperties& common) -> LocalLight
  {
    return {
      .source_node = outdated.handle,
      .kind = outdated.kind,
      .position
      = outdated.node->GetComponent<TransformComponent>().GetWorldPosition(),
      .color = common.color_rgb,
      .exposure_compensation_ev = common.exposure_compensation_ev,
      .flags = (common.casts_shadows ? kLocalLightFlagCastsShadows : 0U)
        | (common.shadow.contact_shadows ? kLightFlagContactShadows : 0U),
      .shadow_bias = common.shadow.bias,
      .shadow_normal_bias = common.shadow.normal_bias,
      .shadow_resolution_hint = common.shadow.resolution_hint,
    };
  }

  auto ReadPoint(const OutdatedLight& outdated) -> LocalLight
  {
    const auto& point = outdated.node->GetComponent<PointLight>();
    auto light = ReadCommon(outdated, point.Common());
    light.range = point.GetRange();
    light.luminous_flux_lm = point.GetLuminousFluxLm();
    light.source_radius = point.GetSourceRadius();
    // It shines the same in all directions.
    light.direction = space::move::Forward;
    return light;
  }

  auto ReadSpot(const scene::Scene& scene, const OutdatedLight& outdated)
    -> LocalLight
  {
    const auto& spot = outdated.node->GetComponent<SpotLight>();
    auto light = ReadCommon(outdated, spot.Common());
    light.range = spot.GetRange();
    light.luminous_flux_lm = spot.GetLuminousFluxLm();
    light.source_radius = spot.GetSourceRadius();
    light.direction = WorldDirectionOf(scene, *outdated.node);
    light.inner_cone_half_angle_radians = spot.GetInnerConeAngleRadians();
    light.outer_cone_half_angle_radians = spot.GetOuterConeAngleRadians();
    return light;
  }

  auto Shines(const OutdatedLight& outdated, const LocalLight& light) -> bool
  {
    const auto& common = outdated.kind == LocalLightKind::kPoint
      ? outdated.node->GetComponent<PointLight>().Common()
      : outdated.node->GetComponent<SpotLight>().Common();
    return outdated.node->IsVisible() && common.affects_world
      && light.range > 0.0F;
  }

  auto SphereOf(const LocalLight& light) -> glm::vec4
  {
    return { light.position, light.range };
  }

} // namespace

auto LightPreFilter(const scene::Scene& scene, const PreparedLights& prepared)
  -> OutdatedLights
{
  auto outdated = OutdatedLights {};
  const auto by_node = prepared.ByNodeIndex();
  auto met = std::vector<bool>(by_node.size());
  const auto compare =
    [&](const scene::NodeHandle& handle, const scene::SceneNodeImpl& node,
      const LocalLightKind kind, const scene::LightRevision revision) -> void {
    const auto* const known = prepared.Find(handle);
    if (known != nullptr) {
      met.at(handle.Index()) = true;
      if (known->kind == kind && known->revision == revision) {
        return;
      }
    }
    if (revision == scene::LightRevision {} || node.IsTransformDirty()) {
      outdated.some_wait = true;
      return;
    }
    outdated.different.push_back({
      .handle = handle,
      .node = observer_ptr { &node },
      .kind = kind,
      .revision = revision,
    });
  };
  scene.ForEachNodeWith<PointLight>(
    [&](const scene::NodeHandle& handle, const scene::SceneNodeImpl& node,
      const PointLight& light) -> void {
      compare(handle, node, LocalLightKind::kPoint, light.GetRevision());
    });
  scene.ForEachNodeWith<SpotLight>(
    [&](const scene::NodeHandle& handle, const scene::SceneNodeImpl& node,
      const SpotLight& light) -> void {
      compare(handle, node, LocalLightKind::kSpot, light.GetRevision());
    });
  for (const auto& [known, was_met] : std::views::zip(by_node, met)) {
    if (known.node.IsValid() && !was_met) {
      outdated.gone.push_back(known);
    }
  }
  return outdated;
}

auto LightResolveStage(const scene::Scene& scene,
  const OutdatedLights& outdated, PreparedLights& prepared, LightRows& rows,
  ActiveLights& active, ChangedRows<LightIndex>& changed) -> void
{
  // A new node can be where one was that is gone.
  for (const auto& gone : outdated.gone) {
    const auto index = gone.row.index;
    changed.push_back({
      .index = index,
      .sphere_before = SphereOf(rows.OnCpu()[index.get()]),
    });
    active.Set(index, false);
    rows.Release(gone.row);
    prepared.Remove(gone.node);
  }

  for (const auto& now : outdated.different) {
    const auto* const known = prepared.Find(now.handle);
    const auto row = known != nullptr ? known->row : rows.Add();
    changed.push_back({
      .index = row.index,
      .sphere_before = known != nullptr
        ? std::optional { SphereOf(rows.OnCpu()[row.index.get()]) }
        : std::nullopt,
    });

    const auto light = now.kind == LocalLightKind::kPoint
      ? ReadPoint(now)
      : ReadSpot(scene, now);
    const auto record = ResolveLocalLightRecord(light, row.index);
    rows.Write(
      row.index, light, record ? std::optional { *record } : std::nullopt);
    const auto shines = Shines(now, light);
    active.Set(row.index, shines);
    prepared.Put({
      .node = now.handle,
      .row = row,
      .kind = now.kind,
      .revision = now.revision,
      .is_active = shines,
      .error = record ? std::nullopt : std::optional { record.error() },
    });
  }
}

} // namespace oxygen::vortex::lighting::internal
