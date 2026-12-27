//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/PostProcess/Types/PostProcessConfig.h>
#include <Oxygen/Vortex/Types/ExposureTransition.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::graphics {
class Buffer;
class CommandRecorder;
class Texture;
} // namespace oxygen::graphics

namespace oxygen::vortex {

struct RenderContext;
class Renderer;
struct ExposureTargetData;
namespace testing {
  struct RendererPublicationProbe;
}
namespace internal {
  template <typename Payload> class PerViewStructuredPublisher;
}

namespace postprocess {

  struct ExposureStateResources {
    std::uint64_t owner_lifetime { 0U };
    CompositionView::ViewStateHandle borrowed_from {
      CompositionView::kInvalidViewStateHandle
    };
    std::uint64_t borrowed_lifetime { 0U };
    std::shared_ptr<graphics::Buffer> buffer;
    std::shared_ptr<graphics::Buffer> histogram_buffer;
    std::shared_ptr<graphics::Buffer> status_buffer;
    ShaderVisibleIndex status_uav_index { kInvalidShaderVisibleIndex };
    ShaderVisibleIndex status_srv_index { kInvalidShaderVisibleIndex };
    ShaderVisibleIndex srv_index { kInvalidShaderVisibleIndex };
    ShaderVisibleIndex uav_index { kInvalidShaderVisibleIndex };
    ShaderVisibleIndex histogram_uav_index { kInvalidShaderVisibleIndex };
  };
  struct FrameExposureResources {
    bool fp32_only { false };
    std::shared_ptr<graphics::Buffer> buffer;
    ShaderVisibleIndex srv_index { kInvalidShaderVisibleIndex };
    ShaderVisibleIndex uav_index { kInvalidShaderVisibleIndex };
    std::shared_ptr<ExposureStateResources> current_state;
    std::shared_ptr<const ExposureStateResources> selected_history;
    std::shared_ptr<const ExposureStateResources> precision_history;
    std::shared_ptr<const ExposureStateResources> qualified_candidate;
    std::shared_ptr<graphics::Buffer> suitability_buffer;
    ShaderVisibleIndex suitability_srv { kInvalidShaderVisibleIndex };
    ShaderVisibleIndex suitability_uav { kInvalidShaderVisibleIndex };
    std::shared_ptr<graphics::Buffer> conversion_buffer;
    ShaderVisibleIndex conversion_srv { kInvalidShaderVisibleIndex };
    ShaderVisibleIndex conversion_uav { kInvalidShaderVisibleIndex };
  };
  class ExposurePass {
  public:
    using StateResources = ExposureStateResources;
    using StateLease = std::shared_ptr<const StateResources>;
    using FrameResources = FrameExposureResources;
    using FrameLease = std::shared_ptr<const FrameResources>;

    struct Source {
      CompositionView::ViewStateHandle handle;
      ResolvedPostProcessConfig config;
      std::optional<ExposureTransitionToken> transition;
      std::optional<ExposureTransitionError> rejection;
      std::uint64_t lifetime { 0U };
    };

    struct SceneComposition {
      const graphics::Texture* opaque_depth { nullptr };
      ShaderVisibleIndex opaque_depth_srv { kInvalidShaderVisibleIndex };
      std::uint64_t translucent_triangles { 0U };
      std::uint32_t local_fog_instances { 0U };
      bool reverse_z { true };
    };

    struct Inputs {
      const graphics::Texture* scene_signal { nullptr };
      ShaderVisibleIndex scene_signal_srv { kInvalidShaderVisibleIndex };
      const graphics::Texture* metering_mask { nullptr };
      ShaderVisibleIndex metering_mask_srv { kInvalidShaderVisibleIndex };
      //! Scale of the supplied signal; scene-referred fixtures use one.
      float one_over_pre_exposure { 1.0F };
      const FrameResources* frame_exposure { nullptr };
      bool metering_available { true };
      //! Keep the gain the view already has: the signal shows a part of the
      //! light, which must not drive the exposure. A view without a gain still
      //! meters the signal once.
      bool hold_gain { false };
      //! Record the final FP32 range guard in the same submission as this
      //! solve.
      bool require_scene_range { false };
      std::optional<ExposureTransitionToken> transition;
      const Source* source { nullptr };
      std::optional<ExposureTransitionError> rejection;
      std::uint64_t lifetime { 0U };
      //! Nonzero for a scene resolve requiring these composed upstream
      //! products.
      std::uint32_t composition_products { 0U };
      //! Generate a real consumer certificate; absent for uploaded fixtures.
      std::optional<SceneComposition> scene_composition;
    };

    struct Result {
      StateLease state;
      FrameLease frame;
      bool requested { false };
      //! A solve was recorded; successful owner submission commits its history.
      bool executed { false };
      //! An attempted current solve failed; a usable fallback may still exist.
      bool solve_failed { false };
      bool used_fixed_exposure { false };
      bool borrowed_exposure { false };
      float exposure_value { 1.0F };
      const graphics::Buffer* exposure_buffer { nullptr };
      const graphics::Buffer* histogram_buffer { nullptr };
      ShaderVisibleIndex exposure_buffer_srv { kInvalidShaderVisibleIndex };
      ShaderVisibleIndex exposure_buffer_uav { kInvalidShaderVisibleIndex };
    };

    struct FrameInputs {
      bool use_fp32 { false };
      bool fp32_only { false };
      //! Format-only reference: retain a valid candidate P in FP32 storage.
      //! An absent/invalid candidate still uses ordinary recovery P = 1.
      bool preserve_fp32_candidate_p { false };
      StateLease qualified_candidate;
      const Source* source { nullptr };
      std::optional<ExposureTransitionToken> transition;
      std::optional<ExposureTransitionError> rejection;
      std::uint64_t lifetime { 0U };
    };

    struct HdrProduct {
      // Exposure.hlsl product identities. These are wire values, not array
      // indices.
      static constexpr std::uint32_t kSkyView = 5U;
      static constexpr std::uint32_t kCameraAerialPerspective = 6U;
      static constexpr std::uint32_t kVolumetricFog = 10U;
      static constexpr std::uint32_t kSceneColor = 11U;

      const graphics::Texture* texture { nullptr };
      ShaderVisibleIndex srv { kInvalidShaderVisibleIndex };
      std::uint32_t id { 0U };
      bool metering { false };
      bool coverage { false };
      bool transmittance { false };
      float error_budget_share { 1.0F };
      //! Known RGB amplification after storage; transmittance is not scaled.
      float consumer_rgb_gain { 1.0F };
      //! Require this frame's whole-scene reference/candidate certificate.
      bool composed_error { false };
    };

    //! Capture the absolute RGB maximum before environment attenuation (in P
    //! units).
    [[nodiscard]] OXGN_VRTX_API auto CapturePreEnvironmentRange(
      RenderContext& ctx, graphics::CommandRecorder& recorder,
      const FrameLease& frame, const graphics::Texture& source,
      ShaderVisibleIndex source_srv) -> bool;
    //! Check final accumulation before metering, preserving earlier opaque
    //! inputs.
    [[nodiscard]] OXGN_VRTX_API auto CheckSceneColorRange(RenderContext& ctx,
      graphics::CommandRecorder& recorder, const FrameLease& frame,
      const graphics::Texture& source, ShaderVisibleIndex source_srv) -> bool;
    //! Recorded certificates are cleared if their recording is discarded.
    [[nodiscard]] auto HasPreEnvironmentRange(const FrameLease& frame) const
      -> bool
    {
      return frame && recorded_composition_input_.contains(frame.get());
    }

    //! Propagate only retained AP store error through the opaque radiance
    //! transfer.
    //! True means recorded; inspect the GPU record after successful submission.
    [[nodiscard]] OXGN_VRTX_API auto PropagateOpaqueApError(RenderContext& ctx,
      graphics::CommandRecorder& recorder, const FrameLease& frame,
      float scattering_strength) -> bool;
    [[nodiscard]] auto HasOpaqueApError(const FrameLease& frame) const -> bool
    {
      return frame && recorded_opaque_ap_error_.contains(frame.get());
    }

    //! Gather reference neighbor differences for a filtered sky/AP/fog product.
    //! True means recorded; GPU flags must also show complete valid inputs.
    [[nodiscard]] OXGN_VRTX_API auto GatherFilterGradients(RenderContext& ctx,
      graphics::CommandRecorder& recorder, const FrameLease& frame,
      const HdrProduct& product) -> bool;
    [[nodiscard]] OXGN_VRTX_API auto HasFilterGradients(
      const FrameLease& frame, std::uint32_t product) const -> bool;

    //! Evaluate FP32 reference products without granting normal-mode admission.
    enum class SuitabilityScale : std::uint8_t { kCandidate, kCurrentFrame };
    [[nodiscard]] OXGN_VRTX_API auto EvaluateFp16Products(RenderContext& ctx,
      graphics::CommandRecorder& recorder, const FrameLease& frame,
      const ResolvedPostProcessConfig& config,
      std::span<const HdrProduct> products, const Inputs& metering,
      SuitabilityScale scale = SuitabilityScale::kCandidate) -> bool;
    struct EligibilityInputs {
      std::uint64_t product_layout_revision { 0U };
      std::uint32_t expected_products { 0U };
      bool invalidate_previous { false };
    };
    //! Publish bounded GPU eligibility after a recorded complete product
    //! check.
    [[nodiscard]] OXGN_VRTX_API auto FinalizeFp16Suitability(RenderContext& ctx,
      graphics::CommandRecorder& recorder, const FrameLease& frame,
      const EligibilityInputs& inputs) -> bool;

    //! Check the current frame's FP32 SceneColor before writing its FP16
    //! resolve. Call after the exposure solve. True means recorded, not
    //! suitable: the GPU suitability report gates all destination writes. A
    //! rejected destination remains untouched and must not be published as
    //! valid or sampled downstream.
    [[nodiscard]] OXGN_VRTX_API auto ConvertCheckedSceneColor(
      RenderContext& ctx, graphics::CommandRecorder& recorder,
      const FrameLease& frame, const ResolvedPostProcessConfig& config,
      const Inputs& inputs, graphics::Texture& destination,
      ShaderVisibleIndex destination_uav) -> bool;

    OXGN_VRTX_API explicit ExposurePass(Renderer& renderer);
    OXGN_VRTX_API ~ExposurePass();

    ExposurePass(const ExposurePass&) = delete;
    auto operator=(const ExposurePass&) -> ExposurePass& = delete;
    ExposurePass(ExposurePass&&) = delete;
    auto operator=(ExposurePass&&) -> ExposurePass& = delete;

    [[nodiscard]] OXGN_VRTX_API auto Execute(RenderContext& ctx,
      graphics::CommandRecorder& recorder,
      const ResolvedPostProcessConfig& config, const Inputs& inputs) -> Result;
    //! GPU-only numerical resolve; publication must precede dependent HDR work.
    [[nodiscard]] OXGN_VRTX_API auto ResolveFrame(RenderContext& ctx,
      graphics::CommandRecorder& recorder,
      const ResolvedPostProcessConfig& config, const FrameInputs& inputs)
      -> FrameLease;
    OXGN_VRTX_API auto OnFrameStart(
      frame::SequenceNumber sequence, frame::Slot slot) -> void;
    OXGN_VRTX_API auto RemoveViewState(
      CompositionView::ViewStateHandle view_state_handle) -> void;
    OXGN_VRTX_API auto PreserveRemovedSource(
      const std::shared_ptr<const ExposureSourceLoss>& loss,
      const Source& source,
      CompositionView::ViewStateHandle only_consumer
      = CompositionView::kInvalidViewStateHandle) -> void;

  private:
    static constexpr std::size_t kAverageConstantWordCount = 32U;
    static constexpr std::size_t kFrameConstantWordCount = 12U;

    auto RecordSceneRange(RenderContext& ctx,
      graphics::CommandRecorder& recorder, const FrameLease& frame,
      const graphics::Texture& source, ShaderVisibleIndex source_srv,
      bool capture_opaque_input) -> bool;
    auto RecordSceneRangeCommands(RenderContext& ctx,
      graphics::CommandRecorder& recorder, const FrameResources& frame,
      const graphics::Texture& source, ShaderVisibleIndex source_srv,
      bool capture_opaque_input) -> void;
    friend struct ::oxygen::vortex::testing::RendererPublicationProbe;
    struct PerViewExposureState {
      StateLease latest;
      std::optional<frame::SequenceNumber> submitted_frame;
      struct BorrowSelection {
        StateLease state;
        Source source;
        std::uint64_t consumer_lifetime;
      };
      std::optional<BorrowSelection> selected_borrow;
      struct PendingSourceLoss {
        std::shared_ptr<const ExposureSourceLoss> event;
        Source source;
        StateLease fallback;
        std::uint64_t consumer_lifetime;
      };
      std::optional<PendingSourceLoss> source_loss;
    };

    struct PendingViewState {
      const graphics::CommandRecorder* recorder { nullptr };
      PerViewExposureState state;
    };

    //! Retains a same-frame bootstrap and removes it on discarded work.
    void CacheBootstrap(graphics::CommandRecorder& recorder,
      CompositionView::ViewStateHandle handle, StateLease state);

    //! Stages history changes until this recording resolves successfully.
    auto PendingHistory(graphics::CommandRecorder& recorder,
      CompositionView::ViewStateHandle handle) -> PerViewExposureState&;
    //! Tracks the exclusive frame writer until its recording resolves.
    void TrackFrameRecording(
      graphics::CommandRecorder& recorder, const FrameResources& frame);

    auto EnsurePipelines() -> void;
    auto PreparePublishers(RenderContext& ctx) -> void;
    auto AcquireFrame(bool fp32_only) -> std::shared_ptr<FrameResources>;
    auto RestoreFrameFallback(RenderContext& ctx,
      graphics::CommandRecorder& recorder,
      const ResolvedPostProcessConfig& config, const FrameResources& frame,
      StateLease fallback) -> bool;
    auto RecordState(RenderContext& ctx, graphics::CommandRecorder& recorder,
      const ResolvedPostProcessConfig& config, const Inputs& inputs,
      const StateLease& previous, const StateLease& borrowed,
      bool bootstrap = false, bool source_loss = false,
      std::shared_ptr<StateResources> reserved = {}) -> StateLease;
    auto AcquireState() -> std::shared_ptr<StateResources>;
    auto EnsureHistogramBuffer(StateResources& state) -> void;
    auto PublishHistogramConstants(RenderContext& ctx, const Inputs& inputs,
      const ResolvedPostProcessConfig& config, const StateResources& state)
      -> ShaderVisibleIndex;
    auto UpdateAverageConstants(RenderContext& ctx,
      graphics::CommandRecorder& recorder,
      const ResolvedPostProcessConfig& config, const StateResources& state,
      ShaderVisibleIndex targets_srv, ShaderVisibleIndex previous_srv,
      const Inputs& inputs, ShaderVisibleIndex borrowed_srv, bool bootstrap,
      bool metering, bool source_loss) -> void;
    auto ReleaseExposureResources() -> void;

    Renderer& renderer_;
    std::unique_ptr<::oxygen::vortex::internal::PerViewStructuredPublisher<
      ExposureTargetData>>
      target_publisher_;
    std::optional<frame::SequenceNumber> target_frame_;
    std::unique_ptr<::oxygen::vortex::internal::PerViewStructuredPublisher<
      std::array<std::uint32_t, 16U>>>
      constants_publisher_;
    std::unique_ptr<::oxygen::vortex::internal::PerViewStructuredPublisher<
      std::array<std::uint32_t, kAverageConstantWordCount>>>
      average_constants_publisher_;
    std::optional<graphics::ComputePipelineDesc> clear_pipeline_;
    std::optional<graphics::ComputePipelineDesc> histogram_pipeline_;
    std::optional<graphics::ComputePipelineDesc> average_pipeline_;
    std::optional<graphics::ComputePipelineDesc> frame_pipeline_;
    std::optional<graphics::ComputePipelineDesc> fallback_pipeline_;
    std::optional<graphics::ComputePipelineDesc> convert_pipeline_;
    std::optional<graphics::ComputePipelineDesc> eligibility_pipeline_;
    std::array<std::optional<graphics::ComputePipelineDesc>, 4>
      suitability_pipelines_;
    std::unique_ptr<::oxygen::vortex::internal::PerViewStructuredPublisher<
      std::array<std::uint32_t, 32U>>>
      suitability_constants_publisher_;
    std::unique_ptr<::oxygen::vortex::internal::PerViewStructuredPublisher<
      std::array<std::uint32_t, 8U>>>
      conversion_constants_publisher_;
    std::unique_ptr<::oxygen::vortex::internal::PerViewStructuredPublisher<
      std::array<std::uint32_t, kFrameConstantWordCount>>>
      frame_constants_publisher_;
    std::vector<std::shared_ptr<FrameResources>> frame_pool_;
    std::map<std::pair<ViewId, CompositionView::ViewStateHandle>, FrameLease>
      resolved_frames_;
    std::unordered_set<const FrameResources*> recorded_suitability_;
    std::unordered_set<const FrameResources*> recorded_conversion_;
    std::unordered_set<const FrameResources*> recorded_composition_input_;
    std::unordered_set<const FrameResources*> recorded_opaque_ap_error_;
    // Current-frame producer identity for the recorded gradient certificate.
    std::unordered_map<const FrameResources*, std::array<HdrProduct, 3U>>
      recorded_filter_gradients_;
    std::array<std::vector<FrameLease>, frame::kFramesInFlight.get()>
      frame_bindings_;
    std::vector<std::shared_ptr<StateResources>> state_pool_;
    std::array<std::vector<StateLease>, frame::kFramesInFlight.get()>
      frame_states_;
    std::unordered_map<CompositionView::ViewStateHandle, StateLease>
      prior_states_;
    std::unordered_map<CompositionView::ViewStateHandle, StateLease>
      bootstrap_states_;
    std::unordered_map<CompositionView::ViewStateHandle, PerViewExposureState>
      exposure_states_;
    std::unordered_map<CompositionView::ViewStateHandle, PendingViewState>
      pending_view_states_;
    std::unordered_map<const FrameResources*, const graphics::CommandRecorder*>
      pending_frame_recorders_;
  };

} // namespace postprocess

} // namespace oxygen::vortex
