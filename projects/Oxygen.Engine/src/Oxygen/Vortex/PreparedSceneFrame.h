//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <span>

#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemData.h>
#include <Oxygen/Vortex/Types/DrawCullRecord.h>
#include <Oxygen/Vortex/Types/DrawMetadata.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/MaterialShadingConstants.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShadowCasterSource.h>

namespace oxygen::vortex {

namespace sceneprep {
  class PreparedScene;
  struct SceneView;
} // namespace sceneprep

//=== Prepared Scene Frame ===----------------------------------------------//

//! What one view draws in one frame.
/*!
 It points to data that the renderer keeps until the end of the frame. The
 passes of the view draw the runs. Their draws are rows of the scene, which are
 the same for all views.

 Shadows still draw entries of `draw_metadata_bytes`, whose index is another one
 for each view and in each frame. All that has the order of the draw metadata is
 only for them.
*/
struct PreparedSceneFrame {
  //! CPU preparation identity; changes even for a same-frame snapshot rebuild.
  //! Never part of a semantic shadow-content key. Zero means uncached input.
  std::uint64_t preparation_revision { 0 };

  //! The scene, and what the view keeps of it. Null when nothing is prepared.
  observer_ptr<const sceneprep::PreparedScene> scene;
  observer_ptr<const sceneprep::SceneView> view;

  //! All draws that the view may show, by the pipeline that they need. Those at
  //! another LOD than it shows are in them too: culling leaves them out.
  std::span<const DrawRun> draw_runs;
  //! The first ones of `draw_runs`: at most one for each pipeline, and those
  //! without holes first.
  std::span<const DrawRun> opaque_runs;
  //! The others, from far to near.
  std::span<const DrawRun> transparent_runs;
  std::uint64_t transparent_triangle_count { 0U };
  //! The index of each draw is below this.
  std::uint32_t draw_row_count { 0U };
  //! Opaque draws whose motion differs from the one of their vertices, by
  //! pipeline.
  std::span<const DrawWithState> motion_vector_draws;

  // Spans over finalized arrays (empty initially until finalization wired)
  // Non-owning view of draw metadata bytes. These spans point into renderer
  // owned backing storage (per-view) which ensures stability for the lifetime
  // of the prepared frame.
  std::span<const std::byte> draw_metadata_bytes; // temporary generic span

  // Partition map (Task 11 scaffolding): pass mask -> contiguous draw range.
  struct PartitionRange {
    PassMask pass_mask; // bitfield identifying pass categories
    uint32_t begin = 0; // inclusive begin draw index
    uint32_t end = 0; // exclusive end draw index
  };
  std::span<const PartitionRange> partitions; // published ranges (may be empty)
  std::span<const glm::vec4>
    draw_bounding_spheres; // one per draw metadata record
  std::span<const sceneprep::RenderItemData>
    render_items; // per-view collected items captured at scene-prep finalize

  //! The scene node and geometry slot that produced a draw. Instanced draws
  //! batch only one node's instances, so every draw has exactly one source.
  //! A draw's identity across frames: node, LOD, submesh and mesh view.
  struct DrawSource {
    scene::NodeHandle node;
    data::LodIndex lod_index;
    data::SubmeshIndex submesh_index;
    data::MeshViewIndex mesh_view_index;
  };
  //! One per draw metadata record, in draw order.
  std::span<const DrawSource> draw_sources;
  //! One per draw metadata record, in draw order.
  std::span<const DrawCullRecord> draw_cull_records;
  std::span<const ShadowCasterSource> shadow_caster_sources;
  std::span<const MaterialShadingConstants> shadow_materials;
  std::span<const std::uint64_t> shadow_texture_revisions;

  // Bindless SRV indices captured at ScenePrep finalization time
  // These must be captured immediately after Finalize to ensure consistency
  //! The `ShapeRow` of each shape of the scene, the same ones for all views.
  oxygen::ShaderVisibleIndex bindless_shape_rows_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  //! The `DrawRow` of each draw of the scene, the same ones for all views.
  oxygen::ShaderVisibleIndex bindless_draw_rows_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  //! The LOD that the view shows of each shape.
  oxygen::ShaderVisibleIndex bindless_shown_lods_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  //! What moves the vertices of each draw. Invalid when no material does.
  oxygen::ShaderVisibleIndex bindless_draw_motion_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_material_shading_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  //! Procedural-grid material constants, indexed by material handle.
  oxygen::ShaderVisibleIndex bindless_procedural_grid_material_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_draw_metadata_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_draw_cull_records_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_draw_bounds_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_instance_data_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_current_material_wpo_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_previous_material_wpo_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_current_motion_vector_status_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_previous_motion_vector_status_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  oxygen::ShaderVisibleIndex bindless_velocity_draw_metadata_slot {
    oxygen::kInvalidShaderVisibleIndex
  };

  // Shadow payload is intentionally not part of the Stage-2 publication seam.
  // Later shadow phases publish those products through ShadowFrameBindings.

  // View exposure resolved during scene prep (manual or auto baseline).
  float exposure { 1.0F };

  [[nodiscard]] auto IsValid() const noexcept -> bool
  {
    // For now validity is trivial; will evolve as fields are populated.
    return true;
  }

  [[nodiscard]] auto GetDrawMetadata() const noexcept
    -> std::span<const DrawMetadata>
  {
    if (draw_metadata_bytes.empty()) {
      return {};
    }

    const auto count = draw_metadata_bytes.size() / sizeof(DrawMetadata);
    const auto* metadata
      // NOLINTNEXTLINE(*-reinterpret-cast)
      = reinterpret_cast<const DrawMetadata*>(draw_metadata_bytes.data());
    return { metadata, count };
  }
};

} // namespace oxygen::vortex
