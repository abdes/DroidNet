//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/matrix.hpp>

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
#include <Oxygen/Vortex/Resources/ResidentMaterials.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

namespace {

  using resources::ResidentMaterials;
  using resources::ResidentMeshes;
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

  auto CastsShadow(const OutdatedShape& outdated) -> bool
  {
    return IsShown(outdated)
      && outdated.node->GetFlags().GetEffectiveValue(
        scene::SceneNodeFlags::kCastsShadows);
  }

  //! The place of the shape is another one. Decides about its last place.
  auto ChangePlace(const SceneFrame& frame, const PreparedShape& known,
    const RenderableComponent& shape, ShapeOnCpu& row) -> PlaceChange
  {
    const auto had_motion_this_frame = row.moved == frame.number;
    row.moved = frame.number;
    const auto starts_anew = !known.place.has_value()
      || known.start != shape.GetStartRevision() || !known.shown
      || !frame.follows_last || row.started == frame.number;
    row.in_motion = !starts_anew;
    if (starts_anew) {
      row.started = frame.number;
      return PlaceChange::kReset;
    }
    return had_motion_this_frame ? PlaceChange::kCorrect : PlaceChange::kMove;
  }

  auto IsRight(const PreparedShape& shape, const PreparedLod& lod,
    const ResidentMeshes& meshes, const ResidentMaterials& materials) -> bool
  {
    const auto mesh = meshes.Find(lod.mesh);
    return lod.look == shape.look && lod.mirrored == shape.mirrored
      && mesh != nullptr && mesh->revision == lod.mesh_revision
      && std::ranges::all_of(lod.draws, [&](const PreparedDraw& draw) -> bool {
           return materials.Contains(draw.material);
         });
  }

  auto HasOtherHoles(
    const PreparedDraw& draw, const ResidentMaterials& materials) -> bool
  {
    return draw.holes != MaterialRevision {}
    && draw.holes != materials.RevisionOf(draw.material);
  }

  auto ReleaseDraws(const PreparedLod& lod, DrawRows& draws, DrawBins& bins)
    -> void
  {
    for (const auto& draw : lod.draws) {
      bins.Remove(draw.row.index);
      draws.Release(draw.row);
    }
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
      const auto is_different = known == nullptr
        || known->look != shape.GetLookRevision()
        || !HasSamePlace(*known, shape);
      const auto has_other_effects
        = known != nullptr && known->effects != shape.GetEffectRevision();
      if (!is_different && !has_other_effects) {
        return;
      }
      if (!IsUpdated(node, shape)) {
        outdated.some_wait = true;
        return;
      }
      const auto now = OutdatedShape {
        .handle = handle,
        .node = observer_ptr { &node },
        .shape = observer_ptr { &shape },
      };
      if (is_different) {
        outdated.different.push_back(now);
      }
      if (has_other_effects) {
        outdated.with_other_effects.push_back(now);
      }
    });
  for (const auto& [known, was_met] : std::views::zip(by_node, met)) {
    if (known.node.IsValid() && !was_met) {
      outdated.gone.push_back(known);
    }
  }
  return outdated;
}

auto DeformationPreFilter(const std::span<const DeformedShape> deformed,
  const std::span<const scene::NodeHandle> deformed_last)
  -> std::vector<DeformedShape>
{
  auto found = std::vector(deformed.begin(), deformed.end());
  for (const auto& node : deformed_last) {
    if (!std::ranges::contains(deformed, node, &DeformedShape::node)) {
      found.push_back({ .node = node, .moves = true });
    }
  }
  return found;
}

auto TransformResolveStage(const SceneFrame& frame,
  const OutdatedShapes& outdated,
  const std::span<const ChangedShape> changed_last, PreparedShapes& prepared,
  ShapeRows& rows, ChangedShapes& changed) -> std::vector<PlaceWrite>
{
  auto writes = std::vector<PlaceWrite> {};
  // A new node can be where one was that is gone.
  for (const auto& gone : outdated.gone) {
    changed.Add({
      .index = gone.row.index,
      .caster_before = CasterOf(rows.At(gone.row.index)),
    });
    rows.Release(gone.row);
    prepared.Remove(gone.node);
  }

  for (const auto& now : outdated.different) {
    const auto& shape = *now.shape;
    if (prepared.Find(now.handle) == nullptr) {
      prepared.Add({
        .node = now.handle,
        .row = rows.Add({ .node = now.handle }),
      });
    }
    const auto& known = *prepared.Find(now.handle);
    const auto index = known.row.index;
    auto& on_cpu = rows.At(index);
    const auto caster_before = CasterOf(on_cpu);
    const auto& transform = now.node->GetComponent<TransformComponent>();
    const auto drawn = transform.FindDrawnPlace();
    on_cpu.sphere = drawn != nullptr
      ? shape.ComputeBoundingSphereAt(drawn->matrix, std::nullopt)
      : shape.GetWorldBoundingSphere(std::nullopt);
    on_cpu.casts_shadow = CastsShadow(now);
    on_cpu.has_moved = on_cpu.has_moved
      || (known.place.has_value() && known.place != shape.GetPlaceRevision());
    changed.Add({
      .index = index,
      .caster_before = caster_before,
      .caster_now = CasterOf(on_cpu),
    });

    auto mirrored = known.mirrored;
    if (!HasSamePlace(known, shape)) {
      const auto& world = transform.GetDrawnPlace().matrix;
      DCHECK_F(transforms::IsFinite(world), "'{}' is at no place that exists",
        now.node->GetName());
      writes.push_back({
        .shape = index,
        .change = ChangePlace(frame, known, shape, on_cpu),
        .has_moved = on_cpu.has_moved ? 1U : 0U,
        .world = world,
      });
      mirrored = glm::determinant(glm::mat3 { world }) < 0.0F;
    }
    prepared.Change(now.handle, [&](PreparedShape& known_now) -> void {
      known_now.look = shape.GetLookRevision();
      known_now.effects = shape.GetEffectRevision();
      known_now.place = shape.GetPlaceRevision();
      known_now.start = shape.GetStartRevision();
      known_now.shown = IsShown(now);
      known_now.mirrored = mirrored;
    });
  }

  auto first_deformed = std::vector<ShapeIndex> {};
  for (const auto& deformed : outdated.deformed) {
    const auto* const shape = prepared.Find(deformed.node);
    if (shape == nullptr) {
      continue;
    }
    auto& on_cpu = rows.At(shape->row.index);
    if (!deformed.moves && on_cpu.swing == deformed.swing) {
      continue;
    }
    const auto caster_before = CasterOf(on_cpu);
    on_cpu.swing = deformed.swing;
    if (!std::exchange(on_cpu.has_moved, true)) {
      first_deformed.push_back(shape->row.index);
    }
    changed.Add({
      .index = shape->row.index,
      .caster_before = caster_before,
      .caster_now = CasterOf(on_cpu),
    });
  }

  for (const auto& last : changed_last) {
    auto& on_cpu = rows.At(last.index);
    if (on_cpu.in_motion && on_cpu.moved != frame.number) {
      on_cpu.in_motion = false;
      writes.push_back({
        .shape = last.index,
        .change = PlaceChange::kRest,
        .has_moved = 1U,
      });
    }
  }
  for (const auto index : first_deformed) {
    // Its row can be written already, since its place is another one too.
    const auto written = std::ranges::find(writes, index, &PlaceWrite::shape);
    if (written != writes.end()) {
      written->has_moved = 1U;
    } else {
      writes.push_back({
        .shape = index,
        .change = PlaceChange::kKeep,
        .has_moved = 1U,
      });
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

auto UpdateEffects(const std::span<const OutdatedShape> shapes,
  const ShapeRows& rows, PreparedShapes& prepared, DrawRows& draws,
  ChangedShapes& changed) -> std::vector<scene::NodeHandle>
{
  auto outdated = std::vector<scene::NodeHandle> {};
  for (const auto& now : shapes) {
    auto has_other_rows = false;
    auto has_other_shadow = false;
    prepared.Change(now.handle, [&](PreparedShape& known) -> void {
      known.effects = now.shape->GetEffectRevision();
      for (auto& lod : known.lods) {
        for (const auto& draw : lod.draws) {
          const auto& on_cpu = draws.At(draw.row.index);
          const auto step = ShadowStepOf(on_cpu.effect.opacity);
          const auto effect
            = now.shape->GetSubmeshEffect(lod.lod, on_cpu.part.submesh);
          if (!draws.ChangeEffect(draw.row.index, effect)) {
            // Its draws are made anew, and tell of the shadow themselves.
            lod.look = {};
            has_other_rows = true;
            continue;
          }
          has_other_shadow = has_other_shadow
            || (on_cpu.passes.IsSet(PassMaskBit::kShadowCaster)
              && ShadowStepOf(effect.opacity) != step);
        }
      }
    });
    if (has_other_rows) {
      outdated.push_back(now.handle);
    }
    if (has_other_shadow) {
      const auto index = prepared.Find(now.handle)->row.index;
      const auto caster = CasterOf(rows.At(index));
      changed.Add({
        .index = index,
        .caster_before = caster,
        .caster_now = caster,
      });
    }
  }
  return outdated;
}

auto ReleaseGoneDraws(const std::span<const PreparedShape> gone,
  DrawRows& draws, DrawBins& bins) -> void
{
  for (const auto& shape : gone) {
    for (const auto& lod : shape.lods) {
      ReleaseDraws(lod, draws, bins);
    }
  }
}

auto DrawsPreFilter(const std::span<const scene::NodeHandle> nodes,
  const ShapeRows& shapes, const ResidentMeshes& meshes,
  const ResidentMaterials& materials, PreparedShapes& prepared, DrawBins& bins,
  ChangedShapes& changed) -> std::vector<scene::NodeHandle>
{
  auto outdated = std::vector<scene::NodeHandle> {};
  for (const auto& node : nodes) {
    const auto* const shape = prepared.Find(node);
    CHECK_F(shape != nullptr, "the shape has no row yet");
    if (!shape->shown) {
      // Its draws keep their rows, for when it is shown again.
      for (const auto& draw : shape->lods
          | std::views::transform(&PreparedLod::draws) | std::views::join) {
        bins.Remove(draw.row.index);
      }
      continue;
    }

    const auto has_other_holes
      = std::ranges::any_of(shape->lods, [&](const PreparedLod& lod) -> bool {
          return std::ranges::any_of(
            lod.draws, [&](const PreparedDraw& draw) -> bool {
              return HasOtherHoles(draw, materials);
            });
        });
    if (has_other_holes) {
      prepared.Change(node, [&](PreparedShape& now) -> void {
        for (auto& draw : now.lods | std::views::transform(&PreparedLod::draws)
            | std::views::join) {
          if (HasOtherHoles(draw, materials)) {
            draw.holes = materials.RevisionOf(draw.material);
          }
        }
      });
      const auto index = shape->row.index;
      const auto caster = CasterOf(shapes.At(index));
      changed.Add({
        .index = index,
        .caster_before = caster,
        .caster_now = caster,
      });
    }

    const auto are_right
      = std::ranges::all_of(shape->lods, [&](const PreparedLod& lod) -> bool {
          return IsRight(*shape, lod, meshes, materials);
        });
    if (!are_right) {
      prepared.Change(node, [&](PreparedShape& now) -> void {
        for (auto& lod : now.lods) {
          lod.is_outdated = !IsRight(now, lod, meshes, materials);
        }
      });
      outdated.push_back(node);
    }
  }
  return outdated;
}

auto ReleaseOutdatedDraws(const std::span<const scene::NodeHandle> outdated,
  PreparedShapes& prepared, DrawRows& draws, DrawBins& bins) -> void
{
  for (const auto& node : outdated) {
    const auto* const shape = prepared.Find(node);
    if (shape == nullptr || !shape->shown) {
      continue;
    }
    prepared.Change(node, [&](PreparedShape& now) -> void {
      std::erase_if(now.lods, [&](const PreparedLod& lod) -> bool {
        if (lod.is_outdated) {
          ReleaseDraws(lod, draws, bins);
        }
        return lod.is_outdated;
      });
    });
  }
}

} // namespace oxygen::vortex::sceneprep
