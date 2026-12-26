//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowQuality.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowRequest.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowDepthPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowSidesPass.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowSharingDiagnostics.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

class Renderer;

namespace shadows {

  namespace internal {
    class CascadeShadowSetup;
    class ConventionalShadowTargetAllocator;
    struct ShadowMapOwner;
  } // namespace internal

  class CascadeShadowPass {
  public:
    struct ViewShadowPassState {
      ShadowFrameData frame_data {};
      std::shared_ptr<graphics::Texture> shadow_surface;
      std::uint32_t shadow_caster_draw_count { 0U };
      std::uint32_t rendered_cascade_count { 0U };
      std::uint32_t submitted_draw_count { 0U };
    };

    //! The maps that one view reads of the lamps, all up to date.
    struct ViewLocalShadowState {
      std::vector<ProjectedLocalShadowRecord> projected_records;
      std::vector<CubeLocalShadowRecord> cube_records;
      std::vector<LightSelectionIndex> quality_omissions;
      std::vector<std::shared_ptr<internal::ShadowMapOwner>> local_maps;
      std::vector<std::shared_ptr<graphics::Texture>> projected_surfaces;
      std::vector<std::shared_ptr<graphics::Texture>> cube_surfaces;
      std::uint32_t shadow_caster_draw_count { 0U };
      std::uint32_t rendered_projected_count { 0U };
      std::uint32_t rendered_cube_count { 0U };
      //! Casters times sides. The GPU leaves out most of them.
      std::uint32_t submitted_draw_count { 0U };
    };

    OXGN_VRTX_API explicit CascadeShadowPass(Renderer& renderer);
    OXGN_VRTX_API ~CascadeShadowPass();
    [[nodiscard]] OXGN_VRTX_API auto InspectLocalSharing() const
      -> ShadowSharingDiagnostics;

    CascadeShadowPass(const CascadeShadowPass&) = delete;
    auto operator=(const CascadeShadowPass&) -> CascadeShadowPass& = delete;
    CascadeShadowPass(CascadeShadowPass&&) = delete;
    auto operator=(CascadeShadowPass&&) -> CascadeShadowPass& = delete;

    OXGN_VRTX_API auto OnFrameStart(
      frame::SequenceNumber sequence, frame::Slot slot) -> void;
    OXGN_VRTX_API auto ReconcileLocalFamily(
      std::span<const PreparedViewShadowInput> views,
      std::span<const FrameLocalLightSelection> lights) -> void;
    OXGN_VRTX_API auto PrepareLocalRequests(
      std::span<const PreparedViewShadowInput> views,
      const FrameLightSelection* selection) -> void;
    OXGN_VRTX_API auto RetainLocalSources(const PreparedViewShadowInput& view,
      std::span<const FrameLocalLightSelection> lights) -> void;
    OXGN_VRTX_API auto RetainDirectionalSources(
      std::span<const FrameDirectionalLightSelection> lights) -> void;
    //! Acquires a light's directional surface and builds its loose cascades.
    [[nodiscard]] OXGN_VRTX_API auto PrepareDirectionalView(
      const PreparedViewShadowInput& view_input,
      const FrameDirectionalLightSelection& directional_light,
      LightSelectionIndex selection_index) -> ViewShadowPassState;
    //! Records the depths of a prepared light, from its GPU-fitted cascades
    //! when `fitted` is set, on `view_recorder` when set.
    OXGN_VRTX_API auto RecordDirectionalView(
      const PreparedViewShadowInput& view_input,
      const FrameDirectionalLightSelection& directional_light,
      ViewShadowPassState& state,
      const std::optional<ShadowDepthPass::FittedCascadeSource>& fitted,
      observer_ptr<graphics::CommandRecorder> view_recorder) -> void;
    //! Draws the maps of `view_input` that are not up to date, all in one job.
    /*!
     \throws std::runtime_error if the job was not submitted. Then no map has
     changed for anybody who reads it.
    */
    [[nodiscard]] OXGN_VRTX_API auto RenderLocalView(
      const PreparedViewShadowInput& view_input) -> ViewLocalShadowState;

  private:
    //! The resolution of the map that a view reads of one light.
    struct LocalQuality {
      std::uint32_t resolution { 0U };
      //! Since when another resolution fits better.
      std::optional<frame::SequenceNumber> waiting_since;
    };
    struct ViewQuality {
      std::uint64_t scene_generation { 0U };
      frame::SequenceNumber last_used { 0U };
      std::unordered_map<scene::NodeHandle, LocalQuality> lights;
    };
    //! A request that reads a right map of another resolution for now.
    struct WaitingRequest {
      LightSelectionIndex selection { kInvalidLightSelectionIndex };
      std::size_t request { 0U };
      internal::LocalShadowQuality quality;
      //! How often the resolution would have to double or halve.
      std::uint32_t steps { 0U };
      frame::SequenceNumber since { 0U };
    };
    auto PrepareQualityHistory(const PreparedViewShadowInput& view,
      std::span<const FrameLocalLightSelection> lights) -> ViewQuality&;
    struct PreparedLocalView {
      frame::SequenceNumber frame { 0 };
      std::uint64_t preparation_revision { 0 };
      std::uint64_t selection_epoch { 0 };
      std::uint64_t scene_generation { 0 };
      std::vector<internal::LocalShadowRequest> requests;
      std::vector<WaitingRequest> waiting;
    };
    //! Gives some of those who wait the resolution that fits them.
    auto RefineWaitingMaps(std::span<const PreparedViewShadowInput> views,
      std::span<const FrameLocalLightSelection> lights) -> void;

    std::unordered_map<ViewId, PreparedLocalView> prepared_locals_;
    //! Sides that may still be drawn in this frame for another resolution.
    std::uint32_t refinement_sides_left_ { 0U };
    std::vector<const internal::LocalShadowRequest*> family_requests_;
    frame::SequenceNumber current_sequence_ { 0U };
    std::unordered_map<ViewId, ViewQuality> quality_history_;
    Renderer& renderer_;
    std::unique_ptr<internal::CascadeShadowSetup> cascade_setup_;
    std::unique_ptr<internal::ConventionalShadowTargetAllocator> allocator_;
    std::unique_ptr<ShadowDepthPass> depth_pass_;
    std::unique_ptr<ShadowSidesPass> sides_pass_;
  };

} // namespace shadows
} // namespace oxygen::vortex
