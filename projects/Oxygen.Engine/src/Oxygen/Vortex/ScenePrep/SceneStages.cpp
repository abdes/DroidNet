//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <ranges>
#include <span>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Transforms/IsFinite.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

namespace {

  using scene::detail::RenderableComponent;
  using scene::detail::TransformComponent;

  auto HasSamePlace(
    const PreparedShape& known, const RenderableComponent& shape) -> bool
  {
    return known.place == shape.GetPlaceRevision()
      && known.start == shape.GetStartRevision();
  }

  //! Whether the update of the scene has seen the shape as it is now.
  auto IsUpdated(
    const scene::SceneNodeImpl& node, const RenderableComponent& shape) -> bool
  {
    return shape.GetPlaceRevision() != scene::PlaceRevision {}
    && !node.IsTransformDirty();
  }

  // TODO(post-v0.1, EV01-SHADOW-HIDDEN): Add an authored hidden-shadow mode. A
  // hidden node casts no shadow; one that no camera sees does, and that is not
  // an authored mode. Scope:
  // ROADMAP.md#ev01-shadow-hidden
  auto IsShown(const OutdatedShape& outdated) -> bool
  {
    return outdated.node->GetFlags().GetEffectiveValue(
             scene::SceneNodeFlags::kVisible)
      && outdated.shape->GetGeometry() != nullptr;
  }

  //! The place of the shape is another one. Decides about its last place.
  auto ChangePlace(const SceneFrame& frame, const PreparedShape* const known,
    const RenderableComponent& shape, ShapeOnCpu& row) -> PlaceChange
  {
    const auto had_motion_this_frame = row.moved == frame.number;
    row.moved = frame.number;
    const auto starts_anew = known == nullptr || !known->place.has_value()
      || known->start != shape.GetStartRevision() || !known->shown
      || !frame.follows_last || row.started == frame.number;
    row.in_motion = !starts_anew;
    if (starts_anew) {
      row.started = frame.number;
      return PlaceChange::kReset;
    }
    return had_motion_this_frame ? PlaceChange::kCorrect : PlaceChange::kMove;
  }

} // namespace

auto ExtractionPreFilter(
  const scene::Scene& scene, const PreparedShapes& prepared) -> OutdatedShapes
{
  auto outdated = OutdatedShapes {};
  const auto by_node = prepared.ByNodeIndex();
  auto met = std::vector<bool>(by_node.size());
  scene.ForEachNodeWith<RenderableComponent>(
    [&](const scene::NodeHandle& handle, const scene::SceneNodeImpl& node,
      const RenderableComponent& shape) -> void {
      const auto* const known = prepared.Find(handle);
      if (known != nullptr) {
        met.at(handle.Index()) = true;
      }
      if (known != nullptr && known->look == shape.GetLookRevision()
        && HasSamePlace(*known, shape)) {
        return;
      }
      if (!IsUpdated(node, shape)) {
        outdated.some_wait = true;
        return;
      }
      outdated.different.push_back({
        .handle = handle,
        .node = observer_ptr { &node },
        .shape = observer_ptr { &shape },
      });
    });
  for (const auto& [known, was_met] : std::views::zip(by_node, met)) {
    if (known.node.IsValid() && !was_met) {
      outdated.gone.push_back(known);
    }
  }
  return outdated;
}

auto TransformResolveStage(const SceneFrame& frame,
  const OutdatedShapes& outdated,
  const std::span<const ChangedRow<ShapeIndex>> changed_last,
  PreparedShapes& prepared, ShapeRows& rows, ChangedRows<ShapeIndex>& changed)
  -> std::vector<PlaceWrite>
{
  auto writes = std::vector<PlaceWrite> {};
  // A new node can be where one was that is gone.
  for (const auto& gone : outdated.gone) {
    changed.push_back({
      .index = gone.row.index,
      .sphere_before = rows.At(gone.row.index).sphere,
    });
    rows.Release(gone.row);
    prepared.Remove(gone.node);
  }

  for (const auto& now : outdated.different) {
    const auto& shape = *now.shape;
    const auto* const known = prepared.Find(now.handle);
    const auto row
      = known != nullptr ? known->row : rows.Add({ .node = now.handle });
    auto& on_cpu = rows.At(row.index);
    changed.push_back({
      .index = row.index,
      .sphere_before
      = known != nullptr ? std::optional { on_cpu.sphere } : std::nullopt,
    });
    on_cpu.sphere = shape.GetWorldBoundingSphere(std::nullopt);

    if (known == nullptr || !HasSamePlace(*known, shape)) {
      const auto& world
        = now.node->GetComponent<TransformComponent>().GetWorldMatrix();
      DCHECK_F(transforms::IsFinite(world), "'{}' is at no place that exists",
        now.node->GetName());
      writes.push_back({
        .shape = row.index,
        .change = ChangePlace(frame, known, shape, on_cpu),
        .world = world,
      });
    }
    prepared.Put({
      .node = now.handle,
      .row = row,
      .look = shape.GetLookRevision(),
      .place = shape.GetPlaceRevision(),
      .start = shape.GetStartRevision(),
      .shown = IsShown(now),
    });
  }

  for (const auto& last : changed_last) {
    auto& on_cpu = rows.At(last.index);
    if (on_cpu.in_motion && on_cpu.moved != frame.number) {
      on_cpu.in_motion = false;
      writes.push_back({ .shape = last.index, .change = PlaceChange::kRest });
    }
  }
  return writes;
}

auto UpdateLodInputs(const OutdatedShapes& outdated,
  const PreparedShapes& prepared, const ShapeRows& rows, LodInputs& lod_inputs)
  -> void
{
  for (const auto& gone : outdated.gone) {
    lod_inputs.Remove(gone.row.index);
  }
  for (const auto& now : outdated.different) {
    const auto* const known = prepared.Find(now.handle);
    CHECK_F(known != nullptr, "the shape has no row yet");
    lod_inputs.Put(known->row.index, rows.At(known->row.index).sphere,
      scene::MakeLodBorders(
        now.shape->GetLodPolicy(), now.shape->EffectiveLodCount()));
  }
}

} // namespace oxygen::vortex::sceneprep
