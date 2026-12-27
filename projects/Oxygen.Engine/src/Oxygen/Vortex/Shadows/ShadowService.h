//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Shadows/Internal/SceneLocalShadows.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowReceiverFitPass.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadowSettings.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadows.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowContentLease.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowSharingDiagnostics.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

class Renderer;

namespace internal {
  template <typename Payload> class PerViewStructuredPublisher;
} // namespace internal

namespace upload {
  class TransientStructuredBuffer;
}

namespace shadows {
  class CascadeShadowPass;
  class ContactShadowCasterDepthPass;
  class ShadowSidesPass;
} // namespace shadows

class ShadowService {
public:
  struct RenderState {
    frame::SequenceNumber frame_sequence { 0U };
    frame::Slot frame_slot { frame::kInvalidSlot };
    std::uint32_t published_view_count { 0U };
    std::uint32_t directional_view_count { 0U };
    std::uint32_t spot_view_count { 0U };
    std::uint32_t point_view_count { 0U };
    std::uint32_t rendered_cascade_count { 0U };
    std::uint32_t rendered_spot_shadow_count { 0U };
    std::uint32_t rendered_point_shadow_count { 0U };
    //! Sides of these maps that were outdated.
    std::uint32_t local_side_count { 0U };
    //! Of these, those that were copied, and got only the moving casters.
    std::uint32_t copied_local_side_count { 0U };
    //! Sides of still maps, which are only there to be copied.
    std::uint32_t still_side_count { 0U };
    //! Draws times sides. The GPU leaves out most of them.
    std::uint32_t submitted_draw_count { 0U };
    //! The draws in which it looks for casters.
    std::uint32_t shadow_caster_draw_count { 0U };
    std::uint64_t selection_epoch { 0U };
    std::uint32_t attached_map_uses { 0 };
    std::uint32_t attached_backing_uses { 0 };
  };

  OXGN_VRTX_API explicit ShadowService(Renderer& renderer);
  OXGN_VRTX_API ~ShadowService();
  [[nodiscard]] OXGN_VRTX_API auto InspectLocalSharing() const
    -> ShadowSharingDiagnostics;

  ShadowService(const ShadowService&) = delete;
  auto operator=(const ShadowService&) -> ShadowService& = delete;
  ShadowService(ShadowService&&) = delete;
  auto operator=(ShadowService&&) -> ShadowService& = delete;

  OXGN_VRTX_API auto OnFrameStart(
    frame::SequenceNumber sequence, frame::Slot slot) -> void;
  //! Lets go of what is kept for a view that is gone.
  OXGN_VRTX_API auto RemoveViewState(ViewId view_id) -> void;
  OXGN_VRTX_API auto CloseFramePublications() noexcept -> void;
  //! Finds which shadow maps of local lights are outdated, and which map each
  //! view reads, once for all views that are drawn next.
  /*!
   Nothing is drawn yet: `RenderShadowDepths` draws what a view needs.

   \pre The scene is there, and was prepared.
  */
  OXGN_VRTX_API auto PrepareLocalShadows(const SceneLocalShadowInputs& inputs)
    -> void;
  //! \pre `PrepareLocalShadows` ran for the views, if lights shine.
  OXGN_VRTX_API auto RenderShadowDepths(const FrameShadowInputs& inputs)
    -> void;

  [[nodiscard]] OXGN_VRTX_API auto InspectReadSet(ViewId view) const
    -> std::shared_ptr<const ShadowFrameReadSet>;
  [[nodiscard]] OXGN_VRTX_API auto RetainLocalContent(
    ViewId view, scene::NodeHandle light) const -> ShadowContentLease;
  OXGN_VRTX_API auto AttachLocalReads(ViewId view, frame::SequenceNumber frame,
    std::uint64_t preparation_revision, graphics::CommandRecorder& recorder)
    -> void;
  [[nodiscard]] OXGN_VRTX_API auto InspectPreparationFailure(
    ViewId view_id) const -> observer_ptr<const LightingPreparationFailure>;
  [[nodiscard]] OXGN_VRTX_API auto InspectShadowData(ViewId view_id) const
    -> observer_ptr<const ShadowFrameData>;
  //! How a view that was rendered in this frame reads each local light.
  OXGN_VRTX_NDAPI auto InspectLocalShadows(ViewId view_id) const
    -> LocalShadows;
  [[nodiscard]] OXGN_VRTX_API auto InspectDirectionalShadowSurfaces(
    ViewId view_id) const
    -> std::span<const std::shared_ptr<graphics::Texture>>;
  [[nodiscard]] OXGN_VRTX_API auto InspectSpotShadowSurfaces(
    ViewId view_id) const
    -> std::span<const std::shared_ptr<graphics::Texture>>;
  [[nodiscard]] OXGN_VRTX_API auto InspectPointShadowSurfaces(
    ViewId view_id) const
    -> std::span<const std::shared_ptr<graphics::Texture>>;
  [[nodiscard]] OXGN_VRTX_API auto InspectContactShadowSurface(
    ViewId view_id) const -> std::shared_ptr<const graphics::Texture>;
  [[nodiscard]] OXGN_VRTX_API auto ResolveShadowFrameSlot(ViewId view_id) const
    -> ShaderVisibleIndex;
  //! The GPU-fitted directional cascades of `view_id`'s latest render; none
  //! when they kept the CPU's loose cascades.
  [[nodiscard]] OXGN_VRTX_API auto InspectReceiverFit(ViewId view_id) const
    -> std::optional<shadows::ShadowReceiverFitPass::Inspection>;
  [[nodiscard]] OXGN_VRTX_NDAPI auto HasVsm() const -> bool { return false; }
  [[nodiscard]] OXGN_VRTX_NDAPI auto GetLastRenderState() const noexcept
    -> const RenderState&
  {
    return last_render_state_;
  }

private:
  struct PublishedView {
    ShaderVisibleIndex slot { kInvalidShaderVisibleIndex };
    ShadowFrameData data {};
    std::vector<std::shared_ptr<graphics::Texture>> directional_surfaces;
    std::vector<std::shared_ptr<graphics::Texture>> spot_surfaces;
    std::vector<std::shared_ptr<graphics::Texture>> point_surfaces;
    std::shared_ptr<graphics::Texture> contact_surface;
    std::vector<std::shared_ptr<shadows::internal::ShadowMapOwner>> local_maps;
    std::shared_ptr<ShadowFrameReadSet> read_set;
  };

  auto EnsurePublishResources() -> bool;
  //! Publishes the view's records; `fitted_cascades` replaces the CPU
  //! cascade records with the GPU-fitted ones.
  auto PublishShadowBindings(ViewId view_id, ShadowFrameData& data,
    ShaderVisibleIndex fitted_cascades) -> ShaderVisibleIndex;

  using SceneLocalShadows = shadows::internal::SceneLocalShadows;

  //! Null when no local light of the scene was prepared.
  [[nodiscard]] auto FindLocalShadows(const FrameShadowInputs& inputs) const
    -> observer_ptr<SceneLocalShadows>;
  //! Draws the local lights of a view, and adds them to what is published of
  //! it.
  auto DrawLocalShadows(SceneLocalShadows& scene,
    const PreparedViewShadowInput& input, PublishedView& view)
    -> shadows::internal::DrawnLocalShadows;
  //! Lets go of the maps of scenes that are not drawn in this frame, and of
  //! still maps.
  auto MakeRoom() -> bool;
  auto DropStillMaps() -> bool;

  //! What was drawn for the view is not read any more.
  auto ClosePublication(ViewId view) -> void;

  Renderer& renderer_;
  frame::SequenceNumber current_sequence_ { 0U };
  frame::Slot current_slot_ { frame::kInvalidSlot };
  RenderState last_render_state_ {};
  std::unique_ptr<internal::PerViewStructuredPublisher<ShadowFrameBindings>>
    bindings_publisher_;
  std::unique_ptr<upload::TransientStructuredBuffer> directional_record_buffer_;
  std::unique_ptr<upload::TransientStructuredBuffer> cascade_record_buffer_;
  std::unique_ptr<upload::TransientStructuredBuffer>
    directional_reference_buffer_;
  std::unordered_map<ViewId, PublishedView> published_views_;
  std::unordered_map<ViewId, LightingPreparationFailure> failed_views_;
  std::unique_ptr<shadows::internal::ConventionalShadowTargetAllocator>
    allocator_;
  std::unique_ptr<shadows::ShadowSidesPass> sides_pass_;
  //! At the lifetime id of the scene.
  std::unordered_map<std::uint64_t, std::unique_ptr<SceneLocalShadows>> scenes_;
  LocalShadowSettings local_settings_; //!< Of this frame.
  //! Sides that may still be drawn in this frame for another resolution or LOD.
  std::uint32_t refinement_sides_left_ { 0U };
  std::unique_ptr<shadows::CascadeShadowPass> cascade_shadow_pass_;
  std::unique_ptr<shadows::ContactShadowCasterDepthPass> contact_depth_pass_;
  std::unique_ptr<shadows::ShadowReceiverFitPass> receiver_fit_pass_;
};

} // namespace oxygen::vortex
