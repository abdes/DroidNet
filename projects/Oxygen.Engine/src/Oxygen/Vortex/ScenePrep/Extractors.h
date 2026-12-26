//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include <glm/matrix.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/ScenePrep/Concepts.h>
#include <Oxygen/Vortex/ScenePrep/GeometryRef.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemProto.h>
#include <Oxygen/Vortex/ScenePrep/ScenePrepContext.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/ScenePrep/Types.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

//! Takes the shapes of a scene that can be seen, for its views.
/*!
 It gives the item what is the same for all views:
 - whether it casts and receives shadows
 - its geometry
 - where it is, and its row in `ShapeRows`

 A shape that is not effectively visible is dropped. So is one that was added
 after the update of the scene: it has no row, and is drawn in the next frame.

 @param ctx Scene preparation context (unused).
 @param state Knows the scene that was prepared.
 @param item Item to inspect and seed.

 ### Performance Characteristics
 - Time Complexity: O(1)
 - Memory: O(1)
*/
inline auto VisibleShapeFilter(const ScenePrepContext& /*ctx*/,
  const ScenePrepState& state, RenderItemProto& item) noexcept -> void
{
  using enum scene::SceneNodeFlags;

  // Skip nodes culled by effective visibility (hierarchy-aware flag).
  // TODO(post-v0.1, EV01-SHADOW-HIDDEN): Add an authored hidden-shadow mode.
  // Off-camera caster routing already exists; that is not an authored mode.
  // Scope:
  // ROADMAP.md#ev01-shadow-hidden
  if (!item.Flags().GetEffectiveValue(kVisible)) {
    item.MarkDropped();
    return;
  }
  const auto shape = state.FindShape(item.GetNodeHandle());
  if (shape == kInvalidShapeIndex && state.HasPreparedScene()) {
    item.MarkDropped();
    return;
  }

  // TODO(engine): Support renderables without geometry.
  // Future Enhancement: Some items should have renderable component but not
  // geometry, and are not supported yet
  item.SetVisible();
  item.SetCastShadows(item.Flags().GetEffectiveValue(kCastsShadows));
  item.SetReceiveShadows(item.Flags().GetEffectiveValue(kReceivesShadows));
  item.SetGeometry(item.Renderable().GetGeometry());
  item.SetWorldTransform(item.Transform().GetWorldMatrix());
  item.SetShape(shape);
}
static_assert(RenderItemDataExtractor<decltype(VisibleShapeFilter)>);

//! The LOD that the view of `ctx` shows of a shape in this frame.
/*!
 When the mesh of the LOD that was chosen is not on the GPU yet, it is asked
 for, and the view goes on with the last one, as long as it has something to
 show with it.
*/
[[nodiscard]] inline auto ResolveShownLod(const ScenePrepContext& ctx,
  const ScenePrepState& state, const RenderItemProto& item) -> data::LodIndex
{
  const auto lods = ctx.GetShownLods();
  if (lods == nullptr) {
    return {};
  }
  const auto& geometry = *item.Geometry();
  auto chosen = lods->At(item.GetShape());
  if (chosen.get() >= geometry.LodCount()) {
    // It got another geometry after the update of the scene, with fewer LODs.
    // The next update chooses for it.
    chosen = {};
  }
  const auto last = lods->LastAt(item.GetShape());
  const auto residency = state.GetGeometryResidency();
  if (chosen == last || residency == nullptr) {
    return chosen;
  }

  const auto is_ready = [&](const data::LodIndex lod) -> bool {
    return residency->IsReady({
      .asset_key = geometry.GetAssetKey(),
      .lod_index = lod,
      .mesh = geometry.MeshAt(lod),
    });
  };
  if (is_ready(chosen) || !is_ready(last)) {
    return chosen;
  }
  residency->GetOrAllocate({
    .asset_key = geometry.GetAssetKey(),
    .lod_index = chosen,
    .mesh = geometry.MeshAt(chosen),
  });
  lods->KeepLast(item.GetShape());
  return last;
}

//! Resolve the mesh that the view shows of a shape.
/*!
 The LOD was chosen for all shapes before, and the mesh is that of
 `item.Geometry()` at this LOD. On failure, marks the item as dropped.

 @param ctx Scene preparation context: the LODs of the view.
 @param state Scene preparation state: the meshes that are on the GPU.
 @param item Item to update with resolved mesh and LOD index.

 ### Performance Characteristics
 - Time Complexity: O(1)
 - Memory: O(1)

 @see ShownLods, VisibleShapeFilter, SubMeshVisibilityFilter
*/
inline auto MeshResolver(const ScenePrepContext& ctx, ScenePrepState& state,
  RenderItemProto& item) noexcept -> void
{
  CHECK_F(!item.IsDropped());
  CHECK_NOTNULL_F(item.Geometry());

  // Defensive: MeshResolver is view-dependent (each view has its own LODs).
  // If called without a view (frame-phase), bail out early to avoid
  // dereferencing a null observer_ptr. The collection pipeline should
  // normally skip mesh resolution in frame-phase, but this guard protects
  // against misconfiguration or future changes.
  if (!ctx.HasView()) {
    return;
  }

  try {
    const auto lod = ResolveShownLod(ctx, state, item);
    item.ResolveMesh(item.Geometry()->MeshAt(lod), lod);
  } catch (...) {
    item.MarkDropped();
  }
}
static_assert(RenderItemDataExtractor<decltype(MeshResolver)>);

//! Per-submesh visibility extractor with frustum culling.
/*!
 Computes the list of visible submesh indices for the resolved mesh by
 combining the surface Visibility of each submesh with view-frustum culling.
 A visible submesh outside the frustum is kept as shadow-only when the node and
 its surface both cast shadows. When a per-submesh world AABB is available it
 is used for culling; otherwise the node's world bounding sphere is used as a
 fallback.

 @param ctx Scene preparation context providing the view frustum.
 @param state Scene preparation state (unused).
 @param item Item to read from and update (`VisibleSubmeshes`).

 ### Performance Characteristics
 - Time Complexity: O(S) where S is the number of submeshes in the active LOD
 - Memory: O(S) to hold the visible submesh indices

 @see MeshResolver, EmitPerVisibleSubmesh
*/
inline auto SubMeshVisibilityFilter(const ScenePrepContext& ctx,
  [[maybe_unused]] ScenePrepState& state, RenderItemProto& item) noexcept
  -> void
{
  CHECK_F(!item.IsDropped());
  CHECK_NOTNULL_F(item.Geometry());

  // Nothing to do if no mesh is resolved
  if (item.ResolvedMesh() == nullptr) {
    item.MarkDropped();
    return;
  }

  const auto lod = item.ResolvedMeshIndex();
  const auto& submeshes = item.ResolvedMesh()->SubMeshes();
  const auto& frustum = ctx.GetView().GetFrustum();
  // Fast path: single pass, cached facade, reserve upper bound, push visible
  const auto& rend = item.Renderable();
  std::vector<data::SubmeshIndex> visible_submeshes;
  std::vector<data::SubmeshIndex> shadow_only_submeshes;
  visible_submeshes.reserve(submeshes.size());
  shadow_only_submeshes.reserve(submeshes.size());

  // Culling strategy note (current and intended direction):
  // - Current implementation is CPU frustum culling per submesh using
  //   world-space AABB intersection (sphere fallback).
  // - This is simple and cheap but can be unstable for large near-camera
  //   surfaces at grazing angles (edge popping).
  // - Target middle-ground for good GPUs:
  //   1) Conservative CPU frustum cull (guard bands + hysteresis),
  //   2) GPU Hi-Z occlusion as the primary fine visibility stage,
  //   3) Two-level bounds (clusters/tiles), plus content overrides for
  //      pathological assets.
  // TODO(abdes): Redesign culling around conservative CPU + GPU Hi-Z
  // visibility with temporal stability, and move away from strict per-submesh
  // AABB-only rejection as the final visibility gate.
  // Diagnostics: allow disabling culling and/or inflating bounds slightly
  static constexpr bool kDisableSubmeshFrustumCulling = false;
  // Absolute inflation in world units (meters) and relative inflation factor
  // (percentage of AABB diagonal or sphere radius). Final inflation is
  // max(abs, rel).
  static constexpr float kBoundsInflationAbs = 0.0F;
  static constexpr float kBoundsInflationRel = 0.01F; // 1% guard band
  const auto submesh_count = submeshes.size();
  CHECK_LE_F(submesh_count, (std::numeric_limits<std::uint32_t>::max)());
  for (std::uint32_t i = 0, n = static_cast<std::uint32_t>(submesh_count);
    i < n; ++i) {
    // Visibility mask check first (cheap)
    const auto submesh = data::SubmeshIndex { i };
    const bool rend_vis = rend.IsSubmeshVisible(lod, submesh);
    if (!rend_vis) {
      continue;
    }

    // Frustum culling per submesh: prefer world AABB; fallback to node sphere
    bool in_frustum = true;
    if (!kDisableSubmeshFrustumCulling) {
      if (const auto aabb
        = item.Renderable().GetWorldSubMeshBoundingBox(lod, submesh)) {
        // Inflate AABB slightly if requested (abs or relative)
        auto min = aabb->first;
        auto max = aabb->second;
        const float diag = glm::length(max - min);
        const float rel
          = kBoundsInflationRel > 0.0F ? (diag * kBoundsInflationRel) : 0.0F;
        const float infl = (std::max)(kBoundsInflationAbs, rel);
        if (infl > 0.0F) {
          min -= glm::vec3(infl);
          max += glm::vec3(infl);
        }
        in_frustum = frustum.IntersectsAABB(min, max);
      } else {
        const auto sphere = rend.GetWorldBoundingSphere(lod);
        const auto c = glm::vec3(sphere);
        float r = sphere.w;
        const float rel
          = kBoundsInflationRel > 0.0F ? (r * kBoundsInflationRel) : 0.0F;
        const float infl = (std::max)(kBoundsInflationAbs, rel);
        if (infl > 0.0F) {
          r += infl;
        }
        in_frustum = frustum.IntersectsSphere(c, r);
      }
    }
    if (!in_frustum) {
      if (item.CastsShadows() && rend.SubmeshCastsShadows(lod, submesh)) {
        shadow_only_submeshes.push_back(submesh);
      }
      continue;
    }

    visible_submeshes.push_back(submesh);
  }
  item.SetVisibleSubmeshes(std::move(visible_submeshes));
  item.SetShadowOnlySubmeshes(std::move(shadow_only_submeshes));
}
static_assert(RenderItemDataExtractor<decltype(SubMeshVisibilityFilter)>);

//! Emit one render item per visible submesh
/*!
 Produces `RenderItemData` entries for all submeshes listed in
 `item.VisibleSubmeshes()`. Material is resolved per submesh by querying the
 node's renderable first, then falling back to the mesh's submesh material,
 and finally to the default material.

 Prerequisites: `VisibleShapeFilter`, `MeshResolver`, and
 `SubMeshVisibilityFilter` must have populated geometry, transform, active LOD,
 and visible submesh indices.

 @param ctx Scene preparation context (unused).
 @param state Scene preparation state that collects produced items.
 @param item Source item providing geometry, LOD, and visible submesh indices.

 ### Performance Characteristics
 - Time Complexity: O(S) material lookups per mesh LOD
 - Memory: O(1) amortized per emitted item

 @see VisibleShapeFilter, MeshResolver, SubMeshVisibilityFilter
*/
inline auto EmitPerVisibleSubmesh(const ScenePrepContext& ctx,
  ScenePrepState& state, RenderItemProto& item) noexcept -> void
{
  CHECK_F(!item.IsDropped());
  CHECK_NOTNULL_F(item.Geometry());
  CHECK_NOTNULL_F(item.ResolvedMesh());
  CHECK_NOTNULL_F(state.GetMaterialResidency());

  const auto& visible_submeshes = item.VisibleSubmeshes();
  const auto& shadow_only_submeshes = item.ShadowOnlySubmeshes();
  if (visible_submeshes.empty() && shadow_only_submeshes.empty()) {
    return; // Nothing to do if no submeshes are visible
  }

  const auto lod = item.ResolvedMeshIndex();
  const auto& submeshes = item.ResolvedMesh()->SubMeshes();

  float sort_distance2 = 0.0F;
  if (ctx.HasView()) {
    const auto cam_pos = ctx.GetView().CameraPosition();
    const auto sphere = item.Renderable().GetWorldBoundingSphere(lod);
    const glm::vec3 center { sphere.x, sphere.y, sphere.z };
    const glm::vec3 d = center - cam_pos;
    sort_distance2 = glm::dot(d, d);
  }

  const auto emit_submesh = [&](const data::SubmeshIndex submesh,
                              const bool main_view_visible) -> void {
    struct ResolvedMaterial {
      std::shared_ptr<const data::MaterialAsset> resolved;
      oxygen::data::AssetKey source_key;
    };

    // Material selection chain as a local lambda
    auto resolve_material = [&]() -> ResolvedMaterial {
      if (auto mat = item.Renderable().ResolveSubmeshMaterial(lod, submesh)) {
        const auto key = mat->GetAssetKey();
        return {
          .resolved = std::move(mat),
          .source_key = key,
        };
      }
      if (auto mesh_mat = submeshes[submesh.get()].Material()) {
        const auto key = mesh_mat->GetAssetKey();
        return {
          .resolved = std::move(mesh_mat),
          .source_key = key,
        };
      }
      return {
        .resolved = data::MaterialAsset::CreateDefault(),
        .source_key = oxygen::data::AssetKey {},
      };
    };

    auto resolved = resolve_material();
    const auto resolved_key = resolved.resolved
      ? resolved.resolved->GetAssetKey()
      : oxygen::data::AssetKey {};
    sceneprep::MaterialRef mat_ref {
      .source_asset_key = resolved.source_key,
      .resolved_asset_key = resolved_key,
      .resolved_asset = std::move(resolved.resolved),
    };
    const auto mat_handle
      = state.GetMaterialResidency()->GetOrAllocate(mat_ref);

    sceneprep::GeometryRef geo_ref {
      .asset_key = item.Geometry()->GetAssetKey(),
      .lod_index = lod,
      .mesh = item.ResolvedMesh(),
    };

    auto world_bound = item.Renderable().GetWorldBoundingSphere(lod);
    if (const auto bounds
      = item.Renderable().GetWorldSubMeshBoundingBox(lod, submesh)) {
      const auto center = 0.5F * (bounds->first + bounds->second);
      world_bound = glm::vec4(center, glm::length(bounds->second - center));
    }

    state.CollectItem(RenderItemData {
      .submesh_index = submesh,
      .node_handle = item.GetNodeHandle(),
      .geometry = std::move(geo_ref),
      .material = std::move(mat_ref),
      .material_handle = mat_handle,
      .world_bounding_sphere = world_bound,
      .world_transform = item.GetWorldTransform(),
      .sort_distance2 = sort_distance2,
      .shape = item.GetShape(),
      .cast_shadows = item.CastsShadows()
        && item.Renderable().SubmeshCastsShadows(lod, submesh),
      .receive_shadows = item.ReceivesShadows(),
      .main_view_visible = main_view_visible,
      .static_shadow_caster
      = item.Flags().GetEffectiveValue(scene::SceneNodeFlags::kStatic),
      .reverse_winding
      = glm::determinant(glm::mat3(item.GetWorldTransform())) < 0.0F,
    });
  };

  for (const auto submesh : visible_submeshes) {
    emit_submesh(submesh, true);
  }
  for (const auto submesh : shadow_only_submeshes) {
    emit_submesh(submesh, false);
  }
}
static_assert(RenderItemDataExtractor<decltype(EmitPerVisibleSubmesh)>);

} // namespace oxygen::vortex::sceneprep
