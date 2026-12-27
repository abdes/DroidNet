//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Time/SimulationClock.h>
#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/AllocationBudget.h>
#include <Oxygen/Graphics/Common/Types/Color.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsService.h>
#include <Oxygen/Vortex/Environment/Types/IblCaptureLease.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>
#include <Oxygen/Vortex/SurfaceLayerSource.h>
#include <Oxygen/Vortex/Types/CompositingTask.h>
#include <Oxygen/Vortex/Types/EnvironmentLightingState.h>
#include <Oxygen/Vortex/Types/ExposureSettingsStatus.h>
#include <Oxygen/Vortex/Types/ExposureTransition.h>
#include <Oxygen/Vortex/Types/GroundGridConfig.h>
#include <Oxygen/Vortex/Types/ResidentContentRevision.h>
#include <Oxygen/Vortex/Types/SkyLightRuntimeState.h>
#include <Oxygen/Vortex/Types/ViewConstants.h>
#include <Oxygen/Vortex/Types/ViewHistoryFrameBindings.h>
#include <Oxygen/Vortex/Types/ViewOutline.h>
#include <Oxygen/Vortex/Types/ViewOverlay.h>
#include <Oxygen/Vortex/Types/ViewPick.h>
#include <Oxygen/Vortex/Types/ViewRenderStatus.h>
#include <Oxygen/Vortex/ViewExtension.h>
#include <Oxygen/Vortex/ViewFeatureProfile.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::graphics {
class Buffer;
class CommandRecorder;
class Framebuffer;
class Surface;
class Texture;
} // namespace oxygen::graphics

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::scene {
class Scene;
class SceneNode;
} // namespace oxygen::scene

namespace oxygen::scenesync {
class RuntimeMotionProducerModule;
} // namespace oxygen::scenesync

namespace oxygen {
class Graphics;
class IAsyncEngine;
namespace console {
  class Console;
} // namespace console
} // namespace oxygen

namespace oxygen::vortex::internal {
template <typename RenderContextT> class BasicRenderContextPool;
class CompositingPass;
struct CompositingPassConfig;
class DeformationHistoryCache;
class GpuTimelineProfiler;
class PreviousViewHistoryCache;
class SurfaceLayers;
template <typename RendererT> class BasicRenderContextMaterializer;
} // namespace oxygen::vortex::internal

namespace oxygen::commands {
struct CommandResult;
} // namespace oxygen::commands

namespace oxygen::vortex::resources {
class GeometryResidency;
class MaterialResidency;
class TextureResidency;
} // namespace oxygen::vortex::resources

namespace oxygen::vortex::upload {
class InlineTransfersCoordinator;
class StagingProvider;
class UploadCoordinator;
} // namespace oxygen::vortex::upload

namespace oxygen::vortex {

namespace testing {
  struct RendererPublicationProbe;
}

class RowWritePass;
class SceneRenderer;
struct RendererPublicationState;
struct LocalShadowSettings;

class Renderer : public engine::EngineModule {
  OXYGEN_TYPED(Renderer)

public:
  struct ValidationIssue {
    std::string code;
    std::string message;
  };

  struct ValidationReport {
    std::vector<ValidationIssue> issues;

    [[nodiscard]] auto Ok() const noexcept -> bool { return issues.empty(); }
  };

  struct FrameSessionInput {
    frame::Slot frame_slot { frame::kInvalidSlot };
    frame::SequenceNumber frame_sequence { 1U };
    float delta_time_seconds { time::SimulationClock::kMinDeltaTimeSeconds };
    observer_ptr<scene::Scene> scene { nullptr };
  };

  struct OutputTargetInput {
    observer_ptr<graphics::Framebuffer> framebuffer { nullptr };
  };

  struct ResolvedViewInput {
    ViewId view_id {};
    ResolvedView value;
  };

  struct PreparedFrameInput {
    PreparedSceneFrame value {};
  };

  struct CoreShaderInputsInput {
    ViewId view_id {};
    ViewConstants value;
  };

  struct RuntimeViewPublishInput {
    CompositionView composition_view {};
    observer_ptr<graphics::Framebuffer> render_target { nullptr };
    observer_ptr<graphics::Framebuffer> composite_source { nullptr };
  };

  struct RuntimeCompositionLayer {
    ViewId intent_view_id { kInvalidViewId };
    ViewPort viewport {};
    float opacity { 1.0F };
  };

  struct RuntimeTextureCompositionLayer {
    std::shared_ptr<graphics::Texture> source_texture;
    ViewPort viewport {};
    float opacity { 1.0F };
    std::string debug_name;
  };

  struct RuntimeCompositionInput {
    std::vector<RuntimeCompositionLayer> layers;
    std::vector<RuntimeTextureCompositionLayer> texture_layers;
    std::shared_ptr<graphics::Framebuffer> composite_target;
    std::shared_ptr<graphics::Surface> target_surface;
  };

  class ValidatedSinglePassHarnessContext {
  public:
    OXGN_VRTX_API ~ValidatedSinglePassHarnessContext();

    OXYGEN_MAKE_NON_COPYABLE(ValidatedSinglePassHarnessContext)
    OXGN_VRTX_API ValidatedSinglePassHarnessContext(
      ValidatedSinglePassHarnessContext&& other) noexcept;
    OXGN_VRTX_API auto operator=(
      ValidatedSinglePassHarnessContext&& other) noexcept
      -> ValidatedSinglePassHarnessContext&;

    [[nodiscard]] auto GetRenderContext() noexcept -> RenderContext&
    {
      return *render_context_;
    }

    [[nodiscard]] auto GetRenderContext() const noexcept -> const RenderContext&
    {
      return *render_context_;
    }

  private:
    template <typename RendererT>
    friend class internal::BasicRenderContextMaterializer;

    OXGN_VRTX_API ValidatedSinglePassHarnessContext(Renderer& renderer,
      FrameSessionInput session, ViewId view_id,
      observer_ptr<const graphics::Framebuffer> pass_target,
      const ResolvedView& resolved_view,
      const PreparedSceneFrame& prepared_frame,
      std::optional<ViewConstants> core_shader_inputs);

    auto RebindCurrentViewPointers() noexcept -> void;
    auto Release() noexcept -> void;

    observer_ptr<Renderer> renderer_ { nullptr };
    std::unique_ptr<RenderContext> render_context_ {
      std::make_unique<RenderContext>(),
    };
    std::optional<ResolvedView> current_resolved_view_;
    std::optional<PreparedSceneFrame> current_prepared_frame_;
    bool active_ { false };
  };

  class SinglePassHarnessFacade {
  public:
    OXGN_VRTX_API explicit SinglePassHarnessFacade(Renderer& renderer) noexcept;
    ~SinglePassHarnessFacade() = default;

    OXYGEN_MAKE_NON_COPYABLE(SinglePassHarnessFacade)
    OXYGEN_DEFAULT_MOVABLE(SinglePassHarnessFacade)

    OXGN_VRTX_API auto SetFrameSession(FrameSessionInput session)
      -> SinglePassHarnessFacade&;
    OXGN_VRTX_API auto SetOutputTarget(OutputTargetInput target)
      -> SinglePassHarnessFacade&;
    OXGN_VRTX_API auto SetResolvedView(ResolvedViewInput view)
      -> SinglePassHarnessFacade&;
    OXGN_VRTX_API auto SetPreparedFrame(PreparedFrameInput frame)
      -> SinglePassHarnessFacade&;
    OXGN_VRTX_API auto SetCoreShaderInputs(CoreShaderInputsInput inputs)
      -> SinglePassHarnessFacade&;

    OXGN_VRTX_NDAPI auto CanFinalize() const -> bool;
    OXGN_VRTX_API auto Validate() const -> ValidationReport;
    OXGN_VRTX_API auto Finalize()
      -> oxygen::Result<ValidatedSinglePassHarnessContext, ValidationReport>;

  private:
    observer_ptr<Renderer> renderer_ { nullptr };
    std::optional<FrameSessionInput> frame_session_;
    std::optional<OutputTargetInput> output_target_;
    std::optional<ResolvedViewInput> resolved_view_;
    std::optional<PreparedFrameInput> prepared_frame_;
    std::optional<CoreShaderInputsInput> core_shader_inputs_;
  };

  using RenderGraphHarnessInput = std::function<co::Co<void>(
    ViewId view_id, const RenderContext&, graphics::CommandRecorder&)>;

  class ValidatedRenderGraphHarness {
  public:
    ~ValidatedRenderGraphHarness() = default;

    ValidatedRenderGraphHarness(ValidatedSinglePassHarnessContext context,
      RenderGraphHarnessInput graph, ViewId view_id)
      : context_(std::move(context))
      , graph_(std::move(graph))
      , view_id_(view_id)
    {
    }

    OXYGEN_MAKE_NON_COPYABLE(ValidatedRenderGraphHarness)
    OXYGEN_DEFAULT_MOVABLE(ValidatedRenderGraphHarness)

    [[nodiscard]] auto GetRenderContext() noexcept -> RenderContext&
    {
      return context_.GetRenderContext();
    }

    [[nodiscard]] auto GetRenderContext() const noexcept -> const RenderContext&
    {
      return context_.GetRenderContext();
    }

    [[nodiscard]] auto GetViewId() const noexcept -> ViewId { return view_id_; }

    // Awaited immediately by the caller that owns the recorder, like every
    // render pass Execute.
    auto Execute(graphics::CommandRecorder& recorder) const -> co::Co<void>
    {
      const auto& render_context = context_.GetRenderContext();
      render_context.ClearRegisteredPasses();
      co_await graph_(view_id_, render_context, recorder);
    }

  private:
    ValidatedSinglePassHarnessContext context_;
    RenderGraphHarnessInput graph_;
    ViewId view_id_ {};
  };

  class RenderGraphHarnessFacade {
  public:
    OXGN_VRTX_API explicit RenderGraphHarnessFacade(
      Renderer& renderer) noexcept;
    ~RenderGraphHarnessFacade() = default;

    OXYGEN_MAKE_NON_COPYABLE(RenderGraphHarnessFacade)
    OXYGEN_DEFAULT_MOVABLE(RenderGraphHarnessFacade)

    OXGN_VRTX_API auto SetFrameSession(FrameSessionInput session)
      -> RenderGraphHarnessFacade&;
    OXGN_VRTX_API auto SetOutputTarget(OutputTargetInput target)
      -> RenderGraphHarnessFacade&;
    OXGN_VRTX_API auto SetResolvedView(ResolvedViewInput view)
      -> RenderGraphHarnessFacade&;
    OXGN_VRTX_API auto SetPreparedFrame(PreparedFrameInput frame)
      -> RenderGraphHarnessFacade&;
    OXGN_VRTX_API auto SetCoreShaderInputs(CoreShaderInputsInput inputs)
      -> RenderGraphHarnessFacade&;
    OXGN_VRTX_API auto SetRenderGraph(RenderGraphHarnessInput graph)
      -> RenderGraphHarnessFacade&;

    OXGN_VRTX_NDAPI auto CanFinalize() const -> bool;
    OXGN_VRTX_API auto Validate() const -> ValidationReport;
    OXGN_VRTX_API auto Finalize()
      -> oxygen::Result<ValidatedRenderGraphHarness, ValidationReport>;

  private:
    observer_ptr<Renderer> renderer_ { nullptr };
    std::optional<FrameSessionInput> frame_session_;
    std::optional<OutputTargetInput> output_target_;
    std::optional<ResolvedViewInput> resolved_view_;
    std::optional<PreparedFrameInput> prepared_frame_;
    std::optional<CoreShaderInputsInput> core_shader_inputs_;
    std::optional<RenderGraphHarnessInput> render_graph_;
  };

  struct SceneSourceInput {
    observer_ptr<scene::Scene> scene { nullptr };
  };

  class OffscreenSceneViewInput {
  public:
    OXGN_VRTX_API OffscreenSceneViewInput();
    OXGN_VRTX_API OffscreenSceneViewInput(const OffscreenSceneViewInput& other);
    OXGN_VRTX_API OffscreenSceneViewInput(
      OffscreenSceneViewInput&& other) noexcept;
    OXGN_VRTX_API auto operator=(const OffscreenSceneViewInput& other)
      -> OffscreenSceneViewInput&;
    OXGN_VRTX_API auto operator=(OffscreenSceneViewInput&& other) noexcept
      -> OffscreenSceneViewInput&;
    ~OffscreenSceneViewInput() = default;

    OXGN_VRTX_NDAPI static auto FromCamera(std::string name, ViewId view_id,
      const View& view, const scene::SceneNode& camera)
      -> OffscreenSceneViewInput;

    OXGN_VRTX_API auto SetWithAtmosphere(bool enabled)
      -> OffscreenSceneViewInput&;
    OXGN_VRTX_API auto SetWithHeightFog(bool enabled)
      -> OffscreenSceneViewInput&;
    OXGN_VRTX_API auto SetClearColor(const graphics::Color& clear_color)
      -> OffscreenSceneViewInput&;
    OXGN_VRTX_API auto SetForceWireframe(bool enabled)
      -> OffscreenSceneViewInput&;
    OXGN_VRTX_API auto SetExposureSourceViewId(ViewId view_id)
      -> OffscreenSceneViewInput&;
    //! Set complete view-local exposure intent; nullopt restores scene
    //! inheritance.
    OXGN_VRTX_API auto SetExposureOverride(
      std::optional<scene::ExposureSettings> exposure)
      -> OffscreenSceneViewInput&;
    OXGN_VRTX_API auto SetViewStateHandle(
      CompositionView::ViewStateHandle handle) -> OffscreenSceneViewInput&;

    [[nodiscard]] auto ViewIntent() const noexcept -> const CompositionView&
    {
      return composition_view_;
    }

  private:
    auto SyncName() noexcept -> void;

    std::string name_storage_ { "OffscreenScene" };
    CompositionView composition_view_ {};
  };

  struct OffscreenPipelineInput {
    ShadingMode shading_mode { ShadingMode::kDeferred };
    CompositionView::ViewFeatureProfile feature_profile {
      CompositionView::ViewFeatureProfile::kDefault,
    };

    [[nodiscard]] static constexpr auto Deferred() noexcept
      -> OffscreenPipelineInput
    {
      return OffscreenPipelineInput { .shading_mode = ShadingMode::kDeferred };
    }

    [[nodiscard]] static constexpr auto Forward() noexcept
      -> OffscreenPipelineInput
    {
      return OffscreenPipelineInput { .shading_mode = ShadingMode::kForward };
    }

    [[nodiscard]] static constexpr auto DepthOnly() noexcept
      -> OffscreenPipelineInput
    {
      return OffscreenPipelineInput {
        .feature_profile = CompositionView::ViewFeatureProfile::kDepthOnly,
      };
    }

    [[nodiscard]] static constexpr auto ShadowOnly() noexcept
      -> OffscreenPipelineInput
    {
      return OffscreenPipelineInput {
        .feature_profile = CompositionView::ViewFeatureProfile::kShadowOnly,
      };
    }
  };

  class ValidatedOffscreenSceneSession {
  public:
    ValidatedOffscreenSceneSession(Renderer& renderer,
      FrameSessionInput frame_session, SceneSourceInput scene_source,
      OffscreenSceneViewInput view_intent, OutputTargetInput output_target,
      OffscreenPipelineInput pipeline);
    ~ValidatedOffscreenSceneSession() = default;

    OXYGEN_MAKE_NON_COPYABLE(ValidatedOffscreenSceneSession)
    OXYGEN_DEFAULT_MOVABLE(ValidatedOffscreenSceneSession)

    [[nodiscard]] auto GetViewId() const noexcept -> ViewId
    {
      return view_intent_.ViewIntent().id;
    }

    [[nodiscard]] auto GetPipelineShadingMode() const noexcept -> ShadingMode
    {
      return pipeline_.shading_mode;
    }
    [[nodiscard]] auto GetPipelineFeatureProfile() const noexcept
      -> CompositionView::ViewFeatureProfile
    {
      return pipeline_.feature_profile;
    }

    //! Returns whether recording and submission succeeded. Before saving a
    //! capture, wait for its GPU readback and call IsOutputCaptureEligible().
    OXGN_VRTX_API auto ExecuteNow() -> bool;
    OXGN_VRTX_API auto ExecuteInsideFrame(engine::FrameContext& frame_context)
      -> bool;
    OXGN_VRTX_API auto Execute() -> co::Co<bool>;
    [[nodiscard]] OXGN_VRTX_API auto IsOutputCaptureEligible() const -> bool;

  private:
    observer_ptr<Renderer> renderer_ { nullptr };
    FrameSessionInput frame_session_ {};
    SceneSourceInput scene_source_ {};
    OffscreenSceneViewInput view_intent_;
    OutputTargetInput output_target_ {};
    OffscreenPipelineInput pipeline_ {};
    std::optional<frame::SequenceNumber> executed_sequence_;
  };

  [[nodiscard]] OXGN_VRTX_API auto InspectViewRenderStatus(ViewId view_id) const
    -> std::optional<ViewRenderStatus>;
  //! Whether a published view's auto exposure is still easing toward its
  //! target, as of its latest completed frame. Like a settling status, a host
  //! rendering on demand renders the view again until this clears.
  [[nodiscard]] OXGN_VRTX_API auto IsExposureAdapting(ViewId view_id) const
    -> bool;
  //! Resident content that can change a view's image without a scene edit.
  //! Hosts rendering on demand re-render when successive values differ.
  [[nodiscard]] OXGN_VRTX_API auto GetResidentContentRevision() const noexcept
    -> ResidentContentRevision;
  //! Acquire during the view's publication window, before accepting an
  //! asynchronous IBL inspection/readback. kBusy leaves normal updates intact.
  [[nodiscard]] OXGN_VRTX_API auto AcquireIblCapture(ViewId view)
    -> Result<environment::IblCaptureLease, environment::IblCaptureError>;

  class OffscreenSceneFacade {
  public:
    OXGN_VRTX_API explicit OffscreenSceneFacade(Renderer& renderer) noexcept;
    ~OffscreenSceneFacade() = default;

    OXYGEN_MAKE_NON_COPYABLE(OffscreenSceneFacade)
    OXYGEN_DEFAULT_MOVABLE(OffscreenSceneFacade)

    OXGN_VRTX_API auto SetFrameSession(FrameSessionInput session)
      -> OffscreenSceneFacade&;
    OXGN_VRTX_API auto SetSceneSource(SceneSourceInput scene)
      -> OffscreenSceneFacade&;
    OXGN_VRTX_API auto SetViewIntent(const OffscreenSceneViewInput& view)
      -> OffscreenSceneFacade&;
    OXGN_VRTX_API auto SetOutputTarget(OutputTargetInput target)
      -> OffscreenSceneFacade&;
    OXGN_VRTX_API auto SetPipeline(OffscreenPipelineInput pipeline)
      -> OffscreenSceneFacade&;

    OXGN_VRTX_NDAPI auto CanFinalize() const -> bool;
    OXGN_VRTX_NDAPI auto Validate() const -> ValidationReport;
    OXGN_VRTX_API auto Finalize()
      -> oxygen::Result<ValidatedOffscreenSceneSession, ValidationReport>;

  private:
    observer_ptr<Renderer> renderer_ { nullptr };
    std::optional<FrameSessionInput> frame_session_;
    std::optional<SceneSourceInput> scene_source_;
    std::optional<OffscreenSceneViewInput> view_intent_;
    std::optional<OutputTargetInput> output_target_;
    std::optional<OffscreenPipelineInput> pipeline_;
  };

  struct LastFrameStats {
    double sceneprep_ms { 0.0 };
    double view_render_ms { 0.0 };
    double render_graph_ms { 0.0 };
    double env_update_ms { 0.0 };
    double compositing_ms { 0.0 };
    std::uint32_t views { 0 };
    std::uint32_t scene_views { 0 };
  };

  struct Stats {
    double sceneprep_avg_ms { 0.0 };
    double avg_view_render_ms { 0.0 };
    double avg_render_graph_ms { 0.0 };
    double avg_env_update_ms { 0.0 };
    double avg_compositing_ms { 0.0 };
    LastFrameStats last_frame {};
  };

  using RenderGraphFactory = RenderGraphHarnessInput;

  OXGN_VRTX_API explicit Renderer(
    std::weak_ptr<Graphics> graphics, RendererConfig config);
  OXGN_VRTX_API explicit Renderer(std::weak_ptr<Graphics> graphics,
    RendererConfig config, CapabilitySet capability_families);

  OXYGEN_MAKE_NON_COPYABLE(Renderer)
  OXYGEN_MAKE_NON_MOVABLE(Renderer)

  OXGN_VRTX_API ~Renderer() override;

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "VortexRendererModule";
  }

  [[nodiscard]] auto GetPriority() const noexcept
    -> engine::ModulePriority override
  {
    return engine::kRendererModulePriority;
  }

  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> engine::ModulePhaseMask override
  {
    return engine::MakeModuleMask<core::PhaseId::kFrameStart,
      core::PhaseId::kTransformPropagation, core::PhaseId::kPreRender,
      core::PhaseId::kRender, core::PhaseId::kCompositing,
      core::PhaseId::kFrameEnd>();
  }

  OXGN_VRTX_NDAPI auto OnAttached(observer_ptr<IAsyncEngine> engine) noexcept
    -> bool override;
  OXGN_VRTX_API auto RegisterConsoleBindings(
    observer_ptr<console::Console> console) noexcept -> void override;
  //! `vtx.residency.stats` tells what the residencies of textures, materials
  //! and meshes have, and the memory of lighting, as text and as data.
  OXGN_VRTX_API auto RegisterCommands(
    observer_ptr<commands::CommandRegistry> commands) noexcept -> void override;
  OXGN_VRTX_API auto ApplyConsoleCVars(
    observer_ptr<const console::Console> console) noexcept -> void override;
  OXGN_VRTX_API auto OnShutdown() noexcept -> void override;
  OXGN_VRTX_API auto OnFrameStart(observer_ptr<engine::FrameContext> context)
    -> void override;
  OXGN_VRTX_NDAPI auto OnTransformPropagation(
    observer_ptr<engine::FrameContext> context) -> co::Co<> override;
  OXGN_VRTX_NDAPI auto OnPreRender(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;
  OXGN_VRTX_NDAPI auto OnRender(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;
  OXGN_VRTX_NDAPI auto OnCompositing(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;
  OXGN_VRTX_API auto OnFrameEnd(observer_ptr<engine::FrameContext> context)
    -> void override;

  //! Read accepted exposure settings and existing asynchronous diagnostics for
  //! a published runtime view. Call on the engine frame thread. Shared views
  //! report their source owner. Resolve an intent ID with
  //! ResolvePublishedRuntimeViewId before querying.
  [[nodiscard]] OXGN_VRTX_API auto InspectExposureSettings(ViewId view_id) const
    -> std::optional<ExposureSettingsStatus>;

  //! Queue runtime exposure intent. The renderer allocates the generation.
  //! A producer may queue before first rendering its persistent state handle.
  //! Mode, settings and source ownership are validated at the frame boundary.
  [[nodiscard]] OXGN_VRTX_API auto QueueExposureTransition(
    CompositionView::ViewStateHandle target, ExposureTransitionPolicy policy,
    std::optional<float> seed_ev = {})
    -> Result<ExposureTransitionToken, ExposureTransitionError>;
  //! Resubmit an issued identity without resetting its generation or outcome.
  [[nodiscard]] OXGN_VRTX_API auto RetryExposureTransition(
    const ExposureTransitionToken& token)
    -> Result<ExposureTransitionPhase, ExposureTransitionError>;
  [[nodiscard]] OXGN_VRTX_API auto InspectExposureTransition(
    CompositionView::ViewStateHandle target) const
    -> std::optional<ExposureTransitionStatus>;
  //! Registered persistent source owners, in stable handle order. Borrowers
  //! and stateless views are omitted. This contains no numerical exposure data.
  [[nodiscard]] OXGN_VRTX_API auto GetExposureOwners() const
    -> std::vector<CompositionView::ViewStateHandle>;
  //! Notify a discontinuity before frame capture. Explicit exposure requests
  //! can override its default policy; borrowing views never reset their source.
  [[nodiscard]] OXGN_VRTX_API auto NotifyViewDiscontinuity(
    CompositionView::ViewStateHandle target, ViewDiscontinuity reason)
    -> Result<void, ExposureTransitionError>;

  OXGN_VRTX_API auto RegisterViewRenderGraph(
    ViewId view_id, RenderGraphFactory factory, ResolvedView view) -> void;
  OXGN_VRTX_API auto RegisterResolvedView(ViewId view_id, ResolvedView view)
    -> void;
  //! Invalid exposure ownership leaves the registered view unchanged and
  //! returns kInvalidViewId with a diagnostic.
  OXGN_VRTX_API auto PublishRuntimeCompositionView(
    engine::FrameContext& frame_context, const RuntimeViewPublishInput& input,
    std::optional<ShadingMode> shading_mode_override = std::nullopt) -> ViewId;
  OXGN_VRTX_API auto UpsertPublishedRuntimeView(
    engine::FrameContext& frame_context, ViewId intent_view_id,
    engine::ViewContext view,
    std::optional<ShadingMode> shading_mode_override = std::nullopt,
    std::optional<RenderMode> render_mode_override = std::nullopt,
    CompositionView::ViewStateHandle view_state_handle
    = CompositionView::kInvalidViewStateHandle,
    CompositionView::ViewKind view_kind = CompositionView::ViewKind::kPrimary,
    CompositionView::ViewFeatureProfile feature_profile
    = CompositionView::ViewFeatureProfile::kDefault,
    CompositionView::ViewFeatureMask feature_mask = {},
    std::vector<CompositionView::AuxOutputDesc> produced_aux_outputs = {},
    std::vector<CompositionView::AuxInputDesc> consumed_aux_outputs = {},
    std::string debug_name = {},
    std::optional<scene::ExposureSettings> exposure_override = {},
    std::optional<ShaderDebugMode> shader_debug_mode_override = {}) -> ViewId;
  //! Keep a published runtime view without rendering it this frame.
  /*!
   The view keeps its registration, view state, exposure history and last
   output, and is not pruned as idle; it is left out of this frame's render
   family. The hold lasts for the current frame only. Callers must not compose
   a held view this frame. Returns false when the intent view is not published.
  */
  OXGN_VRTX_API auto HoldPublishedRuntimeView(
    engine::FrameContext& frame_context, ViewId intent_view_id) -> bool;
  OXGN_VRTX_NDAPI auto ResolvePublishedRuntimeViewId(
    ViewId intent_view_id) const noexcept -> ViewId;
  //! Picks a published runtime view the next time it renders.
  /*!
   The rectangle is in the view's published viewport, which includes bars
   around a Fixed-aspect camera image; it is clipped to the rendered image. A
   pending request for the same view is replaced and completes cancelled, as
   does a request for an unknown view or one removed before it renders. The
   completion runs on the engine thread and must not call the renderer.
  */
  OXGN_VRTX_API auto RequestPublishedRuntimeViewPick(
    ViewId intent_view_id, std::shared_ptr<ViewPickRequest> request) -> void;
  //! The outline a published view requested this frame, or null.
  [[nodiscard]] OXGN_VRTX_API auto FindPublishedRuntimeViewOutline(
    ViewId published_view_id) const -> std::shared_ptr<const ViewOutline>;
  //! The editor overlay a published view requested this frame, or null.
  [[nodiscard]] OXGN_VRTX_API auto FindPublishedRuntimeViewOverlay(
    ViewId published_view_id) const -> std::shared_ptr<const ViewOverlay>;
  //! Takes the pick request waiting for a published view's render, if any.
  [[nodiscard]] OXGN_VRTX_API auto TakePublishedRuntimeViewPick(
    ViewId published_view_id) -> std::shared_ptr<ViewPickRequest>;
  auto GetDeformationHistoryCache() noexcept
    -> internal::DeformationHistoryCache&
  {
    return *deformation_history_cache_;
  }
  OXGN_VRTX_NDAPI auto GetRuntimeMotionProducerModule() const noexcept
    -> observer_ptr<scenesync::RuntimeMotionProducerModule>;
  OXGN_VRTX_API auto RemovePublishedRuntimeView(ViewId intent_view_id) -> void;
  OXGN_VRTX_API auto RemovePublishedRuntimeView(
    engine::FrameContext& frame_context, ViewId intent_view_id) -> void;
  //! End a caller-owned persistent offscreen view lifetime between executions.
  /*!
   Supply the same view id and state handle used by the offscreen producer.
   Repeated release is harmless; retained GPU readers retire through normal
   fences. Invalid identities and registered view ownership return false;
   registered views use RemovePublishedRuntimeView instead.
  */
  [[nodiscard]] OXGN_VRTX_API auto ReleaseOffscreenViewState(
    ViewId view_id, CompositionView::ViewStateHandle view_state_handle) -> bool;
  OXGN_VRTX_API auto PruneStalePublishedRuntimeViews(
    engine::FrameContext& frame_context) -> std::vector<ViewId>;
  OXGN_VRTX_API auto UnregisterViewRenderGraph(ViewId view_id) -> void;
  //! Puts the layers onto the target, in their order. What none of them covers
  //! is black.
  OXGN_VRTX_API auto RegisterRuntimeComposition(
    const RuntimeCompositionInput& input) -> void;
  OXGN_VRTX_API auto RegisterComposition(CompositionSubmission submission,
    std::shared_ptr<graphics::Surface> target_surface) -> void;
  OXGN_VRTX_API auto RegisterViewExtension(ViewExtensionPtr extension) -> void;
  //! Draws `source` over everything composited on `surface` from the next
  //! frame on. The caller owns the source and unregisters it before
  //! destroying it.
  OXGN_VRTX_NDAPI auto RegisterSurfaceLayerSource(
    CompositionView::SurfaceRouteId surface,
    observer_ptr<SurfaceLayerSource> source) -> SurfaceLayerToken;
  //! Stops drawing the source; an unknown token is ignored.
  OXGN_VRTX_API auto UnregisterSurfaceLayerSource(SurfaceLayerToken token)
    -> void;

  OXGN_VRTX_API auto ForSinglePassHarness() -> SinglePassHarnessFacade;
  OXGN_VRTX_API auto ForRenderGraphHarness() -> RenderGraphHarnessFacade;
  OXGN_VRTX_API auto ForOffscreenScene() -> OffscreenSceneFacade;

  OXGN_VRTX_NDAPI auto GetStats() const noexcept -> Stats;
  OXGN_VRTX_API auto ResetStats() noexcept -> void;

  [[nodiscard]] auto GetCapabilityFamilies() const noexcept -> CapabilitySet
  {
    return capability_families_;
  }

  [[nodiscard]] auto GetShadowQualityTier() const noexcept -> ShadowQualityTier
  {
    return config_.shadow_quality_tier;
  }

  [[nodiscard]] auto HasCapability(
    const RendererCapabilityFamily family) const noexcept -> bool
  {
    return HasAllCapabilities(capability_families_, family);
  }

  [[nodiscard]] auto ValidateCapabilityRequirements(
    const PipelineCapabilityRequirements requirements) const noexcept
    -> PipelineCapabilityValidation
  {
    return vortex::ValidateCapabilityRequirements(
      capability_families_, requirements);
  }

  OXGN_VRTX_API auto SetShaderDebugMode(ShaderDebugMode mode) noexcept -> void;
  OXGN_VRTX_NDAPI auto GetShaderDebugMode() const noexcept -> ShaderDebugMode;
  OXGN_VRTX_API auto SetRenderMode(RenderMode mode) noexcept -> void;
  OXGN_VRTX_NDAPI auto GetRenderMode() const noexcept -> RenderMode;
  OXGN_VRTX_API auto SetWireframeColor(const graphics::Color& color) noexcept
    -> void;
  [[nodiscard]] OXGN_VRTX_NDAPI auto GetWireframeColor() const noexcept
    -> const graphics::Color&;
  OXGN_VRTX_NDAPI auto GetDiagnosticsService() noexcept -> DiagnosticsService&;
  OXGN_VRTX_NDAPI auto GetDiagnosticsService() const noexcept
    -> const DiagnosticsService&;
  OXGN_VRTX_API auto SetGroundGridConfig(
    const GroundGridConfig& config) noexcept -> void;
  [[nodiscard]] OXGN_VRTX_NDAPI auto GetGroundGridConfig() const noexcept
    -> const GroundGridConfig&
  {
    return ground_grid_config_;
  }
  [[nodiscard]] OXGN_VRTX_API auto
  GetLastEnvironmentLightingState() const noexcept -> EnvironmentLightingState;
  //! Last sky-light decision for this scene, retained between render frames.
  [[nodiscard]] OXGN_VRTX_API auto InspectSkyLight(
    const scene::Scene& scene) const -> SkyLightRuntimeState;

  OXGN_VRTX_API auto IsViewReady(ViewId view_id) const -> bool;
  //! Why `session` cannot run against the renderer's current frame, if it
  //! cannot: a session may not precede the current frame, and one inside it
  //! must use its slot.
  [[nodiscard]] OXGN_VRTX_API auto CheckFrameSession(
    const FrameSessionInput& session) const -> std::optional<ValidationIssue>;
  OXGN_VRTX_API auto GetGraphics() -> std::shared_ptr<Graphics>;
  [[nodiscard]] OXGN_VRTX_API auto GetLocalFogEnabled() const noexcept -> bool;
  [[nodiscard]] OXGN_VRTX_API auto
  GetLocalFogGlobalStartDistanceMeters() const noexcept -> float;
  [[nodiscard]] OXGN_VRTX_API auto
  GetLocalFogRenderIntoVolumetricFog() const noexcept -> bool;
  [[nodiscard]] OXGN_VRTX_API auto
  GetLocalFogMaxDensityIntoVolumetricFog() const noexcept -> float;
  [[nodiscard]] OXGN_VRTX_API auto
  GetVolumetricFogDirectionalShadowsEnabled() const noexcept -> bool;
  [[nodiscard]] OXGN_VRTX_API auto
  GetVolumetricFogTemporalReprojectionEnabled() const noexcept -> bool;
  [[nodiscard]] OXGN_VRTX_API auto
  GetVolumetricFogJitterEnabled() const noexcept -> bool;
  [[nodiscard]] OXGN_VRTX_API auto
  GetVolumetricFogHistoryMissSupersampleCount() const noexcept -> std::uint32_t;
  [[nodiscard]] OXGN_VRTX_API auto GetLocalFogTilePixelSize() const noexcept
    -> std::uint32_t;
  [[nodiscard]] OXGN_VRTX_API auto
  GetLocalFogTileMaxInstanceCount() const noexcept -> std::uint32_t;
  [[nodiscard]] OXGN_VRTX_API auto GetLocalFogUseHzb() const noexcept -> bool;
  [[nodiscard]] OXGN_VRTX_API auto GetAerialPerspectiveLutWidth() const noexcept
    -> std::uint32_t;
  [[nodiscard]] OXGN_VRTX_API auto
  GetAerialPerspectiveLutDepthResolution() const noexcept -> std::uint32_t;
  [[nodiscard]] OXGN_VRTX_API auto
  GetAerialPerspectiveLutDepthKm() const noexcept -> float;
  [[nodiscard]] OXGN_VRTX_API auto
  GetAerialPerspectiveLutSampleCountMaxPerSlice() const noexcept -> float;
  [[nodiscard]] OXGN_VRTX_API auto GetOcclusionEnabled() const noexcept -> bool;

  //! What the console asks of the shadow maps of local lights now.
  OXGN_VRTX_NDAPI auto GetLocalShadowSettings() const noexcept
    -> LocalShadowSettings;
  //! The most memory for lighting and shadows: what the host started with, or
  //! what the console asks for now.
  OXGN_VRTX_NDAPI auto GetLightingMemoryLimit() const noexcept -> SizeBytes;
  //! Whether lights that request contact shadows get them
  //! (`vtx.shadows.contact.enable`).
  [[nodiscard]] OXGN_VRTX_API auto GetContactShadowsEnabled() const noexcept
    -> bool;
  OXGN_VRTX_NDAPI auto GetStagingProvider() -> upload::StagingProvider&;
  OXGN_VRTX_NDAPI auto GetLightingStagingProvider() -> upload::StagingProvider&;
  [[nodiscard]] auto GetLightingAllocationBudget() const noexcept
    -> const std::shared_ptr<graphics::AllocationBudget>&
  {
    return lighting_allocation_budget_;
  }

  OXGN_VRTX_NDAPI auto GetInlineTransfersCoordinator()
    -> upload::InlineTransfersCoordinator&;
  OXGN_VRTX_NDAPI auto GetUploadCoordinator() -> upload::UploadCoordinator&;
  [[nodiscard]] OXGN_VRTX_NDAPI auto GetAssetLoader() const noexcept
    -> observer_ptr<content::IAssetLoader>;
  //! The textures on the GPU, for all views, scenes and services. None while
  //! there is no asset loader.
  OXGN_VRTX_NDAPI auto GetTextureResidency()
    -> observer_ptr<resources::TextureResidency>;
  //! The same of materials.
  OXGN_VRTX_NDAPI auto GetMaterialResidency()
    -> observer_ptr<resources::MaterialResidency>;
  //! The same of meshes.
  OXGN_VRTX_NDAPI auto GetGeometryResidency()
    -> observer_ptr<resources::GeometryResidency>;
  //! Writes the rows that changed on the GPU.
  [[nodiscard]] auto GetRowWritePass() const noexcept
    -> observer_ptr<RowWritePass>
  {
    return observer_ptr { row_write_pass_.get() };
  }

private:
  friend class SceneRenderer;
  friend class PostProcessService;
  friend struct testing::RendererPublicationProbe;

  struct ExposureTransitionEntry {
    std::uint64_t lifetime { 0U };
    std::uint64_t generation { 0U };
    std::uint64_t submitted_generation { 0U };
    bool implicit_request { false };
    std::uint32_t pending_discontinuities { 0U };
    std::uint32_t captured_discontinuities { 0U };
    bool world_observed { false };
    std::weak_ptr<const scene::Scene> world;
    const scene::Scene* world_pointer { nullptr };
    std::optional<ExposureTransitionStatus> status;
    std::optional<frame::SequenceNumber> captured_frame;
    std::optional<ExposureTransitionToken> captured_request;
    std::optional<ExposureTransitionError> captured_rejection;
  };
  std::unordered_map<CompositionView::ViewStateHandle, ExposureTransitionEntry>
    exposure_transitions_;

  auto CaptureExposureTransition(CompositionView::ViewStateHandle target,
    frame::SequenceNumber frame) -> std::optional<ExposureTransitionToken>;
  auto IssueExposureTransitionLocked(CompositionView::ViewStateHandle target,
    ExposureTransitionPolicy policy, std::optional<float> seed_ev,
    bool implicit) -> Result<ExposureTransitionToken, ExposureTransitionError>;
  auto PrepareExposureTransition(CompositionView::ViewStateHandle target,
    ExposureTransitionPolicy policy, frame::SequenceNumber frame,
    bool suppressed) -> void;
  auto RequestExposureRecovery(CompositionView::ViewStateHandle target,
    std::uint64_t lifetime, std::uint64_t generation) -> void;
  auto ObserveExposureWorld(
    CompositionView::ViewStateHandle target, const scene::Scene* world) -> void;
  auto CapturedViewDiscontinuities(CompositionView::ViewStateHandle target,
    frame::SequenceNumber frame) const -> std::uint32_t;
  auto EnsureExposureLifetime(CompositionView::ViewStateHandle target)
    -> std::uint64_t;
  auto EnsureExposureLifetimeLocked(CompositionView::ViewStateHandle target)
    -> std::uint64_t;
  auto CapturedExposureRejection(
    CompositionView::ViewStateHandle target, frame::SequenceNumber frame) const
    -> std::optional<ExposureTransitionError>;
  auto RejectUnsubmittedExposureTransition(const ExposureTransitionToken& token,
    ExposureTransitionError error) -> void;
  auto CompleteExposureTransition(const ExposureTransitionToken& token,
    std::uint64_t applied_generation,
    std::optional<ExposureTransitionError> rejection) -> void;
  auto MarkExposureTransitionSubmitted(const ExposureTransitionToken& token)
    -> void;
  auto NeedsExposureAcknowledgement(const ExposureTransitionToken& token) const
    -> bool;
  auto RetireExposureTransitions(CompositionView::ViewStateHandle target)
    -> void;
  struct ExposureSourceIntent {
    ViewId view_id { kInvalidViewId };
    CompositionView::ViewStateHandle handle;
    CompositionView::ViewStateHandle owner;
    std::optional<scene::ExposureSettings> settings;
    std::optional<float> camera_ev;
    bool diagnostic { false };
    std::shared_ptr<const ExposureSourceLoss> source_loss;
  };
  auto GetExposureSourceIntent(ViewId source_view_id) const
    -> std::optional<ExposureSourceIntent>;
  auto ResolveOffscreenExposureSource(const CompositionView& view) const
    -> std::optional<std::pair<ViewId, CompositionView::ViewStateHandle>>;
  auto GetRegisteredExposureIntents() const
    -> std::vector<ExposureSourceIntent>;

  struct PublishedRuntimeViewState {
    ViewId published_view_id { kInvalidViewId };
    frame::SequenceNumber last_seen_frame { 0U };
    std::optional<ShadingMode> shading_mode_override;
    std::optional<RenderMode> render_mode_override;
    std::optional<ShaderDebugMode> shader_debug_mode_override;
    CompositionView::ViewStateHandle view_state_handle {
      CompositionView::kInvalidViewStateHandle
    };
    CompositionView::ViewKind view_kind { CompositionView::ViewKind::kPrimary };
    CompositionView::ViewFeatureProfile feature_profile {
      CompositionView::ViewFeatureProfile::kDefault,
    };
    CompositionView::ViewFeatureMask feature_mask {};
    std::vector<CompositionView::AuxOutputDesc> produced_aux_outputs;
    std::vector<CompositionView::AuxInputDesc> consumed_aux_outputs;
    std::string debug_name;
    std::optional<scene::ExposureSettings> exposure_override;
    ViewId exposure_source_view_id { kInvalidViewId };
    bool pending_exposure_detach { false };
    scene::ExposureSettings inherited_exposure;
    std::shared_ptr<const ExposureSourceLoss> pending_source_loss;
    bool camera_observed { false };
    std::optional<scene::NodeHandle> camera_identity;
    //! Target and camera content rectangles; equal when nothing is framed.
    ViewPort framing_target {};
    ViewPort framing_content {};
    std::shared_ptr<const ViewOutline> outline;
    std::shared_ptr<const ViewOverlay> overlay;
    //! Rectangle already in rendered-image pixels.
    std::shared_ptr<ViewPickRequest> pending_pick;
  };

  //! Caller holds view_state_mutex_; null means unknown, cyclic or forbidden.
  auto ResolvePublishedExposureRootLocked(
    ViewId published_view_id, ViewId forbidden = kInvalidViewId) const
    -> const PublishedRuntimeViewState*;

  struct DetachedPublishedRuntimeViewState {
    ViewId published_view_id { kInvalidViewId };
    CompositionView::ViewStateHandle view_state_handle {
      CompositionView::kInvalidViewStateHandle
    };
    std::shared_ptr<const ExposureSourceLoss> source_loss;
    //! Released after the state lock, so its cancellation runs unlocked.
    std::shared_ptr<ViewPickRequest> pending_pick;
  };

  static constexpr frame::SequenceNumber kPublishedRuntimeViewMaxIdleFrames {
    60
  };

  auto ComposeSurfaceLayers() -> void;
  OXGN_VRTX_API auto PopulateRenderContextViewState(
    RenderContext& render_context, engine::FrameContext& context,
    bool prefer_composite_source) const -> void;
  [[nodiscard]] auto ResolvePublishedRuntimeShadingMode(
    ViewId published_view_id) const noexcept -> std::optional<ShadingMode>;
  [[nodiscard]] auto ResolvePublishedRuntimeRenderMode(
    ViewId published_view_id) const noexcept -> std::optional<RenderMode>;
  [[nodiscard]] auto ResolvePublishedRuntimeFeatureProfile(
    ViewId published_view_id) const noexcept
    -> CompositionView::ViewFeatureProfile;
  //! Target and content rectangles of a published view with framing bars.
  [[nodiscard]] auto ResolvePublishedRuntimeFraming(ViewId intent_view_id) const
    -> std::optional<std::pair<ViewPort, ViewPort>>;
  [[nodiscard]] auto ResolvePublishedRuntimeViewStateHandle(
    ViewId published_view_id) const noexcept
    -> CompositionView::ViewStateHandle;
  auto UpdateViewConstantsFromView(const ResolvedView& view) -> void;
  [[nodiscard]] auto BuildViewHistoryFrameBindings(
    CompositionView::ViewStateHandle view_state_handle,
    const ResolvedView& view, observer_ptr<const scene::Scene> scene)
    -> ViewHistoryFrameBindings;
  auto EnsureSceneRenderer(const CompositionView* composition_view = nullptr)
    -> SceneRenderer&;
  auto EnsureSceneRendererFrameStarted(engine::FrameContext& context) -> void;
  auto EnsurePublicationState(Graphics& gfx) -> RendererPublicationState&;
  auto BeginPublicationFrame(
    Graphics& gfx, frame::SequenceNumber sequence, frame::Slot slot) -> void;
  [[nodiscard]] auto PublishCurrentViewHistoryFrameBindings(
    RenderContext& render_context, RendererPublicationState& publication_state)
    -> Result<ShaderVisibleIndex>;
  //! Log the record that failed and clear the view's b1 record and bindings
  //! slot, so no later pass records against a partial publication.
  auto RejectCurrentViewPublication(RenderContext& render_context,
    std::string_view record, std::error_code error) -> void;
  //! False when the record was not written; the view must be rejected.
  [[nodiscard]] OXGN_VRTX_API auto WriteCurrentViewConstants(
    RenderContext& render_context, Graphics& gfx,
    ShaderVisibleIndex view_frame_bindings_slot) -> bool;
  //! Write the current view constants as a new b1 record; earlier records
  //! stay intact for work already recorded against them.
  [[nodiscard]] auto PublishViewConstantsRecord(
    RenderContext& render_context, Graphics& gfx) -> bool;
  //! The publication functions return false when a required record was not
  //! published; the caller rejects the view.
  [[nodiscard]] auto RefreshCurrentViewFrameBindings(
    RenderContext& render_context, SceneRenderer& scene_renderer) -> bool;
  [[nodiscard]] auto PublishCurrentViewPreSceneFrameBindings(
    RenderContext& render_context, graphics::CommandRecorder& recorder,
    SceneRenderer& scene_renderer) -> bool;
  [[nodiscard]] auto PublishCurrentViewPostSceneFrameBindings(
    RenderContext& render_context, SceneRenderer& scene_renderer) -> bool;
  auto ResetPublicationState() -> void;
  auto DetachPublishedRuntimeViewState(ViewId intent_view_id)
    -> DetachedPublishedRuntimeViewState;
  auto ReleasePooledRenderContext(frame::Slot slot) noexcept -> void;
  auto WireContext(RenderContext& context) -> void;
  //! Has the residencies take away and show what the frame changes. The
  //! materials come after the textures, whose revisions they read.
  auto BeginResidencyFrame() -> void;
  //! What each residency has. One that nobody has used yet is left out.
  [[nodiscard]] auto ReportResidency() const -> commands::CommandResult;
  //! False, after logging why, when the session does not fit the current
  //! frame.
  [[nodiscard]] auto BeginStandaloneFrameExecution(
    const FrameSessionInput& session) -> bool;
  auto InitializeStandaloneCurrentView(RenderContext& render_context,
    std::optional<ResolvedView>& current_resolved_view,
    std::optional<PreparedSceneFrame>& current_prepared_frame, ViewId view_id,
    const ResolvedView& resolved_view, const PreparedSceneFrame& prepared_frame,
    const std::optional<ViewConstants>& view_constants_override) -> void;
  auto EndOffscreenFrame() noexcept -> void;
  auto DispatchSceneRendererPreRender(
    observer_ptr<engine::FrameContext> context) -> co::Co<>;
  auto DispatchSceneRendererRender(observer_ptr<engine::FrameContext> context)
    -> co::Co<>;
  auto DispatchSceneRendererCompositing(
    observer_ptr<engine::FrameContext> context) -> co::Co<>;
  [[nodiscard]] auto SnapshotViewExtensions() const
    -> std::vector<ViewExtensionPtr>;
  auto DispatchViewExtensionsOnFamilyAssembled(
    engine::FrameContext& frame_context, RenderContext& render_context) -> void;
  auto DispatchViewExtensionsOnViewSetup(RenderContext& render_context) -> void;
  auto DispatchViewExtensionsOnPreRenderViewGpu(
    RenderContext& render_context, graphics::CommandRecorder& recorder) -> void;
  auto DispatchViewExtensionsOnPostRenderViewGpu(
    RenderContext& render_context, graphics::CommandRecorder& recorder) -> void;
  auto DispatchViewExtensionsOnPostComposition(
    engine::FrameContext& frame_context,
    CompositionView::SurfaceRouteId surface_id, graphics::Framebuffer& target,
    graphics::CommandRecorder& recorder) -> void;

  std::weak_ptr<Graphics> gfx_weak_;
  observer_ptr<IAsyncEngine> engine_ { nullptr };
  RendererConfig config_ {};
  std::shared_ptr<graphics::AllocationBudget> lighting_allocation_budget_;
  CapabilitySet capability_families_ {
    kPhase1DefaultRuntimeCapabilityFamilies,
  };

  ViewConstants view_const_cpu_;
  std::unique_ptr<upload::UploadCoordinator> uploader_;
  std::shared_ptr<upload::StagingProvider> upload_staging_provider_;
  std::unique_ptr<upload::InlineTransfersCoordinator> inline_transfers_;
  std::shared_ptr<upload::StagingProvider> inline_staging_provider_;
  std::shared_ptr<upload::StagingProvider> lighting_staging_provider_;
  std::shared_ptr<internal::CompositingPass> compositing_pass_;
  std::shared_ptr<internal::CompositingPassConfig> compositing_pass_config_;
  std::unique_ptr<RowWritePass> row_write_pass_;
  std::unique_ptr<resources::TextureResidency> texture_residency_;
  std::unique_ptr<resources::MaterialResidency> material_residency_;
  std::unique_ptr<resources::GeometryResidency> geometry_residency_;
  std::unique_ptr<DiagnosticsService> diagnostics_service_;
  std::unique_ptr<internal::GpuTimelineProfiler> gpu_timeline_profiler_;
  std::unique_ptr<internal::SurfaceLayers> surface_layers_;
  GroundGridConfig ground_grid_config_ {};
  RenderMode render_mode_ { RenderMode::kSolid };
  graphics::Color wireframe_color_ { 1.0F, 1.0F, 1.0F, 1.0F };
  std::unique_ptr<internal::BasicRenderContextPool<RenderContext>>
    render_context_pool_;
  std::unique_ptr<SceneRenderer> scene_renderer_;
  std::unique_ptr<internal::DeformationHistoryCache> deformation_history_cache_;
  std::unique_ptr<internal::PreviousViewHistoryCache>
    previous_view_history_cache_;
  frame::SequenceNumber scene_renderer_started_frame_ { 0U };

  mutable std::shared_mutex view_registration_mutex_;
  std::unordered_map<ViewId, RenderGraphFactory> render_graphs_;
  std::unordered_map<ViewId, ResolvedView> resolved_views_;

  mutable std::shared_mutex view_state_mutex_;
  std::unordered_map<ViewId, bool> view_ready_states_;
  std::unordered_map<ViewId, PublishedRuntimeViewState>
    published_runtime_views_by_intent_;
  // Published view ids held out of the current frame's render family.
  std::unordered_set<ViewId> held_published_views_;
  std::unique_ptr<RendererPublicationState> publication_state_;

  struct PendingComposition {
    CompositionSubmission submission {};
    std::shared_ptr<graphics::Surface> target_surface;
    std::uint64_t sequence_in_frame { 0 };
  };

  std::mutex composition_mutex_;
  std::vector<PendingComposition> pending_compositions_;
  std::uint64_t next_composition_sequence_in_frame_ { 0 };

  mutable std::mutex view_extension_mutex_;
  std::vector<ViewExtensionPtr> view_extensions_;

  std::uint64_t frame_seq_num_ { 0 };
  frame::Slot frame_slot_ { frame::kInvalidSlot };
  float last_frame_dt_seconds_ { time::SimulationClock::kMinDeltaTimeSeconds };
  bool shutdown_called_ { false };
  observer_ptr<console::Console> console_ { nullptr };
};

} // namespace oxygen::vortex
