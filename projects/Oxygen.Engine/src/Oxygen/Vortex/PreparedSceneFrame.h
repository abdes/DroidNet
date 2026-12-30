//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <span>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Types/DrawRun.h>

namespace oxygen::vortex {

namespace sceneprep {
  class PreparedScene;
  struct SceneView;
} // namespace sceneprep

//=== Prepared Scene Frame ===----------------------------------------------//

//! What one view draws in one frame.
/*!
 It points to data that the renderer keeps until the end of the frame. The
 passes of the view and of its shadows draw the runs. Their draws are rows of
 the scene, which are the same for all views.
*/
struct PreparedSceneFrame {
  //! Another one each time that the view is prepared, also in the same frame.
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

  //! The `ShapeRow` of each shape of the scene, the same ones for all views.
  oxygen::ShaderVisibleIndex bindless_shape_rows_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  //! The `DrawRow` of each draw of the scene, the same ones for all views.
  oxygen::ShaderVisibleIndex bindless_draw_rows_slot {
    oxygen::kInvalidShaderVisibleIndex
  };
  //! The `EffectRow` of each draw that names one. Invalid when none ever did.
  oxygen::ShaderVisibleIndex bindless_effect_rows_slot {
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

  // Shadow payload is intentionally not part of the Stage-2 publication seam.
  // Later shadow phases publish those products through ShadowFrameBindings.

  // View exposure resolved during scene prep (manual or auto baseline).
  float exposure { 1.0F };

  [[nodiscard]] auto IsValid() const noexcept -> bool
  {
    // For now validity is trivial; will evolve as fields are populated.
    return true;
  }
};

} // namespace oxygen::vortex
