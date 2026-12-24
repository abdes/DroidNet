//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/ext/vector_uint3.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/DescriptorAllocator.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Shaders.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/DescriptorVisibility.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Graphics/Common/Types/ResourceViewType.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Profiling/GpuEventScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Vortex/Environment/Types/IblCaptureLease.h>
#include <Oxygen/Vortex/Internal/BindlessRootBindings.h>
#include <Oxygen/Vortex/Lighting/Types/LightGridBuildStatus.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/SceneRenderer/Generated.SceneTextureBindings.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowReceiverView.h>
#include <Oxygen/Vortex/Types/ExposureSettingsStatus.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/ResidentContentRevision.h>
#include <Oxygen/Vortex/Types/SkyLightRuntimeState.h>
#include <Oxygen/Vortex/Types/ViewRenderStatus.h>
// Completes the traversal returned by Scene::Traverse().
#include <Oxygen/Scene/SceneTraversal.h> // IWYU pragma: keep
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/Traversal.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsService.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsTypes.h>
#include <Oxygen/Vortex/Diagnostics/Internal/GpuWorkStageTable.h>
#include <Oxygen/Vortex/Diagnostics/Passes/GpuDebugPrimitivePass.h>
#include <Oxygen/Vortex/Environment/EnvironmentLightingService.h>
#include <Oxygen/Vortex/Environment/Internal/AtmosphereLightTranslation.h>
#include <Oxygen/Vortex/Environment/Internal/AtmosphereState.h>
#include <Oxygen/Vortex/Environment/SceneBackground.h>
#include <Oxygen/Vortex/Environment/Types/AtmosphereLightModel.h>
#include <Oxygen/Vortex/IndirectLighting/IndirectLightingService.h>
#include <Oxygen/Vortex/Internal/PerViewScope.h>
#include <Oxygen/Vortex/Internal/RetainedTexturePool.h>
#include <Oxygen/Vortex/Internal/ViewportClamp.h>
#include <Oxygen/Vortex/Lighting/LightingService.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredShadowInputs.h>
#include <Oxygen/Vortex/Lighting/Types/FrameLightingInputs.h>
#include <Oxygen/Vortex/Passes/GroundGridPass.h>
#include <Oxygen/Vortex/Passes/SelectionOutlinePass.h>
#include <Oxygen/Vortex/Passes/ViewOverlayPass.h>
#include <Oxygen/Vortex/Passes/ViewPickPass.h>
#include <Oxygen/Vortex/PostProcess/PostProcessService.h>
#include <Oxygen/Vortex/PostProcess/Types/PostProcessConfig.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/RenderMode.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/SceneRenderer/DepthPrePassPolicy.h>
#include <Oxygen/Vortex/SceneRenderer/SceneRenderer.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextureLeasePool.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/SceneRenderer/ShadingMode.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/BasePass/BasePassModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/DepthPrepass/DepthPrepassModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Hzb/ScreenHzbModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/InitViews/InitViewsModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/DrawCullPass.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/OcclusionConfig.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/OcclusionModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Types/OcclusionStats.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Translucency/TranslucencyModule.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>
#include <Oxygen/Vortex/Shadows/ShadowService.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/ViewFeatureProfile.h>

namespace oxygen::vortex {

namespace {
  namespace bindless_d3d12 = oxygen::bindless::generated::d3d12;

  constexpr std::uint32_t kSceneColorExposureProduct = 11U;
  constexpr std::uint32_t kSkyViewExposureProduct = 5U;
  constexpr std::uint32_t kAerialExposureProduct = 6U;
  constexpr std::uint32_t kFogExposureProduct = 10U;

  constexpr SceneRenderer::StageOrder kAuthoredStageOrder {
    1,
    2,
    3,
    4,
    5,
    6,
    7,
    8,
    9,
    10,
    11,
    12,
    13,
    14,
    15,
    16,
    17,
    18,
    19,
    20,
    21,
    22,
    23,
  };

  auto AddBooleanDefine(const bool enabled, std::string_view name,
    std::vector<graphics::ShaderDefine>& defines) -> void
  {
    if (enabled) {
      defines.push_back(
        graphics::ShaderDefine { .name = std::string(name), .value = "1" });
    }
  }

  auto RequireKnownPersistentState(
    graphics::CommandRecorder& recorder, graphics::Texture& texture) -> void
  {
    CHECK_F(recorder.IsResourceTracked(texture)
        || recorder.AdoptKnownResourceState(texture),
      "SceneRenderer: missing authoritative incoming state for '{}'",
      texture.GetName());
  }

  auto ResolveFramebufferColorTexture(
    const observer_ptr<const graphics::Framebuffer> framebuffer)
    -> std::shared_ptr<graphics::Texture>
  {
    if (framebuffer == nullptr) {
      return {};
    }
    const auto& desc = framebuffer->GetDescriptor();
    if (desc.color_attachments.empty()) {
      return {};
    }
    return desc.color_attachments.front().texture;
  }

  auto TrackAuxiliaryColorTexture(Graphics& gfx,
    graphics::CommandRecorder& recorder, const graphics::Texture& texture)
    -> void
  {
    auto& registry = gfx.GetResourceRegistry();
    CHECK_F(registry.Contains(texture),
      "SceneRenderer: auxiliary texture '{}' must be registered before "
      "same-frame consumption",
      texture.GetDescriptor().debug_name);
    if (recorder.IsResourceTracked(texture)) {
      return;
    }
    if (recorder.AdoptKnownResourceState(texture)) {
      return;
    }

    auto initial = texture.GetDescriptor().initial_state;
    if ((initial == graphics::ResourceStates::kUnknown
          || initial == graphics::ResourceStates::kUndefined)
      && texture.GetDescriptor().is_render_target) {
      initial = graphics::ResourceStates::kRenderTarget;
    }
    CHECK_F(initial != graphics::ResourceStates::kUnknown
        && initial != graphics::ResourceStates::kUndefined,
      "SceneRenderer: auxiliary texture '{}' must have a known state",
      texture.GetDescriptor().debug_name);
    recorder.BeginTrackingResourceState(texture, initial, false);
  }

  auto BuildAuxiliaryConsumerViewport(const graphics::Texture& target)
    -> ViewPort
  {
    const auto& desc = target.GetDescriptor();
    const auto width = static_cast<float>(
      std::clamp(desc.width / 3U, 1U, std::min(desc.width, 256U)));
    const auto height = static_cast<float>(
      std::clamp(desc.height / 3U, 1U, std::min(desc.height, 256U)));
    return ViewPort {
      .top_left_x = 0.0F,
      .top_left_y = 0.0F,
      .width = width,
      .height = height,
      .min_depth = 0.0F,
      .max_depth = 1.0F,
    };
  }

  auto CopyAuxiliaryTextureToRegion(graphics::CommandRecorder& recorder,
    graphics::Texture& source, graphics::Texture& target,
    const ViewPort& viewport) -> void
  {
    CHECK_F(recorder.IsResourceTracked(source),
      "SceneRenderer: auxiliary copy source '{}' must be tracked",
      source.GetDescriptor().debug_name);
    CHECK_F(recorder.IsResourceTracked(target),
      "SceneRenderer: auxiliary copy target '{}' must be tracked",
      target.GetDescriptor().debug_name);

    const auto& src_desc = source.GetDescriptor();
    const auto& dst_desc = target.GetDescriptor();
    CHECK_F(src_desc.format == dst_desc.format,
      "SceneRenderer: auxiliary copy requires matching formats (source '{}' "
      "target '{}')",
      source.GetDescriptor().debug_name, target.GetDescriptor().debug_name);

    const auto dst_x = static_cast<std::uint32_t>(std::clamp(
      viewport.top_left_x, 0.0F, static_cast<float>(dst_desc.width)));
    const auto dst_y = static_cast<std::uint32_t>(std::clamp(
      viewport.top_left_y, 0.0F, static_cast<float>(dst_desc.height)));
    const auto max_dst_w = dst_desc.width > dst_x ? dst_desc.width - dst_x : 0U;
    const auto max_dst_h
      = dst_desc.height > dst_y ? dst_desc.height - dst_y : 0U;
    const auto requested_w = static_cast<std::uint32_t>(
      std::max(0.0F, std::min(viewport.width, static_cast<float>(max_dst_w))));
    const auto requested_h = static_cast<std::uint32_t>(
      std::max(0.0F, std::min(viewport.height, static_cast<float>(max_dst_h))));
    const auto copy_width = std::min(src_desc.width, requested_w);
    const auto copy_height = std::min(src_desc.height, requested_h);
    if (copy_width == 0U || copy_height == 0U) {
      return;
    }

    recorder.RequireResourceState(
      source, graphics::ResourceStates::kCopySource);
    recorder.RequireResourceState(target, graphics::ResourceStates::kCopyDest);
    recorder.FlushBarriers();

    const graphics::TextureSlice src_slice {
      .x = 0,
      .y = 0,
      .z = 0,
      .width = copy_width,
      .height = copy_height,
      .depth = 1,
    };
    const graphics::TextureSlice dst_slice {
      .x = dst_x,
      .y = dst_y,
      .z = 0,
      .width = copy_width,
      .height = copy_height,
      .depth = 1,
    };
    constexpr graphics::TextureSubResourceSet subresources {
      .base_mip_level = 0,
      .num_mip_levels = 1,
      .base_array_slice = 0,
      .num_array_slices = 1,
    };
    recorder.CopyTexture(
      source, src_slice, subresources, target, dst_slice, subresources);
  }

  auto SetViewportAndScissor(graphics::CommandRecorder& recorder,
    const RenderContext& ctx, const SceneTextures& scene_textures) -> void
  {
    if (ctx.current_view.resolved_view != nullptr) {
      recorder.SetViewport(ctx.current_view.resolved_view->Viewport());
      recorder.SetScissors(ctx.current_view.resolved_view->Scissor());
      return;
    }

    const auto extent = scene_textures.GetExtent();
    recorder.SetViewport({
      .top_left_x = 0.0F,
      .top_left_y = 0.0F,
      .width = static_cast<float>(extent.x),
      .height = static_cast<float>(extent.y),
      .min_depth = 0.0F,
      .max_depth = 1.0F,
    });
    recorder.SetScissors({
      .left = 0,
      .top = 0,
      .right = static_cast<std::int32_t>(extent.x),
      .bottom = static_cast<std::int32_t>(extent.y),
    });
  }

  auto IsReverseZ(const RenderContext& ctx) -> bool
  {
    return ctx.current_view.resolved_view == nullptr
      || ctx.current_view.resolved_view->ReverseZ();
  }

  auto ResolveScreenHzbRequest(const RenderContext& ctx,
    const ShadingMode shading_mode) -> RenderContext::ScreenHzbRequest
  {
    auto request = RenderContext::ScreenHzbRequest {};
    const auto* active_view = ctx.GetActiveViewEntry();
    const auto is_scene_view = active_view != nullptr
      ? active_view->is_scene_view
      : ctx.current_view.resolved_view != nullptr;
    if (!is_scene_view) {
      return request;
    }

    if (shading_mode == ShadingMode::kDeferred) {
      request.current_closest = true;
    }
    if (shading_mode == ShadingMode::kDeferred
      || ctx.current_view.with_local_fog) {
      request.current_furthest = true;
      request.publish_previous_furthest = true;
    }
    return request;
  }

  auto RetireExtractTexture(
    Graphics& /*gfx*/, std::shared_ptr<graphics::Texture>& texture) -> void
  {
    // Artifact ownership schedules GPU-safe descriptor retirement on last use.
    texture.reset();
  }

  auto ResolveViewOutputTarget(const RenderContext& ctx)
    -> observer_ptr<const graphics::Framebuffer>
  {
    if (const auto* active_view = ctx.GetActiveViewEntry();
      active_view != nullptr) {
      if (active_view->composite_source != nullptr) {
        return observer_ptr<const graphics::Framebuffer> {
          active_view->composite_source.get()
        };
      }
      if (active_view->primary_target != nullptr) {
        return observer_ptr<const graphics::Framebuffer> {
          active_view->primary_target.get()
        };
      }
    }

    return ctx.pass_target;
  }

  auto ShaderVisibleDescriptor(const ShaderVisibleIndex slot) -> std::string
  {
    if (slot == kInvalidShaderVisibleIndex) {
      return "invalid";
    }
    return "bindless:" + std::to_string(slot.get());
  }

  //! The latest counters read back for a view, or "pending" before the first.
  auto OcclusionStatsDescriptor(const std::optional<OcclusionStats>& stats)
    -> std::string
  {
    if (!stats.has_value()) {
      return "pending";
    }
    const auto& counters = stats->counters;
    return "frame=" + std::to_string(stats->frame_sequence.get())
      + " occlusion=" + (stats->occlusion_enabled ? "1" : "0")
      + " draws=" + std::to_string(counters.draw_count)
      + " in_frustum=" + std::to_string(counters.in_frustum_count)
      + " coverage_culled=" + std::to_string(counters.coverage_culled_count)
      + " history_slots=" + std::to_string(counters.history_slot_count)
      + " phase1=" + std::to_string(counters.phase1_drawn_count)
      + " phase2=" + std::to_string(counters.phase2_drawn_count) + " occluded="
      + std::to_string(counters.occluded_count) + " translucent_culled="
      + std::to_string(counters.translucent_culled_count);
  }

  auto BasePassDrawDescriptor(const std::uint32_t draw_count) -> std::string
  {
    return "draws=" + std::to_string(draw_count);
  }

  auto TranslucencySkipReasonName(const TranslucencySkipReason reason)
    -> std::string_view
  {
    switch (reason) {
    case TranslucencySkipReason::kNone:
      return "none";
    case TranslucencySkipReason::kNotRequested:
      return "not_requested";
    case TranslucencySkipReason::kNoDraws:
      return "no_draws";
    case TranslucencySkipReason::kMissingGraphics:
      return "missing_graphics";
    case TranslucencySkipReason::kMissingViewConstants:
      return "missing_view_constants";
    case TranslucencySkipReason::kRecorderUnavailable:
      return "recorder_unavailable";
    }
    return "unknown";
  }

  auto TranslucencyDrawDescriptor(const TranslucencyExecutionResult& result)
    -> std::string
  {
    return "draws=" + std::to_string(result.draw_count) + " skip="
      + std::string { TranslucencySkipReasonName(result.skip_reason) };
  }

  auto TranslucencyMissingInputs(const TranslucencyExecutionResult& result,
    const bool module_available) -> std::vector<std::string>
  {
    if (!module_available) {
      return { "TranslucencyModule" };
    }
    if (result.skip_reason == TranslucencySkipReason::kMissingGraphics) {
      return { "Graphics" };
    }
    if (result.skip_reason == TranslucencySkipReason::kMissingViewConstants) {
      return { "ViewConstants" };
    }
    if (result.skip_reason == TranslucencySkipReason::kRecorderUnavailable) {
      return { "CommandRecorder" };
    }
    return {};
  }

  auto RecordDiagnosticsPass(Renderer& renderer, DiagnosticsPassRecord record)
    -> void
  {
    renderer.GetDiagnosticsService().RecordPass(std::move(record));
  }

  auto RecordDiagnosticsProduct(
    Renderer& renderer, DiagnosticsProductRecord record) -> void
  {
    renderer.GetDiagnosticsService().RecordProduct(std::move(record));
  }

  auto RecordDiagnosticsViewProduct(Renderer& renderer, std::string name,
    std::string producer_pass, const ShaderVisibleIndex slot) -> void
  {
    RecordDiagnosticsProduct(renderer,
      DiagnosticsProductRecord {
        .name = std::move(name),
        .producer_pass = std::move(producer_pass),
        .resource_name = {},
        .descriptor = ShaderVisibleDescriptor(slot),
        .published = slot != kInvalidShaderVisibleIndex,
        .valid = slot != kInvalidShaderVisibleIndex,
      });
  }

  auto ResolveWorldRotation(
    const scene::Scene& scene, const scene::SceneNodeImpl& node) -> glm::quat
  {
    const auto& transform
      = node.GetComponent<scene::detail::TransformComponent>();
    const auto ignore_parent = node.GetFlags().GetEffectiveValue(
      scene::SceneNodeFlags::kIgnoreParentTransform);
    auto rotation = transform.GetLocalRotation();
    if (const auto parent = node.AsGraphNode().GetParent();
      parent.IsValid() && !ignore_parent) {
      rotation
        = ResolveWorldRotation(scene, scene.GetNodeImplRef(parent)) * rotation;
    }
    return rotation;
  }

  auto ResolveWorldPosition(const scene::SceneNodeImpl& node) -> glm::vec3
  {
    // The caller updates the scene before gathering. Reuse that authoritative
    // hierarchy result instead of multiplying the ancestor chain per light.
    return node.GetComponent<scene::detail::TransformComponent>()
      .GetWorldPosition();
  }

  auto ComputeDirectionWs(
    const scene::Scene& scene, const scene::SceneNodeImpl& node) -> glm::vec3
  {
    const auto direction
      = ResolveWorldRotation(scene, node) * space::node::Forward;
    const auto length_sq = glm::dot(direction, direction);
    if (length_sq <= math::EpsilonDirection) {
      return space::node::Forward;
    }
    return glm::normalize(direction);
  }

  auto BuildFrameLightSelection(const scene::Scene& scene_ref,
    const scene::DirectionalLightResolver& resolver,
    const std::uint64_t selection_epoch, FrameLightSelection& selection) -> void
  {
    // Cache the owning label; steady-state scope entry needs no label
    // allocation.
    static const auto kProfile = profiling::CpuProfileScopeDesc {
      .label = "Vortex.Lighting.GatherSelection",
      .category = profiling::ProfileCategory::kPass,
    };
    const auto profile = profiling::CpuProfileScope(kProfile);
    selection.directional_lights.clear();
    selection.local_lights.clear();
    selection.selection_epoch = selection_epoch;
    selection.scene_generation = scene_ref.GetLifetimeId().get();
    const auto environment = scene_ref.GetEnvironment();
    const auto* const atmosphere = environment != nullptr
      ? environment->TryGetSystem<scene::environment::SkyAtmosphere>().get()
      : nullptr;
    const auto& atmosphere_lights = resolver.ResolveAtmosphereLights();
    for (const auto& source : resolver.ResolveDirectionalLights()) {
      auto atmosphere_slot = kInvalidAtmosphereLightIndex.get();
      for (std::uint32_t slot = 0U; slot < atmosphere_lights.slots.size();
        ++slot) {
        const auto& assigned = atmosphere_lights.slots.at(slot);
        if (assigned && assigned->NodeHandle() == source.NodeHandle()) {
          atmosphere_slot = slot;
          break;
        }
      }
      const auto csm = scene::CanonicalizeCascadedShadowSettings(
        source.Light().CascadedShadows());
      const auto atmosphere_light
        = environment::internal::BuildAtmosphereLightModel(source,
          atmosphere_slot,
          atmosphere_slot == kInvalidAtmosphereLightIndex.get() ? nullptr
                                                                : atmosphere);
      auto atmosphere_mode_flags
        = atmosphere_slot == kInvalidAtmosphereLightIndex.get()
        ? 0U
        : kDirectionalLightAtmosphereModeFlagAuthority;
      if (atmosphere_slot != kInvalidAtmosphereLightIndex.get()
        && (atmosphere_light.direct_light_authority_flags
             & environment::kAtmosphereDirectLightFlagPerPixelTransmittance)
          != 0U) {
        atmosphere_mode_flags
          |= kDirectionalLightAtmosphereModeFlagPerPixelTransmittance;
      }
      if (atmosphere_slot != kInvalidAtmosphereLightIndex.get()
        && (atmosphere_light.direct_light_authority_flags
             & environment::
               kAtmosphereDirectLightFlagHasBakedGroundTransmittance)
          != 0U) {
        atmosphere_mode_flags
          |= kDirectionalLightAtmosphereModeFlagHasBakedGroundTransmittance;
      }
      selection.directional_lights.push_back(FrameDirectionalLightSelection {
        .source_node = source.NodeHandle(),
        .direction = atmosphere_light.direction_to_light_ws,
        .color = source.Light().Common().color_rgb,
        .illuminance_lux = source.Light().GetIntensityLux(),
        .exposure_compensation_ev
        = source.Light().Common().exposure_compensation_ev,
        .transmittance_toward_sun_rgb
        = atmosphere_light.transmittance_toward_sun_rgb,
        .atmosphere_light_slot = atmosphere_slot,
        .atmosphere_mode_flags = atmosphere_mode_flags,
        .shadow_flags = (source.Light().Common().casts_shadows
                            ? kDirectionalLightShadowFlagCastsShadows
                            : 0U)
          | (source.Light().Common().shadow.contact_shadows
              ? kLightFlagContactShadows
              : 0U),
        .cascade_count
        = source.Light().Common().casts_shadows ? csm.cascade_count : 0U,
        .cascade_split_mode
        = csm.split_mode == scene::DirectionalCsmSplitMode::kManualDistances
          ? FrameDirectionalCsmSplitMode::kManualDistances
          : FrameDirectionalCsmSplitMode::kGenerated,
        .max_shadow_distance = csm.max_shadow_distance,
        .cascade_distances = csm.cascade_distances,
        .distribution_exponent = csm.distribution_exponent,
        .transition_fraction = csm.transition_fraction,
        .distance_fadeout_fraction = csm.distance_fadeout_fraction,
        .shadow_bias = source.Light().Common().shadow.bias,
        .shadow_normal_bias = source.Light().Common().shadow.normal_bias,
        .shadow_resolution_hint
        = source.Light().Common().shadow.resolution_hint,
      });
    }

    const auto visitor
      = [&selection, &scene_ref](const scene::ConstVisitedNode& visited,
          const bool dry_run) -> scene::VisitResult {
      std::ignore = dry_run;

      const auto& node = *visited.node_impl;
      if (!node.HasComponent<scene::detail::TransformComponent>()) {
        return scene::VisitResult::kContinue;
      }

      if (node.HasComponent<scene::DirectionalLight>()) {
        return scene::VisitResult::kContinue;
      }

      if (node.HasComponent<scene::PointLight>()) {
        const auto& light = node.GetComponent<scene::PointLight>();
        if (!light.Common().affects_world) {
          return scene::VisitResult::kContinue;
        }

        selection.local_lights.push_back(FrameLocalLightSelection {
          .source_node = visited.handle,
          .kind = LocalLightKind::kPoint,
          .position = ResolveWorldPosition(node),
          .range = light.GetRange(),
          .color = light.Common().color_rgb,
          .luminous_flux_lm = light.GetLuminousFluxLm(),
          .exposure_compensation_ev = light.Common().exposure_compensation_ev,
          // Point emitters and their world-axis cube maps are isotropic.
          // The evaluation publisher already uses this canonical direction.
          .direction = space::move::Forward,
          .source_radius = light.GetSourceRadius(),
          .flags
          = (light.Common().casts_shadows ? kLocalLightFlagCastsShadows : 0U)
            | (light.Common().shadow.contact_shadows ? kLightFlagContactShadows
                                                     : 0U),
          .shadow_bias = light.Common().shadow.bias,
          .shadow_normal_bias = light.Common().shadow.normal_bias,
          .shadow_resolution_hint = light.Common().shadow.resolution_hint,
        });
        return scene::VisitResult::kContinue;
      }

      if (node.HasComponent<scene::SpotLight>()) {
        const auto& light = node.GetComponent<scene::SpotLight>();
        if (!light.Common().affects_world) {
          return scene::VisitResult::kContinue;
        }

        selection.local_lights.push_back(FrameLocalLightSelection {
          .source_node = visited.handle,
          .kind = LocalLightKind::kSpot,
          .position = ResolveWorldPosition(node),
          .range = light.GetRange(),
          .color = light.Common().color_rgb,
          .luminous_flux_lm = light.GetLuminousFluxLm(),
          .exposure_compensation_ev = light.Common().exposure_compensation_ev,
          .direction = ComputeDirectionWs(scene_ref, node),
          .inner_cone_half_angle_radians = light.GetInnerConeAngleRadians(),
          .outer_cone_half_angle_radians = light.GetOuterConeAngleRadians(),
          .source_radius = light.GetSourceRadius(),
          .flags
          = (light.Common().casts_shadows ? kLocalLightFlagCastsShadows : 0U)
            | (light.Common().shadow.contact_shadows ? kLightFlagContactShadows
                                                     : 0U),
          .shadow_bias = light.Common().shadow.bias,
          .shadow_normal_bias = light.Common().shadow.normal_bias,
          .shadow_resolution_hint = light.Common().shadow.resolution_hint,
        });
      }

      return scene::VisitResult::kContinue;
    };

    [[maybe_unused]] const auto traversal_result
      = scene_ref.Traverse().Traverse(
        visitor, scene::TraversalOrder::kPreOrder, scene::VisibleFilter {});
  }

  auto CollectLightingViewInputs(const RenderContext& ctx,
    const InitViewsModule* init_views,
    std::vector<PreparedViewLightingInput>& out) -> void
  {
    out.clear();
    if (init_views == nullptr) {
      return;
    }

    for (const auto& view : ctx.frame_views) {
      if (!view.is_scene_view) {
        continue;
      }
      out.push_back(PreparedViewLightingInput {
        .view_id = view.view_id,
        .prepared_scene = observer_ptr<const PreparedSceneFrame> {
          init_views->GetPreparedSceneFrame(view.view_id),
        },
        .resolved_view = view.resolved_view,
        .composition_view = view.composition_view,
      });
    }

    if (out.empty() && ctx.current_view.view_id != kInvalidViewId) {
      out.push_back(PreparedViewLightingInput {
        .view_id = ctx.current_view.view_id,
        .prepared_scene = ctx.current_view.prepared_frame,
        .resolved_view = ctx.current_view.resolved_view,
        .composition_view = ctx.current_view.composition_view,
      });
    }
  }

  auto CollectCurrentShadowViewInput(const RenderContext& ctx,
    const InitViewsModule* init_views, const ShaderVisibleIndex draw_frame_slot,
    std::vector<PreparedViewShadowInput>& out) -> void
  {
    out.clear();
    if (init_views == nullptr) {
      return;
    }

    if (ctx.current_view.view_id != kInvalidViewId) {
      out.push_back(PreparedViewShadowInput {
        .view_id = ctx.current_view.view_id,
        .shadow_caster_dependencies = {},
        .prepared_scene = ctx.current_view.prepared_frame != nullptr
          ? ctx.current_view.prepared_frame
          : observer_ptr<const PreparedSceneFrame> {
              init_views->GetPreparedSceneFrame(ctx.current_view.view_id),
            },
        .resolved_view = ctx.current_view.resolved_view,
        .draw_frame_slot = draw_frame_slot,
        .composition_view = ctx.current_view.composition_view,
      });
    }
  }

  auto IsDeferredDebugVisualizationMode(const ShaderDebugMode mode) -> bool
  {
    switch (mode) {
    case ShaderDebugMode::kBaseColor:
    case ShaderDebugMode::kWorldNormals:
    case ShaderDebugMode::kRoughness:
    case ShaderDebugMode::kMetalness:
    case ShaderDebugMode::kDirectionalShadowMask:
    case ShaderDebugMode::kSceneDepthRaw:
    case ShaderDebugMode::kSceneDepthLinear:
    case ShaderDebugMode::kMaskedAlphaCoverage:
      return true;
    default:
      return false;
    }
  }

  auto GetDeferredDebugVisualizationName(const ShaderDebugMode mode)
    -> std::string_view
  {
    switch (mode) {
    case ShaderDebugMode::kBaseColor:
      return "BaseColor";
    case ShaderDebugMode::kWorldNormals:
      return "WorldNormals";
    case ShaderDebugMode::kRoughness:
      return "Roughness";
    case ShaderDebugMode::kMetalness:
      return "Metalness";
    case ShaderDebugMode::kDirectionalShadowMask:
      return "DirectionalShadowMask";
    case ShaderDebugMode::kSceneDepthRaw:
      return "SceneDepthRaw";
    case ShaderDebugMode::kSceneDepthLinear:
      return "SceneDepthLinear";
    case ShaderDebugMode::kMaskedAlphaCoverage:
      return "MaskedAlphaCoverage";
    default:
      return "Disabled";
    }
  }

  auto BuildDebugVisualizationFramebuffer(const SceneTextures& scene_textures)
    -> graphics::FramebufferDesc
  {
    auto desc = graphics::FramebufferDesc {};
    desc.AddColorAttachment({
      .texture = scene_textures.GetSceneColorResource(),
      .format = scene_textures.GetSceneColor().GetDescriptor().format,
    });
    return desc;
  }

  auto NeedsDebugVisualizationFramebufferRebuild(
    const std::shared_ptr<graphics::Framebuffer>& framebuffer,
    const SceneTextures& scene_textures) -> bool
  {
    if (!framebuffer) {
      return true;
    }

    const auto& desc = framebuffer->GetDescriptor();
    return desc.color_attachments.size() != 1U
      || desc.color_attachments.at(0).texture.get()
      != scene_textures.GetSceneColorResource().get()
      || desc.depth_attachment.texture != nullptr;
  }

  auto BuildDebugVisualizationPipelineDesc(const SceneTextures& scene_textures,
    const ShaderDebugMode mode) -> graphics::GraphicsPipelineDesc
  {
    CHECK_F(IsDeferredDebugVisualizationMode(mode),
      "SceneRenderer: unsupported deferred debug visualization mode '{}'",
      to_string(mode));

    auto root_bindings = vortex::internal::BuildVortexRootBindings();
    auto pixel_defines = std::vector<graphics::ShaderDefine> {};
    AddBooleanDefine(true, GetShaderDebugDefineName(mode), pixel_defines);

    return graphics::GraphicsPipelineDesc::Builder {}
      .SetVertexShader(graphics::ShaderRequest {
        .stage = ShaderType::kVertex,
        .source_path = "Vortex/Stages/BasePass/BasePassDebugView.hlsl",
        .entry_point = "BasePassDebugViewVS",
        .defines = {},
      })
      .SetPixelShader(graphics::ShaderRequest {
        .stage = ShaderType::kPixel,
        .source_path = "Vortex/Stages/BasePass/BasePassDebugView.hlsl",
        .entry_point = "BasePassDebugViewPS",
        .defines = std::move(pixel_defines),
      })
      .SetPrimitiveTopology(graphics::PrimitiveType::kTriangleList)
      .SetRasterizerState(graphics::RasterizerStateDesc::NoCulling())
      .SetDepthStencilState(graphics::DepthStencilStateDesc::Disabled())
      .SetBlendState({})
      .SetFramebufferLayout(graphics::FramebufferLayoutDesc {
        .color_target_formats = {
          scene_textures.GetSceneColor().GetDescriptor().format,
        },
        .sample_count = scene_textures.GetSceneColor().GetDescriptor().sample_count,
        .sample_quality
        = scene_textures.GetSceneColor().GetDescriptor().sample_quality,
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName(fmt::format("Vortex.DebugVisualization.{}",
        GetDeferredDebugVisualizationName(mode)))
      .Build();
  }

  auto ResolveViewportExtent(const engine::ViewContext& view)
    -> std::optional<glm::uvec2>
  {
    if (!view.view.viewport.IsValid()) {
      return std::nullopt;
    }

    return glm::uvec2 {
      std::max(1U, static_cast<std::uint32_t>(view.view.viewport.width)),
      std::max(1U, static_cast<std::uint32_t>(view.view.viewport.height)),
    };
  }

  auto ResolveFramebufferExtent(const graphics::Framebuffer* framebuffer)
    -> std::optional<glm::uvec2>
  {
    if (framebuffer == nullptr) {
      return std::nullopt;
    }

    const auto& desc = framebuffer->GetDescriptor();
    if (!desc.color_attachments.empty()
      && desc.color_attachments.front().texture != nullptr) {
      const auto& texture_desc
        = desc.color_attachments.front().texture->GetDescriptor();
      return glm::uvec2 {
        std::max(1U, texture_desc.width),
        std::max(1U, texture_desc.height),
      };
    }

    if (desc.depth_attachment.IsValid()) {
      const auto& texture_desc = desc.depth_attachment.texture->GetDescriptor();
      return glm::uvec2 {
        std::max(1U, texture_desc.width),
        std::max(1U, texture_desc.height),
      };
    }

    return std::nullopt;
  }

  auto ResolveFrameViewportExtent(const engine::FrameContext& frame)
    -> std::optional<glm::uvec2>
  {
    // Preserve the future multi-view shell by sizing against the maximum
    // scene-view viewport envelope only while views have not materialized
    // targets yet. Once a view has target pointers, frame start deliberately
    // avoids dereferencing them because resize can replace their owners before
    // the view lifecycle republishes fresh frame-context targets. The
    // render-time sync below uses the authoritative framebuffer extent.
    auto max_scene_extent = std::optional<glm::uvec2> {};
    auto max_non_scene_extent = std::optional<glm::uvec2> {};
    auto has_scene_target = false;
    auto has_non_scene_target = false;

    const auto accumulate = [](std::optional<glm::uvec2>& current,
                              const glm::uvec2 candidate) -> void {
      if (!current.has_value()) {
        current = candidate;
        return;
      }
      current->x = std::max(current->x, candidate.x);
      current->y = std::max(current->y, candidate.y);
    };

    for (const auto& view_ref : frame.GetViews()) {
      const auto& view = view_ref.get();
      const auto has_target
        = view.render_target != nullptr || view.composite_source != nullptr;
      if (view.metadata.is_scene_view) {
        has_scene_target = has_scene_target || has_target;
      } else {
        has_non_scene_target = has_non_scene_target || has_target;
      }
      if (has_target) {
        continue;
      }

      const auto viewport_extent = ResolveViewportExtent(view);
      if (!viewport_extent.has_value()) {
        continue;
      }

      if (view.metadata.is_scene_view) {
        accumulate(max_scene_extent, *viewport_extent);
      } else {
        accumulate(max_non_scene_extent, *viewport_extent);
      }
    }

    if (has_scene_target) {
      return std::nullopt;
    }
    if (max_scene_extent.has_value()) {
      return max_scene_extent;
    }
    if (has_non_scene_target) {
      return std::nullopt;
    }
    return max_non_scene_extent;
  }

  auto ResolveRenderContextTargetExtent(const RenderContext& ctx)
    -> std::optional<glm::uvec2>
  {
    auto extent = std::optional<glm::uvec2> {};
    const auto accumulate = [&extent](const graphics::Framebuffer* framebuffer,
                              const char* target_name) -> void {
      const auto candidate = ResolveFramebufferExtent(framebuffer);
      if (!candidate.has_value()) {
        return;
      }
      if (!extent.has_value()) {
        extent = candidate;
        return;
      }

      CHECK_F(*extent == *candidate,
        "SceneRenderer: current view render targets have inconsistent "
        "extents while resolving {} ({}x{} vs {}x{})",
        target_name, extent->x, extent->y, candidate->x, candidate->y);
    };

    if (const auto* active_view = ctx.GetActiveViewEntry();
      active_view != nullptr) {
      accumulate(active_view->render_target.get(), "render_target");
      accumulate(active_view->composite_source.get(), "composite_source");
      accumulate(active_view->primary_target.get(), "primary_target");
    }
    accumulate(ctx.pass_target.get(), "pass_target");

    return extent;
  }

  auto ResolveDepthSrvFormat(const Format texture_format) -> Format
  {
    switch (texture_format) {
    case Format::kDepth32:
      return Format::kR32Float;
    case Format::kDepth32Stencil8:
    case Format::kDepth24Stencil8:
      return texture_format;
    case Format::kDepth16:
      return Format::kR16UNorm;
    default:
      return texture_format;
    }
  }

  auto ResolveStencilSrvFormat(const Format texture_format) -> Format
  {
    switch (texture_format) {
    case Format::kDepth24Stencil8:
      return Format::kDepth24Stencil8;
    case Format::kDepth32Stencil8:
      return Format::kDepth32Stencil8;
    default:
      return texture_format;
    }
  }

  auto MakeSrvDesc(const graphics::Texture& texture, const Format format)
    -> graphics::TextureViewDescription
  {
    return {
      .view_type = graphics::ResourceViewType::kTexture_SRV,
      .visibility = graphics::DescriptorVisibility::kShaderVisible,
      .format = format,
      .dimension = texture.GetDescriptor().texture_type,
      .sub_resources = graphics::TextureSubResourceSet::EntireTexture(),
    };
  }

  auto MakeUavDesc(const graphics::Texture& texture, const Format format)
    -> graphics::TextureViewDescription
  {
    return {
      .view_type = graphics::ResourceViewType::kTexture_UAV,
      .visibility = graphics::DescriptorVisibility::kShaderVisible,
      .format = format,
      .dimension = texture.GetDescriptor().texture_type,
      .sub_resources = graphics::TextureSubResourceSet::EntireTexture(),
    };
  }

  auto InitialExposureSceneConfig(
    const Renderer& renderer, SceneTexturesConfig config) -> SceneTexturesConfig
  {
    if (renderer.HasCapability(
          RendererCapabilityFamily::kFinalOutputComposition)) {
      config.scene_color_format = Format::kRGBA32Float;
    }
    return config;
  }

  auto ResolveAuthoredPostProcessConfig(const RenderContext& ctx,
    PostProcessService& service,
    const RenderContext::ViewExecutionEntry* captured_view = nullptr)
    -> ResolvedPostProcessConfig
  {
    auto config = PostProcessConfig {};
    auto requested = scene::ExposureSettings {};
    const auto* scene = ctx.GetScene().get();
    if (scene != nullptr) {
      const auto environment = scene->GetEnvironment();
      if (environment != nullptr) {
        const auto post_process
          = environment->TryGetSystem<scene::environment::PostProcessVolume>();
        if (post_process) {
          requested = post_process->GetExposureSettings();
          config.enable_bloom = post_process->GetBloomIntensity() > 0.0F;
          config.bloom_intensity = post_process->GetBloomIntensity();
          config.bloom_threshold = post_process->GetBloomThreshold();
          config.tone_mapper = post_process->GetToneMapper();
          config.gamma = post_process->GetDisplayGamma();
          config.saturation = post_process->GetSaturation();
          config.contrast = post_process->GetContrast();
          config.vignette_intensity = post_process->GetVignetteIntensity();
        }
      }
    }
    const auto& override_settings = captured_view
      ? captured_view->exposure_override
      : ctx.current_view.exposure_override;
    const auto view = captured_view ? captured_view->composition_view
                                    : ctx.current_view.composition_view;
    const auto resolved_view = captured_view ? captured_view->resolved_view
                                             : ctx.current_view.resolved_view;
    if (override_settings.has_value()) {
      requested = *override_settings;
    } else if (view != nullptr && view->render_settings.exposure.has_value()) {
      requested = *view->render_settings.exposure;
    }
    const auto camera_ev = resolved_view != nullptr ? resolved_view->CameraEv()
                                                    : std::optional<float> {};
    const bool diagnostic
      = (captured_view ? captured_view->shader_debug_mode_override.value_or(
                           ctx.shader_debug_mode)
                       : ctx.shader_debug_mode)
        != ShaderDebugMode::kDisabled
      || (captured_view
             ? captured_view->render_mode_override.value_or(ctx.render_mode)
             : ctx.render_mode)
        == RenderMode::kWireframe;
    std::ignore = service.CaptureViewExposureSettings(
      captured_view ? captured_view->view_id : ctx.current_view.view_id,
      captured_view ? captured_view->view_state_handle
                    : ctx.current_view.view_state_handle,
      requested, camera_ev, diagnostic, ctx.GetScene());

    if (diagnostic) {
      config.temporary_unit_exposure = true;
      config.tone_mapper = engine::ToneMapper::kNone;
      config.enable_bloom = false;
      config.bloom_intensity = 0.0F;
      config.bloom_threshold = 0.0F;
      config.saturation = 1.0F;
      config.contrast = 1.0F;
      config.vignette_intensity = 0.0F;
    }
    return service.BuildPassConfig(config,
      captured_view ? captured_view->view_id : ctx.current_view.view_id,
      captured_view ? captured_view->view_state_handle
                    : ctx.current_view.view_state_handle);
  }

  //! Whether the view renders volumetric fog, which samples directional
  //! shadows in the air between the camera and its surfaces.
  auto ViewRendersVolumetricFog(const RenderContext& ctx,
    const EnvironmentLightingService& environment_service) -> bool
  {
    return ctx.current_view.with_height_fog
      && ctx.current_view.feature_mask.Has(
        CompositionView::ViewFeatureMask::kVolumetrics)
      && environment_service.InspectAtmosphereState()
           .view_products.volumetric_fog.enabled;
  }

  auto CollectExposureProducts(const RenderContext& ctx,
    const graphics::Texture& accumulated, ShaderVisibleIndex accumulated_srv,
    const EnvironmentLightingService* environment_service)
    -> std::vector<postprocess::ExposurePass::HdrProduct>
  {
    auto products = std::vector<postprocess::ExposurePass::HdrProduct> {
      {
        .texture = &accumulated,
        .srv = accumulated_srv,
        .id = kSceneColorExposureProduct,
        .metering = true,
        .coverage = environment::ResolveSceneBackground(ctx).has_value(),
        .composed_error = true,
      },
    };
    const auto* radiance = environment_service
      ? environment_service->InspectViewRadianceResources(
          ctx.current_view.view_id)
      : nullptr;
    const auto* published = environment_service
      ? environment_service->InspectEnvironmentViewProducts(
          ctx.current_view.view_id)
      : nullptr;
    if (environment_service) {
      const auto& authored
        = environment_service->InspectAtmosphereState().view_products;
      const bool atmosphere_required = ctx.current_view.with_atmosphere
        && ctx.current_view.feature_mask.Has(
          CompositionView::ViewFeatureMask::kEnvironment)
        && authored.atmosphere.enabled;
      const bool fog_required
        = ViewRendersVolumetricFog(ctx, *environment_service);
      if (atmosphere_required) {
        products.push_back({
          .texture = radiance ? radiance->sky_view.get() : nullptr,
          .srv = published ? published->sky_view_lut_srv
                           : kInvalidShaderVisibleIndex,
          .id = kSkyViewExposureProduct,
          .transmittance = true,
        });
        products.push_back({
          .texture = radiance ? radiance->aerial_perspective.get() : nullptr,
          .srv = published ? published->camera_aerial_perspective_srv
                           : kInvalidShaderVisibleIndex,
          .id = kAerialExposureProduct,
          .transmittance = true,
          .consumer_rgb_gain
          = std::fmax(authored.atmosphere.aerial_scattering_strength, 0.0F),
        });
      }
      if (fog_required) {
        products.push_back({
          .texture = radiance ? radiance->volumetric_fog.get() : nullptr,
          .srv = published ? published->integrated_light_scattering_srv
                           : kInvalidShaderVisibleIndex,
          .id = kFogExposureProduct,
          .transmittance = true,
        });
      }
    }
    // SceneColor already accumulates all raster/additive terms in FP32. Split
    // the narrowing allowance across the actual intermediate allocations and
    // the final resolve, rather than granting each the full image budget.
    const float share = 1.0F / static_cast<float>(products.size());
    for (auto& product : products) {
      product.error_budget_share = share;
    }
    return products;
  }

  auto HasPublishedGBufferBindings(const SceneTextureBindings& bindings) -> bool
  {
    return std::ranges::all_of(bindings.gbuffer_srvs.begin(),
      bindings.gbuffer_srvs.begin()
        + static_cast<std::ptrdiff_t>(GBufferIndex::kActiveCount),
      [](const ShaderVisibleIndex index) -> bool {
        return index != kInvalidShaderVisibleIndex;
      });
  }

  auto HasAnyPublishedGBufferBinding(const SceneTextureBindings& bindings)
    -> bool
  {
    return std::ranges::any_of(bindings.gbuffer_srvs.begin(),
      bindings.gbuffer_srvs.begin()
        + static_cast<std::ptrdiff_t>(GBufferIndex::kActiveCount),
      [](const ShaderVisibleIndex index) -> bool {
        return index != kInvalidShaderVisibleIndex;
      });
  }

  auto HasPublishedDeferredLightingInputs(const SceneTextureBindings& bindings)
    -> bool
  {
    return bindings.scene_depth_srv != kInvalidShaderVisibleIndex
      && bindings.scene_color_uav != kInvalidShaderVisibleIndex
      && HasPublishedGBufferBindings(bindings);
  }

  //! Logs why a scene view stops recording; the view is not rendered.
  void LogViewRejection(const ViewId view_id, const std::string_view reason)
  {
    LOG_F(ERROR, "View {} not rendered: {}", view_id.get(), reason);
  }

} // namespace

SceneRenderer::ExtractArtifact::ExtractArtifact() = default;
SceneRenderer::ExtractArtifact::~ExtractArtifact() = default;
SceneRenderer::ExtractArtifact::ExtractArtifact(ExtractArtifact&&) noexcept
  = default;
auto SceneRenderer::ExtractArtifact::operator=(ExtractArtifact&&) noexcept
  -> ExtractArtifact& = default;

auto SceneRenderer::ReportLightingFailure(
  LightingPreparationFailure failure, ViewId fallback_view) -> void
{
  if (failure.view_id == kInvalidViewId) {
    failure.view_id = fallback_view;
  }
  const auto previous = reported_lighting_failures_.find(failure.view_id);
  if (previous == reported_lighting_failures_.end()
    || previous->second.error != failure.error
    || previous->second.selection_index != failure.selection_index
    || previous->second.requested_bytes != failure.requested_bytes) {
    LOG_F(ERROR,
      "Lighting preparation failed: reason={} family={} index={} view={} "
      "required_bytes={} available_bytes={}",
      static_cast<unsigned>(failure.error),
      static_cast<unsigned>(failure.family), failure.selection_index.get(),
      failure.view_id.get(), failure.requested_bytes.get(),
      failure.available_bytes.get());
  }
  reported_lighting_failures_.insert_or_assign(failure.view_id, failure);
  if (const auto found = view_render_status_.find(failure.view_id);
    found != view_render_status_.end()) {
    found->second.failure = ViewRenderFailure::kLighting;
    found->second.lighting_failure = failure;
  }
}

SceneRenderer::SceneRenderer(Renderer& renderer, Graphics& gfx,
  const SceneTexturesConfig config, const ShadingMode default_shading_mode)
  : renderer_(renderer)
  , gfx_(gfx)
  , scene_textures_(gfx, InitialExposureSceneConfig(renderer, config))
  , scene_texture_pool_(gfx, InitialExposureSceneConfig(renderer, config))
  , scene_color_pool_(
      std::make_unique<internal::RetainedTexturePool>(renderer.GetGraphics()))
  , active_scene_textures_(&scene_textures_)
  , inspected_scene_textures_(&scene_textures_)
  , default_shading_mode_(default_shading_mode)
{
  if (renderer_.HasCapability(
        RendererCapabilityFamily::kFinalOutputComposition)) {
    post_process_ = std::make_unique<PostProcessService>(renderer_);
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kScenePreparation)) {
    init_views_ = std::make_unique<InitViewsModule>(
      renderer_, observer_ptr { post_process_.get() });
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kScenePreparation)
    && renderer_.HasCapability(RendererCapabilityFamily::kDeferredShading)) {
    depth_prepass_ = std::make_unique<DepthPrepassModule>(
      renderer_, scene_textures_.GetConfig());
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kScenePreparation)
    && renderer_.HasCapability(RendererCapabilityFamily::kDeferredShading)) {
    screen_hzb_ = std::make_unique<ScreenHzbModule>(
      renderer_, scene_textures_.GetConfig());
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kScenePreparation)
    && renderer_.HasCapability(RendererCapabilityFamily::kDeferredShading)) {
    occlusion_ = std::make_unique<OcclusionModule>(renderer_);
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kScenePreparation)
    && renderer_.HasCapability(RendererCapabilityFamily::kDeferredShading)) {
    base_pass_ = std::make_unique<BasePassModule>(
      renderer_, scene_textures_.GetConfig());
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kScenePreparation)
    && renderer_.HasCapability(RendererCapabilityFamily::kDeferredShading)
    && renderer_.HasCapability(RendererCapabilityFamily::kLightingData)) {
    translucency_ = std::make_unique<TranslucencyModule>(renderer_);
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kDeferredShading)
    && renderer_.HasCapability(RendererCapabilityFamily::kLightingData)) {
    lighting_ = std::make_unique<LightingService>(renderer_);
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kDeferredShading)
    && renderer_.HasCapability(RendererCapabilityFamily::kLightingData)) {
    shadows_ = std::make_unique<ShadowService>(renderer_);
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kEnvironmentLighting)) {
    environment_ = std::make_unique<EnvironmentLightingService>(renderer_);
    indirect_ = std::make_unique<IndirectLightingService>(renderer_);
  }
  if (renderer_.HasCapability(RendererCapabilityFamily::kDeferredShading)) {
    ground_grid_pass_ = std::make_unique<GroundGridPass>(renderer_);
    selection_outline_pass_ = std::make_unique<SelectionOutlinePass>(renderer_);
    view_overlay_pass_ = std::make_unique<ViewOverlayPass>(renderer_);
    view_pick_pass_ = std::make_unique<ViewPickPass>(renderer_);
  }
  gpu_debug_primitive_pass_
    = std::make_unique<GpuDebugPrimitivePass>(renderer_);
}

SceneRenderer::~SceneRenderer() { ResetExtractArtifacts(); }

void SceneRenderer::BeginFrame(const frame::SequenceNumber sequence,
  const frame::Slot slot, const std::optional<glm::uvec2> frame_extent)
{
  if (frame_extent.has_value()
    && *frame_extent != scene_textures_.GetExtent()) {
    ResizeSceneTextureFamily(*frame_extent);
  }
  // Once per frame: an offscreen render inside a host frame shares the host's
  // frame and must not reset the services' frame state.
  if (begun_frame_sequence_ == sequence && begun_frame_slot_ == slot) {
    return;
  }
  begun_frame_sequence_ = sequence;
  begun_frame_slot_ = slot;

  // Pick readbacks recorded in earlier frames land at frame boundaries.
  if (view_pick_pass_) {
    view_pick_pass_->Poll();
  }

  // Keep the last outcome until this view renders again or is removed. Capture
  // consumers can inspect it after EndFrame; frame identity prevents stale use.
  std::erase_if(view_render_status_, [sequence](const auto& entry) -> auto {
    return sequence.get()
      > entry.second.frame_sequence.get() + frame::kFramesInFlight.get();
  });
  scene_texture_pool_.OnFrameStart(sequence);
  if (!scene_texture_pool_.Holds(*inspected_scene_textures_)) {
    inspected_scene_textures_ = &scene_textures_;
  }
  scene_color_pool_->OnFrameStart(sequence);
  for (auto* artifact : {
         &resolved_scene_color_artifact_,
         &resolved_scene_depth_artifact_,
         &prev_velocity_artifact_,
       }) {
    if (artifact->pool) {
      artifact->pool->OnFrameStart(sequence);
    }
  }
  BeginViewFamily();
  if (lighting_ != nullptr) {
    lighting_->OnFrameStart(sequence, slot);
  }
  if (shadows_ != nullptr) {
    shadows_->OnFrameStart(sequence, slot);
  }
  if (environment_ != nullptr) {
    environment_->OnFrameStart(sequence, slot);
  }
  if (post_process_ != nullptr) {
    post_process_->OnFrameStart(sequence, slot);
  }
  if (screen_hzb_ != nullptr) {
    screen_hzb_->OnFrameStart();
  }
  if (init_views_ != nullptr) {
    init_views_->OnFrameStart(sequence, slot);
  }
}

void SceneRenderer::BeginViewFamily()
{
  ResetPerViewSceneProducts();
  deferred_lighting_state_ = {};
  environment_lighting_state_ = {};
  frame_light_selection_ = {};
  frame_lighting_views_.clear();
  frame_shadow_views_.clear();
  lights_selected_sequence_.reset();
  lighting_grid_built_sequence_.reset();
}

void SceneRenderer::OnFrameStart(const engine::FrameContext& frame)
{
  BeginFrame(frame.GetFrameSequenceNumber(), frame.GetFrameSlot(),
    ResolveFrameViewportExtent(frame));
}

void SceneRenderer::OnStandaloneFrameStart(const frame::SequenceNumber sequence,
  const frame::Slot slot, const std::optional<glm::uvec2> frame_extent)
{
  BeginFrame(sequence, slot, frame_extent);
}

void SceneRenderer::OnPreRender(const engine::FrameContext& /*frame*/) { }

void SceneRenderer::PrimePreparedViews(RenderContext& ctx)
{
  if (post_process_) {
    post_process_->CaptureRegisteredExposureControls(ctx);
    // Capture every view before callbacks or draws can mutate scene intent.
    if (ctx.frame_views.empty() && ctx.current_view.view_id != kInvalidViewId) {
      std::ignore = ResolveAuthoredPostProcessConfig(ctx, *post_process_);
    }
    for (const auto& view : ctx.frame_views) {
      if (!view.is_scene_view) {
        continue;
      }
      std::ignore
        = ResolveAuthoredPostProcessConfig(ctx, *post_process_, &view);
    }
    for (const auto& view : ctx.frame_views) {
      if (view.is_scene_view
        && view.exposure_view_state_handle
          != CompositionView::kInvalidViewStateHandle
        && view.exposure_view_state_handle != view.view_state_handle) {
        std::ignore = post_process_->CaptureSharedExposureSource(
          ctx, view.exposure_view_id, view.exposure_view_state_handle);
      }
    }
  }
  if (init_views_ != nullptr) {
    init_views_->Execute(ctx, scene_textures_);
  }
}

auto SceneRenderer::DescribeExposureProductLayout(const RenderContext& ctx)
  -> ExposureProductLayout
{
  auto layout = ExposureProductLayout {};
  layout.fp32_only = ctx.current_view.hdr_fp32_only;
  const auto extent = ResolveRenderContextTargetExtent(ctx).value_or(
    ActiveSceneTextures().GetExtent());
  layout.products.at(0) = {
    kSceneColorExposureProduct,
    extent.x,
    extent.y,
    1U,
    environment::ResolveSceneBackground(ctx).has_value() ? 1U : 0U,
    std::bit_cast<std::uint32_t>(1.0F),
  };
  if (environment_) {
    const auto required = environment_->DescribeViewRadianceLayout(ctx);
    std::size_t index = 1U;
    const auto append
      = [&](const std::uint32_t id, const glm::uvec3 size, float gain) -> void {
      if (size.x != 0U) {
        layout.products.at(index++) = {
          id,
          size.x,
          size.y,
          size.z,
          2U,
          std::bit_cast<std::uint32_t>(gain),
        };
      }
    };
    append(kSkyViewExposureProduct, required.sky_view, 1.0F);
    append(kAerialExposureProduct, required.aerial_perspective,
      required.aerial_rgb_gain);
    append(kFogExposureProduct, required.volumetric_fog, 1.0F);
  }
  return layout;
}

auto SceneRenderer::PrepareGpuDebugPrimitives(
  RenderContext& ctx, graphics::CommandRecorder& recorder) -> ShaderVisibleIndex
{
  ctx.current_view.gpu_debug_bindings_slot = kInvalidShaderVisibleIndex;
  if (gpu_debug_primitive_pass_ == nullptr) {
    return kInvalidShaderVisibleIndex;
  }
  return gpu_debug_primitive_pass_->Prepare(ctx, recorder);
}

auto SceneRenderer::GetGpuDebugPrimitiveStats(const ViewId view_id) const
  -> std::optional<GpuDebugPrimitiveStats>
{
  if (gpu_debug_primitive_pass_ == nullptr) {
    return std::nullopt;
  }
  return gpu_debug_primitive_pass_->GetStats(view_id);
}

auto SceneRenderer::PrepareExposureDomain(
  RenderContext& ctx, graphics::CommandRecorder& recorder) -> bool
{
  // Nothing of this view's frame is published yet: exposure work recorded
  // here must not read an earlier view record's lighting.
  ctx.current_view.view_frame_bindings_slot = kInvalidShaderVisibleIndex;
  profiling::CpuProfileScope cpu_scope(
    "Vortex.SceneRenderer.PrepareExposureDomain",
    profiling::ProfileCategory::kPass);
  if (!post_process_
    || !ctx.current_view.feature_mask.Has(
      CompositionView::ViewFeatureMask::kSceneLighting)) {
    return true;
  }
  post_process_->SetResolvedConfig(
    ResolveAuthoredPostProcessConfig(ctx, *post_process_));
  const auto control
    = renderer_.GetDiagnosticsService().GetHdrPrecisionControl();
  ctx.current_view.hdr_fp32_only = control == HdrPrecisionControl::kProduction
    || control == HdrPrecisionControl::kFp32Only;
  auto layout = DescribeExposureProductLayout(ctx);
  auto candidate = postprocess::ExposurePass::StateLease {};
  const auto handle = ctx.current_view.view_state_handle;
  if (handle != CompositionView::kInvalidViewStateHandle) {
    auto& retained = exposure_product_layouts_[handle];
    if (retained.revision == 0U || retained.products != layout.products
      || retained.fp32_only != layout.fp32_only) {
      if (retained.revision != 0U && retained.fp32_only != layout.fp32_only
        && environment_) {
        // Radiance history is rebuilt across the P=1 control boundary. Exposure
        // gain and authored transition state remain with PostProcess.
        environment_->RemoveViewState(ctx.current_view.view_id);
      }
      CHECK_NE_F(
        retained.revision, (std::numeric_limits<std::uint64_t>::max)());
      layout.revision = retained.revision + 1U;
      retained = layout;
    }
    std::uint32_t expected = 0U;
    for (const auto& product : retained.products) {
      if (product.front() != 0U) {
        expected |= 1U << (product.front() - 1U);
      }
    }
    candidate = post_process_->SelectPrecisionCandidate(ctx,
      {
        .product_layout_revision = retained.revision,
        .expected_products = expected,
      });
  }
  // Raw harness views without a retained family cannot export conditional HDR.
  if (!active_scene_texture_lease_) {
    candidate.reset();
  }
  const auto fp32_reference = control == HdrPrecisionControl::kFp32Reference;
  ctx.current_view.hdr_color_format = candidate && !fp32_reference
    ? Format::kRGBA16Float
    : Format::kRGBA32Float;
  ctx.current_view.frame_exposure = post_process_->PrepareFrameExposure(
    ctx, recorder, fp32_reference || !candidate, candidate, fp32_reference);
  return ctx.current_view.frame_exposure != nullptr;
}

void SceneRenderer::BindPreparedView(RenderContext& ctx)
{
  ctx.current_view.prepared_frame.reset(nullptr);
  if (init_views_ != nullptr && ctx.current_view.view_id != kInvalidViewId) {
    ctx.current_view.prepared_frame = observer_ptr<const PreparedSceneFrame> {
      init_views_->GetPreparedSceneFrame(ctx.current_view.view_id)
    };
  }
}

void SceneRenderer::PrimePreparedView(RenderContext& ctx)
{
  PrimePreparedViews(ctx);
  BindPreparedView(ctx);
}

void SceneRenderer::RenderViewFamily(RenderContext& ctx)
{
  struct AuxiliaryProduct {
    std::shared_ptr<graphics::Texture> texture;
  };

  // Each family selects its own lights and builds its own grid; an earlier
  // family in this frame (an offscreen render) leaves nothing behind.
  BeginViewFamily();
  try {
    PrimePreparedViews(ctx);
  } catch (const std::exception& error) {
    for (auto& view : ctx.frame_views) {
      if (!view.is_scene_view) {
        continue;
      }
      view.rendered = false;
      view_render_status_[view.view_id] = {
        .view_id = view.view_id,
        .frame_sequence = ctx.frame_sequence,
        .state = ViewRenderState::kFailed,
        .failure = ViewRenderFailure::kRequiredInput,
        .lighting_failure = {},
        .required_input_views = {},
      };
    }
    ResetPerViewSceneProducts();
    LOG_F(ERROR, "Scene preparation failed: {}", error.what());
    return;
  }
  const auto allocations_before_frame
    = scene_texture_pool_.GetAllocationCount();
  scene_texture_pool_.ExpectLeases(
    static_cast<std::size_t>(std::ranges::count_if(ctx.frame_views,
      [](const auto& view) -> bool { return view.is_scene_view; })));
  auto rendered_scene_view_count = std::size_t { 0U };
  auto auxiliary_products
    = std::unordered_map<CompositionView::AuxOutputId, AuxiliaryProduct> {};
  for (std::size_t view_index = 0U; view_index < ctx.frame_views.size();
    ++view_index) {
    const auto& entry = ctx.frame_views.at(view_index);
    if (!entry.is_scene_view) {
      continue;
    }

    ctx.frame_views.at(view_index).rendered = false;
    auto& result = view_render_status_[entry.view_id];
    result = {
      .view_id = entry.view_id,
      .frame_sequence = ctx.frame_sequence,
      .state = ViewRenderState::kFailed,
      .failure = ViewRenderFailure::kRequiredInput,
      .lighting_failure = {},
      .required_input_views = {},
    };
    for (const auto& input : entry.resolved_aux_inputs) {
      if (input.valid && input.input.required) {
        result.required_input_views.push_back(input.producer_view_id);
      }
    }
    if (std::ranges::any_of(entry.resolved_aux_inputs,
          [&auxiliary_products](const auto& input) -> auto {
            return input.valid && input.input.required
              && !auxiliary_products.contains(input.input.id);
          })) {
      LogViewRejection(entry.view_id, "a required auxiliary input is missing");
      continue;
    }
    internal::PerViewScope view_scope { ctx, view_index };
    try {
      result.failure = ViewRenderFailure::kAllocation;
      if (post_process_
        && ctx.current_view.feature_mask.Has(
          CompositionView::ViewFeatureMask::kSceneLighting)) {
        ctx.current_view.hdr_color_format = Format::kRGBA32Float;
      }
      const auto lease_key = BuildSceneTextureLeaseKey(ctx);
      auto color_config = scene_textures_.GetConfig();
      color_config.extent = lease_key.extent;
      color_config.scene_color_format = lease_key.scene_color_format;
      color_config.msaa_sample_count = lease_key.msaa_sample_count;
      auto color = scene_color_pool_->Acquire(ctx.current_view.view_id,
        SceneTextures::SceneColorDescriptor(color_config),
        ctx.current_view.view_state_handle
          != CompositionView::kInvalidViewStateHandle);
      auto scene_texture_lease = std::make_shared<SceneTextureLease>(
        scene_texture_pool_.Acquire(lease_key, std::move(color)));
      active_scene_texture_lease_ = scene_texture_lease;
      auto& leased_scene_textures = scene_texture_lease->GetSceneTextures();
      active_scene_textures_ = &leased_scene_textures;
      inspected_scene_textures_ = &leased_scene_textures;
      auto restore_scene_texture_family = ScopeGuard([this] noexcept -> void {
        active_scene_textures_ = &scene_textures_;
        // Attachment reuse waits for its submitted frame, independently of any
        // retained color reader. No callback reaches the pool after
        // destruction.
        active_scene_texture_lease_->Retire(gfx_);
        active_scene_texture_lease_.reset();
      });
      BindPreparedView(ctx);
      ResetPerViewSceneProducts();
      renderer_.DispatchViewExtensionsOnViewSetup(ctx);
      result.failure = ViewRenderFailure::kRecording;
      auto recording = gfx_.AcquireCommandRecorder(
        gfx_.QueueKeyFor(graphics::QueueRole::kGraphics), "Vortex View",
        graphics::SubmissionPolicy::kExplicit);
      if (!recording) {
        LogViewRejection(entry.view_id, "no command recorder");
        continue;
      }
      auto& recorder = *recording;
      renderer_.GetDiagnosticsService().AttachGpuTimelineCollector(recorder);
      // Groups the view's GPU work in the GPU work summary.
      auto gpu_view_scope = std::optional<graphics::GpuEventScope> {};
      gpu_view_scope.emplace(recorder, gpu_work::kViewLabel,
        profiling::ProfileGranularity::kTelemetry,
        profiling::ProfileCategory::kPass,
        profiling::Vars(profiling::Var("view", entry.view_id.get()),
          profiling::Var("name", entry.debug_name)));
      recorder.OnSubmission(
        [this](const graphics::SubmissionOutcome outcome) -> void {
          if (outcome != graphics::SubmissionOutcome::kSubmitted) {
            ResetPerViewSceneProducts();
          }
        });
      if (!renderer_.PublishCurrentViewPreSceneFrameBindings(
            ctx, recorder, *this)) {
        LogViewRejection(
          entry.view_id, "pre-scene frame bindings were not published");
        continue;
      }
      renderer_.DispatchViewExtensionsOnPreRenderViewGpu(ctx, recorder);
      if (!RenderCurrentView(ctx, recorder)) {
        continue;
      }
      for (const auto& input : entry.resolved_aux_inputs) {
        if (!input.valid
          || input.kind != CompositionView::AuxOutputKind::kColorTexture) {
          continue;
        }
        const auto product_it = auxiliary_products.find(input.input.id);
        if (product_it == auxiliary_products.end()) {
          continue;
        }
        auto target
          = ResolveFramebufferColorTexture(ResolveViewOutputTarget(ctx));
        if (!target || product_it->second.texture.get() == target.get()) {
          throw std::runtime_error("Invalid auxiliary consumer color target");
        }

        graphics::GpuEventScope consume_scope(recorder,
          gpu_work::kAuxViewConsumeLabel,
          profiling::ProfileGranularity::kTelemetry,
          profiling::ProfileCategory::kPass,
          profiling::Vars(profiling::Var("aux_id", input.input.id.get()),
            profiling::Var("producer_view", input.producer_view_id.get()),
            profiling::Var("consumer_view", entry.view_id.get()),
            profiling::Var("debug_name", input.debug_name)));
        auto& source = *product_it->second.texture;
        TrackAuxiliaryColorTexture(gfx_, recorder, source);
        TrackAuxiliaryColorTexture(gfx_, recorder, *target);
        CopyAuxiliaryTextureToRegion(
          recorder, source, *target, BuildAuxiliaryConsumerViewport(*target));
        recorder.RequireResourceStateFinal(
          source, graphics::ResourceStates::kRenderTarget);
        recorder.RequireResourceStateFinal(
          *target, graphics::ResourceStates::kRenderTarget);
        recorder.FlushBarriers();
        LOG_F(INFO,
          "Vortex.AuxView.Consume frame={} aux_id={} producer_view={} "
          "consumer_view={} texture='{}' target='{}'",
          ctx.frame_sequence.get(), input.input.id.get(),
          input.producer_view_id.get(), entry.view_id.get(),
          source.GetDescriptor().debug_name,
          target->GetDescriptor().debug_name);
      }
      if (!entry.produced_aux_outputs.empty()
        && !ResolveFramebufferColorTexture(ResolveViewOutputTarget(ctx))) {
        throw std::runtime_error(
          "Required auxiliary output has no color texture");
      }
      if (!renderer_.PublishCurrentViewPostSceneFrameBindings(ctx, *this)) {
        LogViewRejection(
          entry.view_id, "post-scene frame bindings were not published");
        ResetPerViewSceneProducts();
        continue;
      }
      renderer_.DispatchViewExtensionsOnPostRenderViewGpu(ctx, recorder);
      gpu_view_scope.reset();
      result.failure = ViewRenderFailure::kSubmission;
      if (!recording.Submit()) {
        LogViewRejection(entry.view_id, "submission failed");
        ResetPerViewSceneProducts();
        continue;
      }
      ctx.frame_views.at(view_index).rendered = true;
      result.state = ViewRenderState::kSubmitted;
      result.failure = ViewRenderFailure::kNone;
      const auto lighting_bindings = lighting_
        ? lighting_->InspectForwardLightBindings(entry.view_id)
        : nullptr;
      result.lighting_validated
        = lighting_bindings == nullptr || lighting_bindings->local_count == 0U;
      result.output_checks_lighting = published_view_post_processed_;
      ++rendered_scene_view_count;

      for (const auto& output : entry.produced_aux_outputs) {
        if (output.kind != CompositionView::AuxOutputKind::kColorTexture) {
          continue;
        }
        auto texture
          = ResolveFramebufferColorTexture(ResolveViewOutputTarget(ctx));
        CHECK_F(static_cast<bool>(texture),
          "SceneRenderer: auxiliary output {} from view {} has no color "
          "texture",
          output.id.get(), entry.view_id.get());
        auxiliary_products.insert_or_assign(output.id,
          AuxiliaryProduct {
            .texture = texture,
          });
        LOG_F(INFO,
          "Vortex.AuxView.Extract frame={} aux_id={} producer_view={} "
          "texture='{}' debug_name='{}'",
          ctx.frame_sequence.get(), output.id.get(), entry.view_id.get(),
          texture->GetDescriptor().debug_name, output.debug_name);
      }

    } catch (const std::exception& error) {
      result.state = ViewRenderState::kFailed;
      if (result.failure == ViewRenderFailure::kNone) {
        result.failure = ViewRenderFailure::kRecording;
      }
      if (ctx.frame_views.at(view_index).rendered) {
        --rendered_scene_view_count;
      }
      ctx.frame_views.at(view_index).rendered = false;
      ResetPerViewSceneProducts();
      LOG_F(ERROR, "View {} failed: {}", entry.view_id.get(), error.what());
    }
  }

  const auto allocations_after_frame = scene_texture_pool_.GetAllocationCount();
  // Steady frames reuse their leases; only a frame that allocates is logged.
  if (allocations_after_frame != allocations_before_frame) {
    LOG_F(INFO,
      "Vortex.SceneTextureLeasePool.Churn frame={} scene_views={} "
      "allocations_before={} allocations_after={} allocations_delta={} "
      "live_leases={}",
      ctx.frame_sequence.get(), rendered_scene_view_count,
      allocations_before_frame, allocations_after_frame,
      allocations_after_frame - allocations_before_frame,
      scene_texture_pool_.GetLiveLeaseCount());
  }
}

auto SceneRenderer::GetResidentContentRevision() const noexcept
  -> ResidentContentRevision
{
  return ResidentContentRevision {
    .textures = init_views_ ? init_views_->GetTextureContentRevision() : 0U,
    .geometry = init_views_ ? init_views_->GetGeometryContentRevision() : 0U,
    .environment_probes = environment_
      ? environment_->InspectProbeState().probes.probe_revision
      : 0U,
    .exposure_masks
    = post_process_ ? post_process_->GetExposureMaskContentRevision() : 0U,
  };
}

auto SceneRenderer::InspectViewRenderStatus(ViewId view_id) const
  -> std::optional<ViewRenderStatus>
{
  const auto found = view_render_status_.find(view_id);
  if (found == view_render_status_.end()) {
    return std::nullopt;
  }
  auto result = found->second;
  if (result.state == ViewRenderState::kSubmitted
    && !result.lighting_validated) {
    if (!lighting_ || !lighting_->InspectGridResources(view_id).status) {
      result.lighting_validated = true;
    } else if (const auto completed = lighting_->InspectCompletedGrid(view_id);
      completed && completed->sequence == result.frame_sequence) {
      result.lighting_validated
        = completed->status.state == kLightGridBuildValid;
      if (completed->status.state == kLightGridBuildFailed) {
        result.state = ViewRenderState::kFailed;
        result.failure = ViewRenderFailure::kLighting;
        result.gpu_lighting_failure = completed->status.reason;
      }
    }
  }
  if (result.state == ViewRenderState::kSubmitted) {
    for (const auto source : result.required_input_views) {
      const auto dependency = InspectViewRenderStatus(source);
      if (!dependency || dependency->frame_sequence != result.frame_sequence
        || dependency->state == ViewRenderState::kFailed) {
        result.state = ViewRenderState::kFailed;
        result.failure = ViewRenderFailure::kRequiredInput;
        result.lighting_validated = false;
        break;
      }
      result.lighting_validated &= dependency->lighting_validated;
    }
  }
  return result;
}

auto SceneRenderer::ResolveViewLightingFrameSlot(ViewId view_id) const
  -> ShaderVisibleIndex
{
  return lighting_ ? lighting_->ResolveLightingFrameSlot(view_id)
                   : kInvalidShaderVisibleIndex;
}

auto SceneRenderer::OnRender(RenderContext& ctx) -> bool
{
  if (!ctx.frame_views.empty() && ctx.current_view.view_id == kInvalidViewId
    && !ctx.per_view_scope_active_) {
    RenderViewFamily(ctx);
    return std::ranges::any_of(
      ctx.frame_views, [](const auto& view) -> auto { return view.rendered; });
  }
  // A single view starts from nothing another view published: a standalone
  // render is its own family, a scoped view keeps only the family's lights.
  if (ctx.per_view_scope_active_) {
    ResetPerViewSceneProducts();
  } else {
    BeginViewFamily();
  }
  auto& result = view_render_status_[ctx.current_view.view_id];
  result = {
    .view_id = ctx.current_view.view_id,
    .frame_sequence = ctx.frame_sequence,
    .state = ViewRenderState::kFailed,
    .failure = ViewRenderFailure::kRecording,
    .lighting_failure = {},
    .required_input_views = {},
  };
  try {
    auto recording = gfx_.AcquireCommandRecorder(
      gfx_.QueueKeyFor(graphics::QueueRole::kGraphics), "Vortex View",
      graphics::SubmissionPolicy::kExplicit);
    if (!recording) {
      LogViewRejection(ctx.current_view.view_id, "no command recorder");
      return false;
    }
    auto& recorder = *recording;
    renderer_.GetDiagnosticsService().AttachGpuTimelineCollector(recorder);
    auto gpu_view_scope = std::optional<graphics::GpuEventScope> {};
    gpu_view_scope.emplace(recorder, gpu_work::kViewLabel,
      profiling::ProfileGranularity::kTelemetry,
      profiling::ProfileCategory::kPass,
      profiling::Vars(profiling::Var("view", ctx.current_view.view_id.get()),
        profiling::Var("name",
          ctx.current_view.composition_view != nullptr
            ? ctx.current_view.composition_view->name
            : std::string_view {})));
    recorder.OnSubmission(
      [this](const graphics::SubmissionOutcome outcome) -> void {
        if (outcome != graphics::SubmissionOutcome::kSubmitted) {
          ResetPerViewSceneProducts();
        }
      });
    if (!ctx.current_view.frame_exposure
      && !renderer_.PublishCurrentViewPreSceneFrameBindings(
        ctx, recorder, *this)) {
      LogViewRejection(ctx.current_view.view_id,
        "pre-scene frame bindings were not published");
      return false;
    }
    if (!RenderCurrentView(ctx, recorder)) {
      ResetPerViewSceneProducts();
      return false;
    }
    gpu_view_scope.reset();
    result.failure = ViewRenderFailure::kSubmission;
    if (!recording.Submit()) {
      LogViewRejection(ctx.current_view.view_id, "submission failed");
      ResetPerViewSceneProducts();
      return false;
    }
    result.state = ViewRenderState::kSubmitted;
    result.failure = ViewRenderFailure::kNone;
    const auto lighting_bindings = lighting_
      ? lighting_->InspectForwardLightBindings(ctx.current_view.view_id)
      : nullptr;
    result.lighting_validated
      = lighting_bindings == nullptr || lighting_bindings->local_count == 0U;
    result.output_checks_lighting = published_view_post_processed_;
    return true;
  } catch (const std::exception& error) {
    ResetPerViewSceneProducts();
    LOG_F(ERROR, "View {} failed: {}", ctx.current_view.view_id.get(),
      error.what());
    return false;
  }
}

auto SceneRenderer::RenderDepthPrepass(RenderContext& ctx,
  graphics::CommandRecorder& recorder, SceneTextures& scene_textures,
  const bool wants_depth_prepass) -> void
{
  const auto prepass = depth_prepass_ != nullptr && wants_depth_prepass
    && ctx.current_view.depth_prepass_mode != DepthPrePassMode::kDisabled;
  graphics::GpuEventScope stage_scope(recorder, gpu_work::kDepthPrepassLabel,
    profiling::ProfileGranularity::kTelemetry,
    profiling::ProfileCategory::kPass);
  ctx.current_view.draw_visibility = {};
  if (occlusion_ != nullptr) {
    // Phase 2 tests against phase 1 depth, so occlusion needs the prepass.
    occlusion_->SetConfig(OcclusionConfig {
      .enabled = prepass && renderer_.GetOcclusionEnabled(),
    });
    occlusion_->BuildPhase1(ctx, recorder, scene_textures);
  }
  if (!prepass) {
    ctx.current_view.depth_prepass_completeness
      = DepthPrePassCompleteness::kDisabled;
    ctx.current_view.scene_depth_product_valid = false;
    return;
  }

  depth_prepass_->SetConfig(DepthPrepassConfig {
    .mode = ctx.current_view.depth_prepass_mode,
    .write_velocity = scene_textures.GetVelocity() != nullptr,
  });
  depth_prepass_->ExecutePhase1(ctx, recorder, scene_textures);
  if (occlusion_ != nullptr && occlusion_->NeedsPhase2(ctx)) {
    // Without phase 1 depth there is nothing to test against; phase 2 then
    // keeps every draw in the frustum.
    auto pyramid = std::optional<ScreenHzbModule::OcclusionPyramid> {};
    if (screen_hzb_ != nullptr && depth_prepass_->HasPendingPhase2()) {
      pyramid = screen_hzb_->BuildOcclusionPyramid(ctx, recorder,
        screen_hzb_->ResolveViewDepthSource(
          ctx, scene_textures.GetSceneDepth()));
    }
    occlusion_->BuildPhase2(ctx, recorder, pyramid);
  }
  depth_prepass_->ExecutePhase2(ctx, recorder, scene_textures);
  ctx.current_view.depth_prepass_completeness
    = depth_prepass_->GetCompleteness();
  ctx.current_view.scene_depth_product_valid
    = depth_prepass_->HasValidDepthProduct();
}

auto SceneRenderer::ResolveShadowReceivers(
  const RenderContext& ctx, const SceneTextures& scene_textures)
  -> std::optional<shadows::ShadowReceiverView>
{
  const auto& view = ctx.current_view;
  if (!view.IsEarlyDepthComplete() || !view.HasValidSceneDepthProduct()
    || view.resolved_view == nullptr
    || (environment_ != nullptr
      && ViewRendersVolumetricFog(ctx, *environment_))) {
    return std::nullopt;
  }
  auto* depth = scene_textures.GetSceneDepthResource().get();
  if (depth == nullptr) {
    return std::nullopt;
  }
  const auto depth_srv = RegisterSceneTextureView(*depth,
    MakeSrvDesc(*depth, ResolveDepthSrvFormat(depth->GetDescriptor().format)));
  const auto& resolved = *view.resolved_view;
  const auto extent = scene_textures.GetExtent();
  const auto clamped = internal::ResolveClampedViewportState(
    resolved.Viewport(), resolved.Scissor(), extent.x, extent.y);
  return shadows::ShadowReceiverView {
    .view_id = view.view_id,
    .scene_depth = observer_ptr<const graphics::Texture> { depth },
    .scene_depth_srv = depth_srv,
    .inverse_view_projection
    = glm::inverse(resolved.ProjectionMatrix() * resolved.ViewMatrix()),
    .view_matrix = resolved.ViewMatrix(),
    .viewport
    = glm::vec4 { clamped.viewport.top_left_x, clamped.viewport.top_left_y,
      clamped.viewport.width, clamped.viewport.height },
    .near_plane = resolved.NearPlane(),
  };
}

auto SceneRenderer::RenderCurrentView(
  RenderContext& ctx, graphics::CommandRecorder& recorder) -> bool
{
  deferred_lighting_state_ = {};
  auto& scene_textures = ActiveSceneTextures();
  if (!ctx.current_view.frame_exposure) {
    ctx.current_view.hdr_color_format
      = scene_textures.GetConfig().scene_color_format;
  }
  if (const auto target_extent = ResolveRenderContextTargetExtent(ctx);
    target_extent.has_value() && *target_extent != scene_textures.GetExtent()) {
    ResizeSceneTextureFamily(*target_extent);
  }

  const auto shading_mode = ResolveShadingModeForCurrentView(ctx);
  // The geometry view (wireframe, or a geometry view debug mode) draws the
  // geometry straight to scene color: no depth prepass, lighting, sky, fog or
  // translucency.
  const auto geometry_view_only = ctx.render_mode == RenderMode::kWireframe
    || IsGeometryViewDebugMode(ctx.shader_debug_mode);
  const auto feature_spec
    = ResolveViewFeatureProfileSpec(ctx.current_view.feature_profile);
  const auto feature_mask = ctx.current_view.feature_mask;
  const auto depth_only_variant = feature_spec.depth_only;
  const auto shadow_only_variant = feature_spec.shadow_only;
  const auto diagnostics_only_variant = feature_spec.diagnostics_only;
  const auto wants_scene_lighting
    = feature_mask.Has(CompositionView::ViewFeatureMask::kSceneLighting)
    && !depth_only_variant && !shadow_only_variant && !diagnostics_only_variant;
  const auto wants_shadow_products
    = feature_mask.Has(CompositionView::ViewFeatureMask::kShadows)
    || shadow_only_variant;
  const auto wants_environment = wants_scene_lighting
    && feature_mask.Has(CompositionView::ViewFeatureMask::kEnvironment);
  const auto wants_translucency = wants_scene_lighting
    && feature_mask.Has(CompositionView::ViewFeatureMask::kTranslucency);
  const auto wants_lighting_selection
    = wants_scene_lighting || wants_shadow_products;
  const auto wants_depth_prepass = wants_scene_lighting || depth_only_variant;
  const auto wants_resolve = wants_scene_lighting || depth_only_variant;
  const auto wants_scene_texture_publication
    = wants_scene_lighting || depth_only_variant;
  ctx.current_view.screen_hzb_request
    = geometry_view_only || !wants_scene_lighting
    ? RenderContext::ScreenHzbRequest {}
    : ResolveScreenHzbRequest(ctx, shading_mode);
  if (depth_only_variant) {
    ctx.current_view.depth_prepass_mode = DepthPrePassMode::kOpaqueAndMasked;
  }
  if (geometry_view_only || !wants_depth_prepass) {
    ctx.current_view.depth_prepass_mode = DepthPrePassMode::kDisabled;
  }
  ctx.current_view.scene_depth_product_valid = false;
  // Renderer Core materializes the eligible views and selects the current
  // scene-view cursor in RenderContext. SceneRenderer owns the stage chain for
  // that selected current view only.

  // Select initializer lists, not temporary vectors, in diagnostic aggregates.
  // MSVC 19.51 leaks vector proxies for conditional member initializers.
  // Constructing each member directly from the selected list avoids that
  // lifetime bug and the extra vector move. Outside the engine, with
  // /MDd, a vector member initialized by `flag ? Vector {"a"} : Vector {}`
  // leaks 16 bytes.

  // Stage 2: InitViews
  if (ctx.current_view.prepared_frame == nullptr) {
    PrimePreparedView(ctx);
  }
  if (post_process_ && wants_scene_lighting) {
    std::ignore = ResolveAuthoredPostProcessConfig(ctx, *post_process_);
  }
  ctx.current_view.history_discontinuity
    = renderer_.CapturedViewDiscontinuities(
        ctx.current_view.view_state_handle, ctx.frame_sequence)
    != 0U;
  RecordDiagnosticsPass(renderer_,
    DiagnosticsPassRecord {
      .name = "Vortex.Stage2.InitViews",
      .kind = DiagnosticsPassKind::kCpuOnly,
      .executed = ctx.current_view.prepared_frame != nullptr,
      .inputs = {},
      .outputs = { "Vortex.PreparedSceneFrame" },
      .missing_inputs = ctx.current_view.prepared_frame == nullptr
        ? std::initializer_list<std::string> { "PreparedSceneFrame" }
        : std::initializer_list<std::string> {},
    });
  if (diagnostics_only_variant) {
    RecordDiagnosticsPass(renderer_,
      DiagnosticsPassRecord {
        .name = "Vortex.FeatureVariant.DiagnosticsOnly",
        .kind = DiagnosticsPassKind::kCpuOnly,
        .executed = true,
        .inputs = {},
        .outputs = { "Vortex.DiagnosticsLedger" },
        .missing_inputs = {},
      });
    RecordDiagnosticsProduct(renderer_,
      DiagnosticsProductRecord {
        .name = "Vortex.DiagnosticsLedger",
        .producer_pass = "Vortex.FeatureVariant.DiagnosticsOnly",
        .resource_name = {},
        .descriptor = "frame-ledger",
        .published = true,
        .valid = true,
      });
  }

  // The first view that needs them selects the lights and builds the grid for
  // the whole family. A view that wants only shadows needs no grid, so it
  // leaves that to the next one.
  if ((lighting_ != nullptr || shadows_ != nullptr) && wants_lighting_selection
    && lights_selected_sequence_ != ctx.frame_sequence) {
    if (auto* scene_mutable = ctx.GetSceneMutable().get();
      scene_mutable != nullptr) {
      scene_mutable->Update(false);
      scene_mutable->SyncObservers();
      auto& resolver = scene_mutable->GetDirectionalLightResolver();
      resolver.Validate();
      BuildFrameLightSelection(*scene_mutable, resolver,
        ctx.frame_sequence.get(), frame_light_selection_);
    } else {
      frame_light_selection_ = FrameLightSelection {
        .directional_lights = {},
        .local_lights = {},
        .selection_epoch = ctx.frame_sequence.get(),
      };
    }
    lights_selected_sequence_ = ctx.frame_sequence;
  }
  if (lighting_ != nullptr && wants_scene_lighting
    && lighting_grid_built_sequence_ != ctx.frame_sequence) {
    CollectLightingViewInputs(ctx, init_views_.get(), frame_lighting_views_);
    const auto preparation = lighting_->BuildLightGrid(FrameLightingInputs {
      .frame_light_set = &frame_light_selection_,
      .active_views = std::span(frame_lighting_views_),
    });
    if (!preparation) {
      ReportLightingFailure(preparation.error(), ctx.current_view.view_id);
      return false;
    }
    lighting_grid_built_sequence_ = ctx.frame_sequence;
  }
  if (lighting_ != nullptr && wants_scene_lighting) {
    published_view_frame_bindings_.lighting_frame_slot
      = lighting_->ResolveLightingFrameSlot(ctx.current_view.view_id);
    const auto lighting_bindings
      = lighting_->InspectForwardLightBindings(ctx.current_view.view_id);
    if (lighting_bindings == nullptr) {
      LogViewRejection(
        ctx.current_view.view_id, "forward light bindings are missing");
      return false;
    }
    published_view_frame_bindings_.lighting_view_generation
      = lighting_bindings->view_generation;
    deferred_lighting_state_.published_lighting_frame_slot
      = published_view_frame_bindings_.lighting_frame_slot;
    RecordDiagnosticsPass(renderer_,
      DiagnosticsPassRecord {
        .name = "Vortex.Stage6.ForwardLightData",
        .kind = lighting_bindings->local_count != 0U
          ? DiagnosticsPassKind::kCompute
          : DiagnosticsPassKind::kCpuOnly,
        .executed = published_view_frame_bindings_.lighting_frame_slot
          != kInvalidShaderVisibleIndex,
        .inputs = { "FrameLightSelection" },
        .outputs = { "Vortex.LightingFrameBindings" },
        .missing_inputs = {},
      });
    RecordDiagnosticsViewProduct(renderer_, "Vortex.LightingFrameBindings",
      "Vortex.Stage6.ForwardLightData",
      published_view_frame_bindings_.lighting_frame_slot);
  }

  // Stage 3: Occlusion phases + depth prepass + early velocity
  RenderDepthPrepass(ctx, recorder, scene_textures, wants_depth_prepass);
  if (occlusion_ != nullptr) {
    const auto stats = occlusion_->GetStats(ctx.current_view.view_id);
    RecordDiagnosticsPass(renderer_,
      DiagnosticsPassRecord {
        .name = "Vortex.Stage3.Occlusion",
        .kind = DiagnosticsPassKind::kCompute,
        .executed = ctx.current_view.draw_visibility.IsValid(),
        .inputs = { "Vortex.PreparedSceneFrame" },
        .outputs = { "Vortex.OcclusionFrameResults" },
        .missing_inputs = {},
      });
    RecordDiagnosticsProduct(renderer_,
      DiagnosticsProductRecord {
        .name = "Vortex.OcclusionFrameResults",
        .producer_pass = "Vortex.Stage3.Occlusion",
        .resource_name = {},
        .descriptor = OcclusionStatsDescriptor(stats),
        .published = stats.has_value(),
        .valid = ctx.current_view.draw_visibility.IsValid(),
      });
  }
  RecordDiagnosticsPass(renderer_,
    DiagnosticsPassRecord {
      .name = "Vortex.Stage3.DepthPrepass",
      .kind = DiagnosticsPassKind::kGraphics,
      .executed = depth_prepass_ != nullptr
        && ctx.current_view.depth_prepass_completeness
          != DepthPrePassCompleteness::kDisabled,
      .inputs = {},
      .outputs = wants_depth_prepass
        ? std::initializer_list<std::string> { "Vortex.SceneDepth",
            "Vortex.PartialDepth", }
        : std::initializer_list<std::string> {},
      .missing_inputs = {},
    });
  if (ctx.current_view.depth_prepass_completeness
    == DepthPrePassCompleteness::kComplete) {
    PublishDepthPrepassProducts();
    RecordDiagnosticsProduct(renderer_,
      DiagnosticsProductRecord {
        .name = "Vortex.SceneDepth",
        .producer_pass = "Vortex.Stage3.DepthPrepass",
        .resource_name
        = std::string { scene_textures.GetSceneDepth().GetName() },
        .descriptor
        = ShaderVisibleDescriptor(scene_texture_bindings_.scene_depth_srv),
        .published
        = scene_texture_bindings_.scene_depth_srv != kInvalidShaderVisibleIndex,
        .valid = ctx.current_view.scene_depth_product_valid,
      });
  }

  // Stage 4: reserved - GeometryVirtualizationService

  // Stage 5: Occlusion / HZB
  published_screen_hzb_bindings_ = {};
  ctx.current_view.screen_hzb_closest_texture.reset(nullptr);
  ctx.current_view.screen_hzb_furthest_texture.reset(nullptr);
  ctx.current_view.screen_hzb_previous_furthest_texture.reset(nullptr);
  ctx.current_view.screen_hzb_frame_slot = kInvalidShaderVisibleIndex;
  ctx.current_view.screen_hzb_previous_furthest_srv
    = kInvalidShaderVisibleIndex;
  ctx.current_view.screen_hzb_width = 0U;
  ctx.current_view.screen_hzb_height = 0U;
  ctx.current_view.screen_hzb_mip_count = 0U;
  ctx.current_view.screen_hzb_available = false;
  ctx.current_view.screen_hzb_has_previous = false;
  if (screen_hzb_ != nullptr && ctx.current_view.CanBuildScreenHzb()) {
    screen_hzb_->Execute(ctx, recorder, scene_textures);
    const auto& screen_hzb_output = screen_hzb_->GetCurrentOutput();
    published_screen_hzb_bindings_ = screen_hzb_output.bindings;
    if (screen_hzb_output.closest_texture != nullptr) {
      ctx.current_view.screen_hzb_closest_texture
        = observer_ptr<const graphics::Texture> {
            screen_hzb_output.closest_texture.get()
          };
    }
    if (screen_hzb_output.furthest_texture != nullptr) {
      ctx.current_view.screen_hzb_furthest_texture
        = observer_ptr<const graphics::Texture> {
            screen_hzb_output.furthest_texture.get()
          };
    }
    ctx.current_view.screen_hzb_width
      = static_cast<std::uint32_t>(screen_hzb_output.bindings.hzb_size_x);
    ctx.current_view.screen_hzb_height
      = static_cast<std::uint32_t>(screen_hzb_output.bindings.hzb_size_y);
    ctx.current_view.screen_hzb_mip_count
      = screen_hzb_output.bindings.mip_count;
    ctx.current_view.screen_hzb_available = screen_hzb_output.available;
    if (ctx.current_view.screen_hzb_request.WantsPreviousFurthest()) {
      const auto& screen_hzb_previous = screen_hzb_->GetPreviousOutput();
      if (screen_hzb_previous.available
        && screen_hzb_previous.furthest_texture != nullptr) {
        ctx.current_view.screen_hzb_previous_furthest_texture
          = observer_ptr<const graphics::Texture> {
              screen_hzb_previous.furthest_texture.get()
            };
        ctx.current_view.screen_hzb_previous_furthest_srv
          = screen_hzb_previous.bindings.furthest_srv;
        ctx.current_view.screen_hzb_has_previous = true;
      }
    }
    if (screen_hzb_output.available && !PublishScreenHzbProducts(ctx)) {
      return false;
    }
  }
  RecordDiagnosticsPass(renderer_,
    DiagnosticsPassRecord {
      .name = "Vortex.Stage5.ScreenHzbBuild",
      .kind = DiagnosticsPassKind::kCompute,
      .executed = ctx.current_view.screen_hzb_available,
      .inputs = { "Vortex.SceneDepth" },
      .outputs = ctx.current_view.CanBuildScreenHzb()
        ? std::initializer_list<std::string> { "Vortex.ScreenHzb" }
        : std::initializer_list<std::string> {},
      .missing_inputs = ctx.current_view.CanBuildScreenHzb()
          && !ctx.current_view.scene_depth_product_valid
        ? std::initializer_list<std::string> { "Vortex.SceneDepth" }
        : std::initializer_list<std::string> {},
    });
  RecordDiagnosticsViewProduct(renderer_, "Vortex.ScreenHzb",
    "Vortex.Stage5.ScreenHzbBuild",
    published_view_frame_bindings_.screen_hzb_frame_slot);

  // Stage 6: Forward light data / light grid

  // Stage 7: reserved - MaterialCompositionService::PreBasePass

  // Stage 8: Shadow depth
  if (shadows_ != nullptr && wants_shadow_products) {
    const auto draw_frame_slot = published_view_id_ == ctx.current_view.view_id
      ? published_view_frame_bindings_.draw_frame_slot
      : kInvalidShaderVisibleIndex;
    CollectCurrentShadowViewInput(
      ctx, init_views_.get(), draw_frame_slot, frame_shadow_views_);
    for (auto& input : frame_shadow_views_) {
      input.lighting_bindings = lighting_ != nullptr
        ? lighting_->InspectForwardLightBindings(input.view_id)
        : nullptr;
    }
    frame_shadow_preparation_views_.clear();
    for (const auto& view : ctx.frame_views) {
      if (!view.is_scene_view || !view.resolved_view) {
        continue;
      }
      frame_shadow_preparation_views_.push_back({
        .view_id = view.view_id,
        .shadow_caster_dependencies = {},
        .prepared_scene = observer_ptr<const PreparedSceneFrame> { init_views_
            ->GetPreparedSceneFrame(view.view_id) },
        .resolved_view = view.resolved_view,
        .composition_view = view.composition_view,
      });
    }
    shadows_->RenderShadowDepths(FrameShadowInputs {
      .frame_light_set = &frame_light_selection_,
      .active_views = std::span(frame_shadow_views_),
      .preparation_views = std::span(frame_shadow_preparation_views_),
      .view_recorder = observer_ptr { &recorder },
      .receivers = ResolveShadowReceivers(ctx, scene_textures),
    });
  }
  if (shadows_ != nullptr && wants_shadow_products) {
    published_view_frame_bindings_.shadow_frame_slot
      = shadows_->ResolveShadowFrameSlot(ctx.current_view.view_id);
    if (!published_view_frame_bindings_.shadow_frame_slot.IsValid()) {
      if (const auto failure
        = shadows_->InspectPreparationFailure(ctx.current_view.view_id)) {
        ReportLightingFailure(*failure, ctx.current_view.view_id);
      } else {
        LogViewRejection(
          ctx.current_view.view_id, "shadow frame bindings are missing");
      }
      return false;
    }
    shadows_->AttachLocalReads(ctx.current_view.view_id, ctx.frame_sequence,
      ctx.current_view.prepared_frame
        ? ctx.current_view.prepared_frame->preparation_revision
        : 0,
      recorder);
    if (lighting_ != nullptr && wants_scene_lighting) {
      const auto shadow_data
        = shadows_->InspectShadowData(ctx.current_view.view_id);
      if (shadow_data == nullptr) {
        LogViewRejection(ctx.current_view.view_id, "shadow data is missing");
        return false;
      }
      const auto publication = lighting_->PublishShadowReferences(
        ctx.current_view.view_id, *shadow_data);
      if (!publication) {
        ReportLightingFailure(publication.error(), ctx.current_view.view_id);
        return false;
      }
      published_view_frame_bindings_.lighting_frame_slot
        = lighting_->ResolveLightingFrameSlot(ctx.current_view.view_id);
      deferred_lighting_state_.published_lighting_frame_slot
        = published_view_frame_bindings_.lighting_frame_slot;
      RecordDiagnosticsViewProduct(renderer_, "Vortex.LightingFrameBindings",
        "Vortex.Stage8.ShadowDepth",
        published_view_frame_bindings_.lighting_frame_slot);
    }
    deferred_lighting_state_.published_shadow_frame_slot
      = published_view_frame_bindings_.shadow_frame_slot;
    RecordDiagnosticsPass(renderer_,
      DiagnosticsPassRecord {
        .name = "Vortex.Stage8.ShadowDepth",
        .kind = DiagnosticsPassKind::kGraphics,
        .executed = published_view_frame_bindings_.shadow_frame_slot
          != kInvalidShaderVisibleIndex,
        .inputs = { "FrameShadowInputs" },
        .outputs = { "Vortex.ShadowFrameBindings" },
        .missing_inputs = {},
      });
    RecordDiagnosticsViewProduct(renderer_, "Vortex.ShadowFrameBindings",
      "Vortex.Stage8.ShadowDepth",
      published_view_frame_bindings_.shadow_frame_slot);
  }
  // This recording consumes lighting in base, deferred and translucent passes.
  if (lighting_ && published_view_frame_bindings_.lighting_frame_slot.IsValid()
    && !lighting_->AttachResources(ctx.current_view.view_id, recorder)) {
    LogViewRejection(
      ctx.current_view.view_id, "lighting resources could not be attached");
    return false;
  }
  if (reported_lighting_failures_.erase(ctx.current_view.view_id) != 0U) {
    LOG_F(
      INFO, "Lighting recovered for view {}", ctx.current_view.view_id.get());
  }
  if (environment_ != nullptr && wants_environment) {
    published_view_frame_bindings_.environment_frame_slot
      = environment_->PublishEnvironmentBindings(ctx, recorder,
        kInvalidShaderVisibleIndex, kInvalidShaderVisibleIndex,
        &scene_textures);
    environment_lighting_state_.published_environment_frame_slot
      = published_view_frame_bindings_.environment_frame_slot;
    environment_lighting_state_.owned_by_environment_service = true;
    if (!published_view_frame_bindings_.environment_frame_slot.IsValid()) {
      LogViewRejection(
        ctx.current_view.view_id, "environment bindings were not published");
      return false;
    }
    const auto* environment_bindings
      = environment_->InspectBindings(ctx.current_view.view_id);
    if (environment_bindings != nullptr) {
      environment_lighting_state_.published_bindings
        = environment_lighting_state_.published_environment_frame_slot
        != kInvalidShaderVisibleIndex;
      environment_lighting_state_.probe_revision
        = environment_bindings->probes.probe_revision;
    }
    RecordDiagnosticsViewProduct(renderer_, "Vortex.EnvironmentFrameBindings",
      "Vortex.Environment.PublishBindings",
      published_view_frame_bindings_.environment_frame_slot);
  }
  if (((shadows_ != nullptr && wants_shadow_products)
        || (environment_ != nullptr && wants_environment)
        || (lighting_ != nullptr && wants_scene_lighting))
    && !renderer_.RefreshCurrentViewFrameBindings(ctx, *this)) {
    return false;
  }

  // Stage 9: Base pass
  auto base_pass_published = false;
  auto base_pass_wrote_scene_color = false;
  auto base_pass_draw_count = std::uint32_t { 0U };
  if (base_pass_ != nullptr && wants_scene_lighting) {
    base_pass_->SetConfig(BasePassConfig {
      .write_velocity = scene_textures.GetVelocity() != nullptr,
      .early_z_pass_done = ctx.current_view.IsEarlyDepthComplete(),
      .shading_mode = shading_mode,
      .render_mode = ctx.render_mode,
      .shader_debug_mode = ctx.shader_debug_mode,
    });
    const auto base_pass_result
      = base_pass_->Execute(ctx, recorder, scene_textures);
    base_pass_published = base_pass_result.published_base_pass_products;
    base_pass_wrote_scene_color = base_pass_result.wrote_scene_color;
    base_pass_draw_count = base_pass_result.draw_count;
    if (base_pass_result.wrote_scene_color && !geometry_view_only) {
      ctx.current_view.scene_depth_product_valid = true;
    }
    if (base_pass_result.published_base_pass_products
      && base_pass_result.completed_velocity_for_dynamic_geometry) {
      PublishBasePassVelocity();
    }
    if (base_pass_result.published_base_pass_products) {
      if (!PublishDeferredBasePassSceneTextures(ctx)
        || !renderer_.RefreshCurrentViewFrameBindings(ctx, *this)) {
        return false;
      }
    } else if (base_pass_result.wrote_scene_color
      && shading_mode == ShadingMode::kForward && !geometry_view_only) {
      // Forward base shading writes these attachments without producing
      // GBuffers. Publish them for environment consumers and the HDR resolve.
      setup_mode_.SetFlags(SceneTextureSetupMode::Flag::kSceneColor
        | SceneTextureSetupMode::Flag::kSceneDepth);
      RefreshSceneTextureBindings();
      if (!renderer_.RefreshCurrentViewFrameBindings(ctx, *this)) {
        return false;
      }
    }
  }
  auto base_pass_outputs = std::vector<std::string> {};
  if (base_pass_published) {
    base_pass_outputs = { "Vortex.SceneColor", "Vortex.GBuffer" };
  } else if (wants_scene_lighting) {
    base_pass_outputs = { "Vortex.SceneColor" };
  }
  RecordDiagnosticsPass(renderer_,
    DiagnosticsPassRecord {
      .name = "Vortex.Stage9.BasePass",
      .kind = DiagnosticsPassKind::kGraphics,
      .executed = base_pass_wrote_scene_color,
      .inputs = ctx.current_view.draw_visibility.IsValid()
        ? std::initializer_list<std::string> { "Vortex.PreparedSceneFrame",
            "Vortex.OcclusionFrameResults", }
        : std::initializer_list<std::string> { "Vortex.PreparedSceneFrame" },
      .outputs = std::move(base_pass_outputs),
      .missing_inputs = {},
    });
  if (base_pass_wrote_scene_color) {
    RecordDiagnosticsProduct(renderer_,
      DiagnosticsProductRecord {
        .name = "Vortex.BasePassDrawCommands",
        .producer_pass = "Vortex.Stage9.BasePass",
        .resource_name = {},
        .descriptor = BasePassDrawDescriptor(base_pass_draw_count),
        .published = true,
        .valid = true,
      });
  }
  if (base_pass_published) {
    RecordDiagnosticsProduct(renderer_,
      DiagnosticsProductRecord {
        .name = "Vortex.SceneColor",
        .producer_pass = "Vortex.Stage9.BasePass",
        .resource_name
        = std::string { scene_textures.GetSceneColor().GetName() },
        .descriptor
        = ShaderVisibleDescriptor(scene_texture_bindings_.scene_color_srv),
        .published
        = scene_texture_bindings_.scene_color_srv != kInvalidShaderVisibleIndex,
        .valid
        = scene_texture_bindings_.scene_color_srv != kInvalidShaderVisibleIndex,
      });
    RecordDiagnosticsProduct(renderer_,
      DiagnosticsProductRecord {
        .name = "Vortex.GBuffer",
        .producer_pass = "Vortex.Stage9.BasePass",
        .resource_name = {},
        .descriptor
        = ShaderVisibleDescriptor(scene_texture_bindings_.gbuffer_srvs.at(0)),
        .published = HasPublishedGBufferBindings(scene_texture_bindings_),
        .valid = HasPublishedGBufferBindings(scene_texture_bindings_),
      });
  }

  // Stage 11: reserved - MaterialCompositionService::PostBasePass

  // Stage 12: Deferred direct lighting
  const auto rendered_debug_visualization = wants_scene_lighting
    ? RenderDebugVisualization(ctx, recorder, scene_textures)
    : false;
  if (!rendered_debug_visualization && wants_scene_lighting
    && !RenderDeferredLighting(ctx, recorder, scene_textures)) {
    LogViewRejection(ctx.current_view.view_id, "deferred lighting failed");
    return false;
  }
  const auto deferred_lighting_executed = rendered_debug_visualization
    || deferred_lighting_state_.consumed_published_scene_textures;
  RecordDiagnosticsPass(renderer_,
    DiagnosticsPassRecord {
      .name = rendered_debug_visualization ? "Vortex.Stage12.DebugVisualization"
                                           : "Vortex.Stage12.DeferredLighting",
      .kind = DiagnosticsPassKind::kGraphics,
      .executed = deferred_lighting_executed,
      .inputs = { "Vortex.SceneColor", "Vortex.GBuffer",
        "Vortex.LightingFrameBindings", "Vortex.ShadowFrameBindings", },
      .outputs = wants_scene_lighting
        ? std::initializer_list<std::string> { "Vortex.SceneColor" }
        : std::initializer_list<std::string> {},
      .missing_inputs = {},
    });

  // Stage 13: deferred surface indirect lighting. Forward surfaces already
  // consumed the same products in Stage 9 and are not shaded a second time.
  bool indirect_executed = false;
  if (indirect_ && environment_ && wants_scene_lighting
    && !rendered_debug_visualization && !geometry_view_only
    && !IsNonIblDebugMode(ctx.shader_debug_mode)
    && shading_mode == ShadingMode::kDeferred && base_pass_published) {
    if (const auto* bindings
      = environment_->InspectBindings(ctx.current_view.view_id)) {
      indirect_executed
        = indirect_->Record(ctx, recorder, scene_textures, *bindings);
    }
  }
  environment_lighting_state_.indirect_draw_count = indirect_executed ? 1U : 0U;
  RecordDiagnosticsPass(renderer_,
    DiagnosticsPassRecord {
      .name = "Vortex.Stage13.IndirectLighting",
      .kind = DiagnosticsPassKind::kGraphics,
      .executed = indirect_executed,
      .inputs = { "Vortex.GBuffer", "Vortex.EnvironmentFrameBindings" },
      .outputs = { "Vortex.SceneColor" },
      .missing_inputs = {},
    });

  // Stage 14: reserved - EnvironmentLightingService volumetrics

  // Stage 15: Sky / atmosphere / fog
  if (post_process_ && ctx.current_view.frame_exposure
    && base_pass_wrote_scene_color && !geometry_view_only
    && !rendered_debug_visualization) {
    auto& source = scene_textures.GetSceneColor();
    const auto source_srv = RegisterSceneTextureView(
      source, MakeSrvDesc(source, source.GetDescriptor().format));
    std::ignore = post_process_->CapturePreEnvironmentRange(
      ctx, recorder, source, source_srv);
  }
  if (environment_ != nullptr && wants_environment && !geometry_view_only
    && !IsNonIblDebugMode(ctx.shader_debug_mode)) {
    environment_->RenderSkyAndFog(ctx, recorder, scene_textures);
    const auto& stage14_state = environment_->GetLastStage14State();
    environment_lighting_state_.stage14_requested = stage14_state.requested;
    environment_lighting_state_.stage14_local_fog_requested
      = stage14_state.local_fog_requested;
    environment_lighting_state_.stage14_local_fog_executed
      = stage14_state.local_fog_executed;
    environment_lighting_state_.stage14_local_fog_hzb_consumed
      = stage14_state.local_fog_hzb_consumed;
    environment_lighting_state_.stage14_local_fog_hzb_unavailable
      = stage14_state.local_fog_hzb_unavailable;
    environment_lighting_state_.stage14_local_fog_buffer_ready
      = stage14_state.local_fog_buffer_ready;
    environment_lighting_state_.stage14_local_fog_skipped
      = stage14_state.local_fog_skipped;
    environment_lighting_state_.stage14_local_fog_instance_count
      = stage14_state.local_fog_instance_count;
    environment_lighting_state_.stage14_local_fog_dispatch_count_x
      = stage14_state.local_fog_dispatch_count_x;
    environment_lighting_state_.stage14_local_fog_dispatch_count_y
      = stage14_state.local_fog_dispatch_count_y;
    environment_lighting_state_.stage14_local_fog_dispatch_count_z
      = stage14_state.local_fog_dispatch_count_z;
    environment_lighting_state_.stage14_volumetric_fog_requested
      = stage14_state.volumetric_fog_requested;
    environment_lighting_state_.stage14_volumetric_fog_executed
      = stage14_state.volumetric_fog_executed;
    environment_lighting_state_.stage14_integrated_light_scattering_valid
      = stage14_state.integrated_light_scattering_valid;
    environment_lighting_state_.stage14_integrated_light_scattering_srv
      = stage14_state.integrated_light_scattering_srv;
    environment_lighting_state_.stage14_volumetric_fog_grid_width
      = stage14_state.volumetric_fog_grid_width;
    environment_lighting_state_.stage14_volumetric_fog_grid_height
      = stage14_state.volumetric_fog_grid_height;
    environment_lighting_state_.stage14_volumetric_fog_grid_depth
      = stage14_state.volumetric_fog_grid_depth;
    environment_lighting_state_.stage14_volumetric_fog_dispatch_count_x
      = stage14_state.volumetric_fog_dispatch_count_x;
    environment_lighting_state_.stage14_volumetric_fog_dispatch_count_y
      = stage14_state.volumetric_fog_dispatch_count_y;
    environment_lighting_state_.stage14_volumetric_fog_dispatch_count_z
      = stage14_state.volumetric_fog_dispatch_count_z;
    environment_lighting_state_
      .stage14_volumetric_fog_height_fog_media_requested
      = stage14_state.volumetric_fog_height_fog_media_requested;
    environment_lighting_state_.stage14_volumetric_fog_height_fog_media_executed
      = stage14_state.volumetric_fog_height_fog_media_executed;
    environment_lighting_state_
      .stage14_volumetric_fog_sky_light_injection_requested
      = stage14_state.volumetric_fog_sky_light_injection_requested;
    environment_lighting_state_
      .stage14_volumetric_fog_sky_light_injection_executed
      = stage14_state.volumetric_fog_sky_light_injection_executed;
    environment_lighting_state_
      .stage14_volumetric_fog_temporal_history_requested
      = stage14_state.volumetric_fog_temporal_history_requested;
    environment_lighting_state_
      .stage14_volumetric_fog_temporal_history_reprojection_executed
      = stage14_state.volumetric_fog_temporal_history_reprojection_executed;
    environment_lighting_state_.stage14_volumetric_fog_temporal_history_reset
      = stage14_state.volumetric_fog_temporal_history_reset;
    environment_lighting_state_
      .stage14_volumetric_fog_local_fog_injection_requested
      = stage14_state.volumetric_fog_local_fog_injection_requested;
    environment_lighting_state_
      .stage14_volumetric_fog_local_fog_injection_executed
      = stage14_state.volumetric_fog_local_fog_injection_executed;
    environment_lighting_state_.stage14_volumetric_fog_local_fog_instance_count
      = stage14_state.volumetric_fog_local_fog_instance_count;
    const auto& stage15_state = environment_->GetLastStage15State();
    environment_lighting_state_.owned_by_environment_service = true;
    environment_lighting_state_.stage15_requested = stage15_state.requested;
    environment_lighting_state_.sky_requested = stage15_state.sky_requested;
    environment_lighting_state_.sky_executed = stage15_state.sky_executed;
    environment_lighting_state_.sky_draw_count = stage15_state.sky_draw_count;
    environment_lighting_state_.atmosphere_requested
      = stage15_state.atmosphere_requested;
    environment_lighting_state_.atmosphere_executed
      = stage15_state.atmosphere_executed;
    environment_lighting_state_.atmosphere_draw_count
      = stage15_state.atmosphere_draw_count;
    environment_lighting_state_.fog_requested = stage15_state.fog_requested;
    environment_lighting_state_.fog_executed = stage15_state.fog_executed;
    environment_lighting_state_.fog_draw_count = stage15_state.fog_draw_count;
    environment_lighting_state_.total_draw_count
      = stage15_state.total_draw_count;
    RecordDiagnosticsPass(renderer_,
      DiagnosticsPassRecord {
        .name = "Vortex.Stage14.VolumetricAndLocalFog",
        .kind = DiagnosticsPassKind::kCompute,
        .executed = stage14_state.local_fog_executed
          || stage14_state.volumetric_fog_executed,
        .inputs = { "Vortex.ScreenHzb", "Vortex.EnvironmentFrameBindings",
          "Vortex.ShadowFrameBindings", },
        .outputs = { "Vortex.Environment.IntegratedLightScattering" },
        .missing_inputs = {},
      });
    RecordDiagnosticsProduct(renderer_,
      DiagnosticsProductRecord {
        .name = "Vortex.Environment.IntegratedLightScattering",
        .producer_pass = "Vortex.Stage14.VolumetricAndLocalFog",
        .resource_name = {},
        .descriptor = ShaderVisibleDescriptor(
          stage14_state.integrated_light_scattering_srv),
        .published = stage14_state.integrated_light_scattering_srv
          != kInvalidShaderVisibleIndex,
        .valid = stage14_state.integrated_light_scattering_valid,
      });
    RecordDiagnosticsPass(renderer_,
      DiagnosticsPassRecord {
        .name = "Vortex.Stage15.SkyAtmosphereFog",
        .kind = DiagnosticsPassKind::kGraphics,
        .executed = stage15_state.total_draw_count > 0U,
        .inputs = { "Vortex.SceneColor",
          "Vortex.Environment.IntegratedLightScattering", },
        .outputs = { "Vortex.SceneColor" },
        .missing_inputs = {},
      });
  }

  // Stage 16: reserved - WaterService

  // Stage 17: reserved - post-opaque extensions

  // Stage 18: Translucency
  auto translucency_result = TranslucencyExecutionResult {};
  if (translucency_ != nullptr && wants_translucency && !geometry_view_only
    && !IsNonIblDebugMode(ctx.shader_debug_mode)) {
    translucency_result = translucency_->Execute(ctx, recorder, scene_textures);
  }
  RecordDiagnosticsPass(renderer_,
    DiagnosticsPassRecord {
      .name = "Vortex.Stage18.Translucency",
      .kind = DiagnosticsPassKind::kGraphics,
      .executed = translucency_result.executed,
      .inputs = { "Vortex.PreparedSceneFrame", "Vortex.SceneColor",
        "Vortex.SceneDepth", "Vortex.LightingFrameBindings",
        "Vortex.ShadowFrameBindings", "Vortex.EnvironmentFrameBindings", },
      .outputs = wants_translucency
        ? std::initializer_list<std::string> { "Vortex.SceneColor" }
        : std::initializer_list<std::string> {},
      .missing_inputs = TranslucencyMissingInputs(
        translucency_result, translucency_ != nullptr),
    });
  RecordDiagnosticsProduct(renderer_,
    DiagnosticsProductRecord {
      .name = "Vortex.TranslucencyDrawCommands",
      .producer_pass = "Vortex.Stage18.Translucency",
      .resource_name = {},
      .descriptor = TranslucencyDrawDescriptor(translucency_result),
      .published = translucency_result.draw_count > 0U,
      .valid = !translucency_result.requested || translucency_result.executed
        || translucency_result.skip_reason == TranslucencySkipReason::kNoDraws,
    });

  // Stage 19: reserved - DistortionModule

  const auto draw_wireframe_overlay
    = [&](const graphics::Framebuffer* target) -> void {
    if (base_pass_ == nullptr || !wants_scene_lighting || geometry_view_only
      || ctx.render_mode != RenderMode::kOverlayWireframe) {
      return;
    }
    const auto overlay_draws = base_pass_->ExecuteWireframeOverlay(
      ctx, recorder, scene_textures, target);
    RecordDiagnosticsPass(renderer_,
      DiagnosticsPassRecord {
        .name = "Vortex.Stage20.WireframeOverlay",
        .kind = DiagnosticsPassKind::kGraphics,
        .executed = overlay_draws > 0U,
        .inputs = { "Vortex.SceneColor", "Vortex.SceneDepth",
          "Vortex.PreparedSceneFrame", },
        .outputs = { "Vortex.SceneColor" },
        .missing_inputs = {},
      });
  };

  if (!post_process_) {
    draw_wireframe_overlay(nullptr);
  }

  // Maintain late scene-texture publication before the output handoff stages.
  if (wants_scene_texture_publication) {
    PublishCustomDepthProducts();
  }

  // Meter the FP32 accumulation before any resolved-color narrowing. Stage 22
  // consumes this exact result instead of metering the resolved texture again.
  auto prepared_exposure
    = std::optional<PostProcessService::PreparedExposure> {};
  auto precision_products
    = std::vector<postprocess::ExposurePass::HdrProduct> {};
  if (post_process_ != nullptr && wants_scene_lighting) {
    post_process_->SetResolvedConfig(
      ResolveAuthoredPostProcessConfig(ctx, *post_process_));
    auto* accumulated = scene_textures.GetSceneColorResource().get();
    CHECK_NOTNULL_F(accumulated);
    const auto accumulated_srv = RegisterSceneTextureView(*accumulated,
      MakeSrvDesc(*accumulated, accumulated->GetDescriptor().format));
    if (!ctx.current_view.hdr_fp32_only) {
      precision_products = CollectExposureProducts(
        ctx, *accumulated, accumulated_srv, environment_.get());
    }
    auto layout = ExposureProductLayout {};
    CHECK_LE_F(precision_products.size(), layout.products.size());
    auto expected_products = std::uint32_t { 0U };
    for (std::size_t i = 0; i < precision_products.size(); ++i) {
      const auto& product = precision_products.at(i);
      const auto desc = product.texture ? product.texture->GetDescriptor()
                                        : graphics::TextureDesc {};
      layout.products.at(i) = {
        product.id,
        desc.width,
        desc.height,
        desc.depth,
        (product.coverage ? 1U : 0U) | (product.transmittance ? 2U : 0U),
        std::bit_cast<std::uint32_t>(product.consumer_rgb_gain),
      };
      expected_products |= 1U << (product.id - 1U);
    }
    const auto handle = ctx.current_view.view_state_handle;
    if (!ctx.current_view.hdr_fp32_only
      && handle != CompositionView::kInvalidViewStateHandle) {
      auto& retained = exposure_product_layouts_[handle];
      if (retained.revision == 0U || retained.products != layout.products) {
        CHECK_NE_F(
          retained.revision, (std::numeric_limits<std::uint64_t>::max)());
        layout.revision = retained.revision + 1U;
        retained = layout;
      }
      layout = retained;
      // A producer configuration changed or failed after pre-scene selection.
      // Invalidate admission without changing the already-pinned frame domain.
      std::ignore = post_process_->SelectPrecisionCandidate(ctx,
        {
          .product_layout_revision = layout.revision,
          .expected_products = expected_products,
        });
    }
    prepared_exposure = post_process_->PrepareSceneExposure(
      ctx.current_view.view_id, ctx, recorder,
      {
        .scene_signal = accumulated,
        .post_target = {},
        .scene_signal_srv = accumulated_srv,
        .checked_resolution = {},
        .require_scene_range = true,
      });
    if (!prepared_exposure) {
      LogViewRejection(
        ctx.current_view.view_id, "scene exposure could not be prepared");
      return false;
    }
  }

  // Certify current/candidate consumer error before checked narrowing.
  if (prepared_exposure && !precision_products.empty()) {
    auto* depth = scene_textures.GetSceneDepthResource().get();
    const auto depth_srv = RegisterSceneTextureView(*depth,
      MakeSrvDesc(
        *depth, ResolveDepthSrvFormat(depth->GetDescriptor().format)));
    const auto local_instances
      = environment_ && environment_->GetLastStage15State().local_fog_executed
      ? environment_->GetLastStage14State().local_fog_instance_count
      : 0U;
    std::ignore = post_process_->PrepareScenePrecision(ctx, recorder,
      *prepared_exposure, precision_products,
      postprocess::ExposurePass::SceneComposition {
        .opaque_depth = depth,
        .opaque_depth_srv = depth_srv,
        .translucent_triangles = translucency_result.triangle_count,
        .local_fog_instances = local_instances,
        .reverse_z = IsReverseZ(ctx),
      });
  }

  // Stage 21: Resolve scene color
  if (wants_resolve) {
    ResolveSceneColor(
      ctx, recorder, prepared_exposure ? &*prepared_exposure : nullptr);
  }
  if (prepared_exposure && !precision_products.empty()) {
    std::ignore = post_process_->FinalizeScenePrecision(
      ctx, recorder, *prepared_exposure);
  }
  RecordDiagnosticsPass(renderer_,
    DiagnosticsPassRecord {
      .name = "Vortex.Stage21.ResolveSceneColor",
      .kind = DiagnosticsPassKind::kGraphics,
      .executed = scene_texture_extracts_.resolved_scene_color.valid,
      .inputs = { "Vortex.SceneColor" },
      .outputs = wants_resolve
        ? std::initializer_list<std::string> { "Vortex.ResolvedSceneColor" }
        : std::initializer_list<std::string> {},
      .missing_inputs
      = wants_resolve && !scene_texture_extracts_.resolved_scene_color.valid
        ? std::initializer_list<std::string> { "Vortex.SceneColor" }
        : std::initializer_list<std::string> {},
    });
  if (scene_texture_extracts_.resolved_scene_color.valid
    && scene_texture_extracts_.resolved_scene_color.texture != nullptr) {
    RecordDiagnosticsProduct(renderer_,
      DiagnosticsProductRecord {
        .name = "Vortex.ResolvedSceneColor",
        .producer_pass = "Vortex.Stage21.ResolveSceneColor",
        .resource_name = std::string {
          scene_texture_extracts_.resolved_scene_color.texture->GetName(),
        },
        .descriptor = {},
        .published = true,
        .valid = true,
      });
  }

  // Stage 22: Post processing
  if (post_process_ != nullptr && wants_scene_lighting) {
    const auto post_target = ResolveViewOutputTarget(ctx);

    auto* scene_signal = scene_textures.GetSceneColorResource().get();
    auto scene_signal_kind = std::string_view { "scene_color" };
    if (scene_texture_extracts_.resolved_scene_color.valid
      && scene_texture_extracts_.resolved_scene_color.texture != nullptr) {
      scene_signal = scene_texture_extracts_.resolved_scene_color.texture;
      scene_signal_kind = "resolved_scene_color";
    }
    CHECK_NOTNULL_F(scene_signal,
      "SceneRenderer Stage 22 requires a valid SceneColor source texture");
    const auto scene_signal_srv = RegisterSceneTextureView(*scene_signal,
      MakeSrvDesc(*scene_signal, scene_signal->GetDescriptor().format));

    auto* scene_depth = scene_textures.GetSceneDepthResource().get();
    if (scene_texture_extracts_.resolved_scene_depth.valid
      && scene_texture_extracts_.resolved_scene_depth.texture != nullptr) {
      scene_depth = scene_texture_extracts_.resolved_scene_depth.texture;
    }
    CHECK_NOTNULL_F(scene_depth,
      "SceneRenderer Stage 22 requires a valid SceneDepth source texture");
    const auto scene_depth_srv = RegisterSceneTextureView(*scene_depth,
      MakeSrvDesc(*scene_depth, scene_depth->GetDescriptor().format));
    CHECK_NOTNULL_F(post_target.get(),
      "SceneRenderer Stage 22 requires a SceneRenderer-supplied post target");

    auto post_process_inputs = PostProcessService::Inputs {
      .scene_signal = scene_signal,
      .scene_depth = scene_depth,
      .scene_velocity = ResolveVelocitySourceTexture(),
      .post_target = post_target,
      .scene_signal_srv = scene_signal_srv,
      .scene_depth_srv = scene_depth_srv,
      .scene_velocity_srv
      = ShaderVisibleIndex { scene_texture_bindings_.velocity_srv },
      .scene_fallback = scene_texture_extracts_.resolved_scene_color.fallback,
      .scene_fallback_srv
      = scene_texture_extracts_.resolved_scene_color.fallback
        ? ShaderVisibleIndex { scene_texture_bindings_.scene_color_srv }
        : kInvalidShaderVisibleIndex,
      .checked_resolution
      = scene_texture_extracts_.resolved_scene_color.fallback
        ? ctx.current_view.frame_exposure
        : nullptr,
    };
    if (!post_process_->Record(ctx.current_view.view_id, ctx, recorder,
          post_process_inputs, &*prepared_exposure)) {
      LogViewRejection(
        ctx.current_view.view_id, "post-processing could not be recorded");
      return false;
    }
    const auto post_process_slot
      = post_process_->ResolveBindingSlot(ctx.current_view.view_id);
    published_view_post_processed_ = post_process_slot.IsValid();
    RecordDiagnosticsPass(renderer_,
      DiagnosticsPassRecord {
        .name = "Vortex.Stage22.PostProcess",
        .kind = DiagnosticsPassKind::kGraphics,
        .executed = published_view_post_processed_,
        .inputs = { std::string { "Vortex." } + std::string(scene_signal_kind),
          "Vortex.SceneDepth", },
        .outputs = { "Vortex.PostProcessFrameBindings" },
        .missing_inputs = {},
      });
    RecordDiagnosticsViewProduct(renderer_, "Vortex.PostProcessFrameBindings",
      "Vortex.Stage22.PostProcess", post_process_slot);
    if (!renderer_.RefreshCurrentViewFrameBindings(ctx, *this)) {
      return false;
    }
  }

  if (post_process_) {
    draw_wireframe_overlay(ResolveViewOutputTarget(ctx).get());
  }

  // Stage 20: Ground grid
  if (ground_grid_pass_ != nullptr && wants_scene_lighting
    && !geometry_view_only) {
    const auto grid = ground_grid_pass_->Record(
      ctx, recorder, scene_textures, ResolveViewOutputTarget(ctx));
    if (grid.settling) {
      view_render_status_[ctx.current_view.view_id].settling = true;
    }
    RecordDiagnosticsPass(renderer_,
      DiagnosticsPassRecord {
        .name = "Vortex.Stage20.GroundGrid",
        .kind = DiagnosticsPassKind::kGraphics,
        .executed = true,
        .inputs = { "Vortex.SceneColor" },
        .outputs = { "Vortex.SceneColor" },
        .missing_inputs = {},
      });
  }

  // Stage 20: Editor aids, display-referred over the post-processed output in
  // every view mode: the selection outline, the editor overlay, then any
  // pending pick.
  if (selection_outline_pass_ != nullptr && wants_scene_lighting) {
    if (const auto outline
      = renderer_.FindPublishedRuntimeViewOutline(ctx.current_view.view_id);
      outline != nullptr && !outline->IsEmpty()) {
      auto inputs = SelectionOutlinePass::Inputs {
        .target = ResolveViewOutputTarget(ctx),
        .scene_depth = {},
        .scene_depth_srv = kInvalidShaderVisibleIndex,
      };
      // Wireframe views have no complete depth: nothing counts as hidden.
      if (!geometry_view_only) {
        auto* depth = scene_textures.GetSceneDepthResource().get();
        inputs.scene_depth = observer_ptr<const graphics::Texture> { depth };
        inputs.scene_depth_srv = RegisterSceneTextureView(*depth,
          MakeSrvDesc(
            *depth, ResolveDepthSrvFormat(depth->GetDescriptor().format)));
      }
      const auto outlined_draws
        = selection_outline_pass_->Record(ctx, recorder, *outline, inputs);
      RecordDiagnosticsPass(renderer_,
        DiagnosticsPassRecord {
          .name = "Vortex.Stage20.SelectionOutline",
          .kind = DiagnosticsPassKind::kGraphics,
          .executed = outlined_draws > 0U,
          .inputs = { "Vortex.PreparedSceneFrame", "Vortex.SceneDepth" },
          .outputs = { "Vortex.ViewOutput" },
          .missing_inputs = {},
        });
    }
  }
  if (view_overlay_pass_ != nullptr && wants_scene_lighting) {
    if (const auto overlay
      = renderer_.FindPublishedRuntimeViewOverlay(ctx.current_view.view_id);
      overlay != nullptr && !overlay->IsEmpty()) {
      auto inputs = ViewOverlayPass::Inputs {
        .target = ResolveViewOutputTarget(ctx),
        .scene_depth = {},
        .scene_depth_srv = kInvalidShaderVisibleIndex,
      };
      // Wireframe views have no complete depth: nothing counts as hidden.
      if (!geometry_view_only) {
        auto* depth = scene_textures.GetSceneDepthResource().get();
        inputs.scene_depth = observer_ptr<const graphics::Texture> { depth };
        inputs.scene_depth_srv = RegisterSceneTextureView(*depth,
          MakeSrvDesc(
            *depth, ResolveDepthSrvFormat(depth->GetDescriptor().format)));
      }
      const auto overlay_draws
        = view_overlay_pass_->Record(ctx, recorder, *overlay, inputs);
      RecordDiagnosticsPass(renderer_,
        DiagnosticsPassRecord {
          .name = "Vortex.Stage20.ViewOverlay",
          .kind = DiagnosticsPassKind::kGraphics,
          .executed = overlay_draws > 0U,
          .inputs = { "Vortex.SceneDepth" },
          .outputs = { "Vortex.ViewOutput" },
          .missing_inputs = {},
        });
    }
  }
  // GPU debug lines go over every editor aid, before any pick reads the
  // output.
  if (gpu_debug_primitive_pass_ != nullptr) {
    if (const auto target = ResolveViewOutputTarget(ctx); target != nullptr) {
      const auto drawn
        = gpu_debug_primitive_pass_->Record(ctx, recorder, *target);
      if (drawn) {
        RecordDiagnosticsPass(renderer_,
          DiagnosticsPassRecord {
            .name = "Vortex.Stage20.GpuDebugPrimitives",
            .kind = DiagnosticsPassKind::kGraphics,
            .executed = true,
            .inputs = { "Vortex.GpuDebugLines" },
            .outputs = { "Vortex.ViewOutput" },
            .missing_inputs = {},
          });
      }
    }
  }
  if (view_pick_pass_ != nullptr) {
    if (auto pick
      = renderer_.TakePublishedRuntimeViewPick(ctx.current_view.view_id)) {
      view_pick_pass_->Record(ctx, recorder, std::move(pick));
    }
  }

  // Stage 23: Post-render cleanup / extraction
  PostRenderCleanup(ctx, recorder);
  return true;
}

void SceneRenderer::OnCompositing(RenderContext& /*ctx*/)
{
  // Phase 2 explicitly preserves the seam while Renderer retains composition
  // planning, queueing, target resolution, and presentation ownership.
}

void SceneRenderer::OnFrameEnd(const engine::FrameContext& /*frame*/)
{
  if (shadows_) {
    shadows_->CloseFramePublications();
  }
}

void SceneRenderer::PreserveRemovedExposureSource(
  std::shared_ptr<const ExposureSourceLoss> loss)
{
  if (post_process_) {
    post_process_->PreserveRemovedExposureSource(std::move(loss));
  }
}

void SceneRenderer::RemoveViewState(const ViewId view_id,
  const CompositionView::ViewStateHandle view_state_handle)
{
  view_render_status_.erase(view_id);
  reported_lighting_failures_.erase(view_id);
  if (selection_outline_pass_) {
    selection_outline_pass_->RemoveView(view_id);
  }
  if (gpu_debug_primitive_pass_) {
    gpu_debug_primitive_pass_->RemoveView(view_id);
  }
  InvalidatePublishedViewFrameBindings();
  exposure_product_layouts_.erase(view_state_handle);
  scene_color_pool_->RemoveView(view_id);
  for (auto* artifact : {
         &resolved_scene_color_artifact_,
         &resolved_scene_depth_artifact_,
         &prev_velocity_artifact_,
       }) {
    if (artifact->pool) {
      artifact->pool->RemoveView(view_id);
    }
  }
  if (environment_) {
    environment_->RemoveViewState(view_id);
  }
  if (screen_hzb_) {
    screen_hzb_->RemoveViewState(view_id);
  }
  if (occlusion_ != nullptr) {
    occlusion_->RemoveViewState(view_id);
  }
  if (post_process_ != nullptr) {
    post_process_->RemoveViewState(view_id, view_state_handle);
  }
}

void SceneRenderer::PublishDepthPrepassProducts()
{
  auto& scene_textures = ActiveSceneTextures();
  auto flags = SceneTextureSetupMode::Flag::kSceneDepth
    | SceneTextureSetupMode::Flag::kPartialDepth;
  if (scene_textures.GetVelocity() != nullptr) {
    flags = flags | SceneTextureSetupMode::Flag::kSceneVelocity;
  }
  setup_mode_.SetFlags(flags);
  RefreshSceneTextureBindings();
}

auto SceneRenderer::PublishScreenHzbProducts(RenderContext& ctx) -> bool
{
  CHECK_F(ctx.current_view.view_id != kInvalidViewId,
    "SceneRenderer: PublishScreenHzbProducts requires a valid current view");
  CHECK_F(ctx.frame_slot != frame::kInvalidSlot,
    "SceneRenderer: PublishScreenHzbProducts requires a valid frame slot");
  if (!renderer_.RefreshCurrentViewFrameBindings(ctx, *this)) {
    return false;
  }
  ctx.current_view.screen_hzb_frame_slot
    = published_view_frame_bindings_.screen_hzb_frame_slot;
  return true;
}

void SceneRenderer::PublishBasePassVelocity()
{
  auto& scene_textures = ActiveSceneTextures();
  // Stage 9 owns the raw attachment writes, but Stage 10 remains the first
  // truthful publication boundary for SceneColor and the active GBuffers in
  // the standard SceneTextureBindings route.
  if (scene_textures.GetVelocity() != nullptr) {
    setup_mode_.Set(SceneTextureSetupMode::Flag::kSceneVelocity);
    RefreshSceneTextureBindings();
  }
  CHECK_F(scene_texture_bindings_.scene_color_srv == kInvalidShaderVisibleIndex
      && scene_texture_bindings_.scene_color_uav == kInvalidShaderVisibleIndex
      && !HasAnyPublishedGBufferBinding(scene_texture_bindings_),
    "SceneRenderer: Stage 9 must not publish SceneColor or GBuffer bindings "
    "before the Stage 10 rebuild boundary");
}

auto SceneRenderer::PublishDeferredBasePassSceneTextures(RenderContext& ctx)
  -> bool
{
  auto& scene_textures = ActiveSceneTextures();
  // SceneRenderer is the sole owner of the deferred base-pass scene-texture
  // publication seam. RebuildWithGBuffers() is only the family-local
  // readiness helper; this method performs promotion, binding refresh, and
  // current-view routing republish.
  CHECK_F(ctx.current_view.view_id != kInvalidViewId,
    "SceneRenderer: PublishDeferredBasePassSceneTextures requires a valid "
    "current view");
  CHECK_F(ctx.current_view.resolved_view != nullptr,
    "SceneRenderer: PublishDeferredBasePassSceneTextures requires a resolved "
    "current view");
  CHECK_F(ctx.frame_slot != frame::kInvalidSlot,
    "SceneRenderer: PublishDeferredBasePassSceneTextures requires a valid "
    "frame slot for publication");
  scene_textures.RebuildWithGBuffers();
  setup_mode_.SetFlags(SceneTextureSetupMode::Flag::kGBuffers
    | SceneTextureSetupMode::Flag::kSceneColor
    | SceneTextureSetupMode::Flag::kSceneDepth
    | SceneTextureSetupMode::Flag::kStencil);
  RefreshSceneTextureBindings();
  if (!renderer_.RefreshCurrentViewFrameBindings(ctx, *this)) {
    return false;
  }
  CHECK_F(HasPublishedGBufferBindings(scene_texture_bindings_),
    "SceneRenderer: Stage 10 must publish GBuffer bindings before deferred "
    "lighting or GBuffer debug inspection");
  return true;
}

void SceneRenderer::PublishCustomDepthProducts()
{
  auto& scene_textures = ActiveSceneTextures();
  if (scene_textures.GetCustomDepth() != nullptr) {
    setup_mode_.Set(SceneTextureSetupMode::Flag::kCustomDepth);
  }
  RefreshSceneTextureBindings();
}

void SceneRenderer::FinalizeSceneTextureExtractions()
{
  // Stage 23 is an extraction boundary only; scene-texture bindless
  // availability remains defined by the prior setup milestones.
}

auto SceneRenderer::GetSceneTextures() const -> const SceneTextures&
{
  return inspected_scene_textures_ != nullptr ? *inspected_scene_textures_
                                              : scene_textures_;
}

auto SceneRenderer::GetSceneTextures() -> SceneTextures&
{
  return inspected_scene_textures_ != nullptr ? *inspected_scene_textures_
                                              : scene_textures_;
}

auto SceneRenderer::GetSceneTextureBindings() const
  -> const SceneTextureBindings&
{
  return scene_texture_bindings_;
}

auto SceneRenderer::GetSceneTextureExtracts() const
  -> const SceneTextureExtracts&
{
  return scene_texture_extracts_;
}

auto SceneRenderer::GetResolvedSceneColorTexture() const
  -> std::shared_ptr<graphics::Texture>
{
  const auto& color = scene_texture_extracts_.resolved_scene_color;
  if (color.fallback && color.source_color) {
    return { std::make_shared<SceneTextureExtractRef>(color), color.fallback };
  }
  return resolved_scene_color_artifact_.texture;
}

auto SceneRenderer::GetDefaultShadingMode() const -> ShadingMode
{
  return default_shading_mode_;
}

auto SceneRenderer::GetEffectiveShadingMode(const RenderContext& ctx) const
  -> ShadingMode
{
  return ResolveShadingModeForCurrentView(ctx);
}

auto SceneRenderer::GetAuthoredStageOrder() -> const StageOrder&
{
  return kAuthoredStageOrder;
}

auto SceneRenderer::GetPublishedViewFrameBindings() const
  -> const ViewFrameBindings&
{
  return published_view_frame_bindings_;
}

auto SceneRenderer::GetPublishedViewFrameBindings(const ViewId view_id) const
  -> std::optional<ViewFrameBindings>
{
  if (view_id == kInvalidViewId || view_id != published_view_id_) {
    return std::nullopt;
  }
  return published_view_frame_bindings_;
}

auto SceneRenderer::GetPublishedScreenHzbBindings() const
  -> const ScreenHzbFrameBindings&
{
  return published_screen_hzb_bindings_;
}

auto SceneRenderer::GetPublishedViewFrameBindingsSlot() const
  -> ShaderVisibleIndex
{
  return published_view_frame_bindings_slot_;
}

auto SceneRenderer::GetPublishedViewId() const -> ViewId
{
  return published_view_id_;
}

auto SceneRenderer::IsPublishedViewPostProcessed() const -> bool
{
  return published_view_post_processed_;
}

auto SceneRenderer::GetLastDeferredLightingState() const
  -> const DeferredLightingState&
{
  return deferred_lighting_state_;
}

auto SceneRenderer::InspectExposureSettings(
  const CompositionView::ViewStateHandle handle) const
  -> std::optional<ExposureSettingsStatus>
{
  return post_process_ ? post_process_->InspectExposureSettings(handle)
                       : std::nullopt;
}

auto SceneRenderer::IsExposureAdapting(
  const CompositionView::ViewStateHandle handle) const -> bool
{
  return post_process_ && post_process_->IsExposureAdapting(handle);
}

auto SceneRenderer::AcquireIblCapture(const ViewId view)
  -> Result<environment::IblCaptureLease, environment::IblCaptureError>
{
  if (!environment_) {
    return Err(environment::IblCaptureError::kUnavailable);
  }
  return environment_->AcquireIblCapture(view);
}

auto SceneRenderer::GetLastEnvironmentLightingState() const
  -> const EnvironmentLightingState&
{
  return environment_lighting_state_;
}

auto SceneRenderer::InspectSkyLight(const scene::Scene& scene) const
  -> SkyLightRuntimeState
{
  return environment_ ? environment_->InspectSkyLight(scene)
                      : SkyLightRuntimeState {};
}

void SceneRenderer::PublishViewFrameBindings(const ViewId view_id,
  const ViewFrameBindings& bindings, const ShaderVisibleIndex slot)
{
  published_view_id_ = view_id;
  published_view_frame_bindings_ = bindings;
  published_view_frame_bindings_slot_ = slot;
}

void SceneRenderer::InvalidatePublishedViewFrameBindings()
{
  published_view_id_ = kInvalidViewId;
  published_view_post_processed_ = false;
  published_view_frame_bindings_ = {};
  published_screen_hzb_bindings_ = {};
  published_view_frame_bindings_slot_ = kInvalidShaderVisibleIndex;
}

void SceneRenderer::RefreshSceneTextureBindings()
{
  scene_texture_bindings_ = {};
  if (setup_mode_.GetFlags() == 0U) {
    return;
  }

  auto& scene_textures = ActiveSceneTextures();
  scene_texture_bindings_.valid_flags = setup_mode_.GetFlags();

  if (setup_mode_.IsSet(SceneTextureSetupMode::Flag::kSceneDepth)) {
    scene_texture_bindings_.scene_depth_srv
      = RegisterSceneTextureView(scene_textures.GetSceneDepth(),
        MakeSrvDesc(scene_textures.GetSceneDepth(),
          ResolveDepthSrvFormat(
            scene_textures.GetSceneDepth().GetDescriptor().format)));
  }

  if (setup_mode_.IsSet(SceneTextureSetupMode::Flag::kPartialDepth)) {
    scene_texture_bindings_.partial_depth_srv
      = RegisterSceneTextureView(scene_textures.GetPartialDepth(),
        MakeSrvDesc(scene_textures.GetPartialDepth(),
          scene_textures.GetPartialDepth().GetDescriptor().format));
  }

  if (setup_mode_.IsSet(SceneTextureSetupMode::Flag::kSceneVelocity)
    && scene_textures.GetVelocity() != nullptr) {
    scene_texture_bindings_.velocity_srv
      = RegisterSceneTextureView(*scene_textures.GetVelocity(),
        MakeSrvDesc(*scene_textures.GetVelocity(),
          scene_textures.GetVelocity()->GetDescriptor().format));
    scene_texture_bindings_.velocity_uav
      = RegisterSceneTextureView(*scene_textures.GetVelocity(),
        MakeUavDesc(*scene_textures.GetVelocity(),
          scene_textures.GetVelocity()->GetDescriptor().format));
  }

  if (setup_mode_.IsSet(SceneTextureSetupMode::Flag::kSceneColor)) {
    scene_texture_bindings_.scene_color_srv
      = RegisterSceneTextureView(scene_textures.GetSceneColor(),
        MakeSrvDesc(scene_textures.GetSceneColor(),
          scene_textures.GetSceneColor().GetDescriptor().format));
    scene_texture_bindings_.scene_color_uav
      = RegisterSceneTextureView(scene_textures.GetSceneColor(),
        MakeUavDesc(scene_textures.GetSceneColor(),
          scene_textures.GetSceneColor().GetDescriptor().format));
  }

  if (setup_mode_.IsSet(SceneTextureSetupMode::Flag::kStencil)) {
    const auto stencil_view = scene_textures.GetStencil();
    if (stencil_view.IsValid()) {
      scene_texture_bindings_.stencil_srv
        = RegisterSceneTextureView(*stencil_view.texture,
          MakeSrvDesc(*stencil_view.texture,
            ResolveStencilSrvFormat(
              stencil_view.texture->GetDescriptor().format)));
    }
  }

  if (setup_mode_.IsSet(SceneTextureSetupMode::Flag::kCustomDepth)
    && scene_textures.GetCustomDepth() != nullptr) {
    scene_texture_bindings_.custom_depth_srv
      = RegisterSceneTextureView(*scene_textures.GetCustomDepth(),
        MakeSrvDesc(*scene_textures.GetCustomDepth(),
          ResolveDepthSrvFormat(
            scene_textures.GetCustomDepth()->GetDescriptor().format)));

    const auto custom_stencil = scene_textures.GetCustomStencil();
    if (custom_stencil.IsValid()) {
      scene_texture_bindings_.custom_stencil_srv
        = RegisterSceneTextureView(*custom_stencil.texture,
          MakeSrvDesc(*custom_stencil.texture,
            ResolveStencilSrvFormat(
              custom_stencil.texture->GetDescriptor().format)));
    }
  }

  if (setup_mode_.IsSet(SceneTextureSetupMode::Flag::kGBuffers)) {
    for (std::uint32_t i = 0; i < scene_textures.GetGBufferCount(); ++i) {
      const auto gbuffer_index = static_cast<GBufferIndex>(i);
      auto& texture = scene_textures.GetGBuffer(gbuffer_index);
      scene_texture_bindings_.gbuffer_srvs.at(i) = RegisterSceneTextureView(
        texture, MakeSrvDesc(texture, texture.GetDescriptor().format));
    }
  }
}

void SceneRenderer::ResizeSceneTextureFamily(const glm::uvec2 new_extent)
{
  auto& scene_textures = ActiveSceneTextures();
  if (new_extent == scene_textures.GetExtent()) {
    return;
  }

  LOG_F(INFO, "SceneRenderer resizing scene textures from {}x{} to {}x{}",
    scene_textures.GetExtent().x, scene_textures.GetExtent().y, new_extent.x,
    new_extent.y);
  scene_textures.Resize(new_extent);
  if (&scene_textures == &scene_textures_) {
    inspected_scene_textures_ = &scene_textures_;
  }
  setup_mode_.Reset();
  scene_texture_bindings_ = {};
  ResetExtractArtifacts();
  for (auto* artifact : {
         &resolved_scene_color_artifact_,
         &resolved_scene_depth_artifact_,
         &prev_velocity_artifact_,
       }) {
    if (artifact->pool) {
      artifact->pool->Clear();
    }
  }
}

auto SceneRenderer::ActiveSceneTextures() -> SceneTextures&
{
  return active_scene_textures_ != nullptr ? *active_scene_textures_
                                           : scene_textures_;
}

auto SceneRenderer::ActiveSceneTextures() const -> const SceneTextures&
{
  return active_scene_textures_ != nullptr ? *active_scene_textures_
                                           : scene_textures_;
}

auto SceneRenderer::BuildSceneTextureLeaseKey(const RenderContext& ctx) const
  -> SceneTextureLeaseKey
{
  auto key = SceneTextureLeaseKey::FromConfig(scene_textures_.GetConfig());
  if (post_process_) {
    key.scene_color_format = Format::kRGBA32Float;
  } else if (ctx.current_view.hdr_color_format) {
    key.scene_color_format = *ctx.current_view.hdr_color_format;
  }
  if (const auto target_extent = ResolveRenderContextTargetExtent(ctx);
    target_extent.has_value()) {
    key.extent = *target_extent;
  }
  return key;
}

void SceneRenderer::ResetPerViewSceneProducts()
{
  setup_mode_.Reset();
  scene_texture_bindings_ = {};
  published_screen_hzb_bindings_ = {};
  InvalidatePublishedViewFrameBindings();
  ResetExtractArtifacts();
}

void SceneRenderer::ResetExtractArtifacts()
{
  scene_texture_extracts_.Reset();
  RetireExtractTexture(gfx_, resolved_scene_color_artifact_.texture);
  RetireExtractTexture(gfx_, resolved_scene_depth_artifact_.texture);
  RetireExtractTexture(gfx_, prev_velocity_artifact_.texture);
}

auto SceneRenderer::EnsureArtifactTexture(RenderContext& ctx,
  ExtractArtifact& artifact, std::string_view debug_name,
  const graphics::Texture& source, const std::optional<Format> format)
  -> graphics::Texture*
{
  const auto& source_desc = source.GetDescriptor();
  const auto requires_reallocation = [&] -> bool {
    if (artifact.texture == nullptr) {
      return true;
    }
    const auto& current_desc = artifact.texture->GetDescriptor();
    return current_desc.width != source_desc.width
      || current_desc.height != source_desc.height
      || current_desc.format != format.value_or(source_desc.format)
      || current_desc.sample_count != source_desc.sample_count;
  }();

  if (requires_reallocation) {
    auto artifact_desc = source_desc;
    artifact_desc.debug_name = std::string(debug_name);
    artifact_desc.is_render_target = false;
    artifact_desc.format = format.value_or(source_desc.format);
    artifact_desc.is_uav = format.has_value();
    artifact_desc.use_clear_value = false;
    artifact_desc.clear_value = {};
    artifact_desc.initial_state = graphics::ResourceStates::kCommon;
    RetireExtractTexture(gfx_, artifact.texture);
    if (!artifact.pool) {
      artifact.pool = std::make_unique<internal::RetainedTexturePool>(
        renderer_.GetGraphics());
    }
    artifact.pool->OnFrameStart(ctx.frame_sequence);
    const bool recyclable = ctx.current_view.view_state_handle
      != CompositionView::kInvalidViewStateHandle;
    artifact.texture = artifact.pool->Acquire(
      ctx.current_view.view_id, artifact_desc, recyclable);
  }

  return artifact.texture.get();
}

auto SceneRenderer::ResolveVelocitySourceTexture() const
  -> const graphics::Texture*
{
  return ActiveSceneTextures().GetVelocity();
}

auto SceneRenderer::RegisterSceneTextureView(graphics::Texture& texture,
  const graphics::TextureViewDescription& desc) -> ShaderVisibleIndex
{
  auto& registry = gfx_.GetResourceRegistry();
  if (const auto existing_index
    = registry.FindShaderVisibleIndex(texture, desc);
    existing_index.has_value()) {
    return *existing_index;
  }

  auto& allocator = gfx_.GetDescriptorAllocator();
  auto handle = allocator.AllocateRaw(desc.view_type, desc.visibility);
  CHECK_F(handle.IsValid(),
    "SceneRenderer: failed to allocate a {} descriptor for '{}'",
    graphics::to_string(desc.view_type), texture.GetName());

  const auto view = registry.RegisterView(texture, std::move(handle), desc);
  CHECK_F(view->IsValid(),
    "SceneRenderer: failed to register a {} descriptor for '{}'",
    graphics::to_string(desc.view_type), texture.GetName());

  const auto index = registry.FindShaderVisibleIndex(texture, desc);
  CHECK_F(index.has_value(),
    "SceneRenderer: {} descriptor registration for '{}' did not yield a "
    "shader-visible index",
    graphics::to_string(desc.view_type), texture.GetName());
  return *index;
}

auto SceneRenderer::ResolveShadingModeForCurrentView(
  const RenderContext& ctx) const -> ShadingMode
{
  if (const auto* view = ctx.GetCurrentCompositionView();
    view != nullptr && view->GetShadingMode().has_value()) {
    return view->GetShadingMode().value();
  }
  if (ctx.current_view.shading_mode_override.has_value()) {
    return ctx.current_view.shading_mode_override.value();
  }
  return default_shading_mode_;
}

auto SceneRenderer::RenderDebugVisualization(RenderContext& ctx,
  graphics::CommandRecorder& recorder, const SceneTextures& scene_textures)
  -> bool
{
  const auto mode = ctx.shader_debug_mode;
  if (!IsDeferredDebugVisualizationMode(mode)) {
    return false;
  }
  if (ResolveShadingModeForCurrentView(ctx) != ShadingMode::kDeferred) {
    return false;
  }
  if (!ctx.view_constants.IsValid()) {
    return false;
  }
  if (published_view_id_ == kInvalidViewId
    || published_view_id_ != ctx.current_view.view_id) {
    return false;
  }
  if (published_view_frame_bindings_slot_ == kInvalidShaderVisibleIndex) {
    return false;
  }

  const auto requires_gbuffer = mode == ShaderDebugMode::kBaseColor
    || mode == ShaderDebugMode::kWorldNormals
    || mode == ShaderDebugMode::kRoughness
    || mode == ShaderDebugMode::kMetalness
    || mode == ShaderDebugMode::kDirectionalShadowMask
    || mode == ShaderDebugMode::kMaskedAlphaCoverage;
  const auto requires_scene_depth = mode == ShaderDebugMode::kSceneDepthRaw
    || mode == ShaderDebugMode::kSceneDepthLinear
    || mode == ShaderDebugMode::kDirectionalShadowMask;

  if (requires_gbuffer
    && !HasPublishedGBufferBindings(scene_texture_bindings_)) {
    return false;
  }
  if (requires_scene_depth
    && scene_texture_bindings_.scene_depth_srv == kInvalidShaderVisibleIndex) {
    return false;
  }

  if (NeedsDebugVisualizationFramebufferRebuild(
        debug_visualization_framebuffer_, scene_textures)) {
    debug_visualization_framebuffer_ = gfx_.CreateFramebuffer(
      BuildDebugVisualizationFramebuffer(scene_textures));
  }

  graphics::GpuEventScope debug_scope(recorder,
    gpu_work::kDebugVisualizationLabel,
    profiling::ProfileGranularity::kTelemetry,
    profiling::ProfileCategory::kPass,
    profiling::Vars(
      profiling::Var("mode", GetDeferredDebugVisualizationName(mode))));

  RequireKnownPersistentState(recorder, scene_textures.GetSceneColor());
  if (requires_scene_depth) {
    RequireKnownPersistentState(recorder, scene_textures.GetSceneDepth());
  }
  if (requires_gbuffer) {
    RequireKnownPersistentState(recorder, scene_textures.GetGBufferNormal());
    RequireKnownPersistentState(recorder, scene_textures.GetGBufferMaterial());
    RequireKnownPersistentState(recorder, scene_textures.GetGBufferBaseColor());
    RequireKnownPersistentState(
      recorder, scene_textures.GetGBufferCustomData());
  }

  recorder.RequireResourceState(
    scene_textures.GetSceneColor(), graphics::ResourceStates::kRenderTarget);
  if (requires_scene_depth) {
    recorder.RequireResourceState(
      scene_textures.GetSceneDepth(), graphics::ResourceStates::kDepthRead);
  }
  if (requires_gbuffer) {
    recorder.RequireResourceState(scene_textures.GetGBufferNormal(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(scene_textures.GetGBufferMaterial(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(scene_textures.GetGBufferBaseColor(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(scene_textures.GetGBufferCustomData(),
      graphics::ResourceStates::kShaderResource);
  }
  recorder.FlushBarriers();
  recorder.BindFrameBuffer(*debug_visualization_framebuffer_);
  SetViewportAndScissor(recorder, ctx, scene_textures);
  recorder.SetPipelineState(
    BuildDebugVisualizationPipelineDesc(scene_textures, mode));
  recorder.SetGraphicsRootConstantBufferView(
    static_cast<std::uint32_t>(bindless_d3d12::RootParam::kViewConstants),
    ctx.view_constants.GpuAddress());
  recorder.Draw(3U, 1U, 0U, 0U);

  recorder.RequireResourceState(
    scene_textures.GetSceneColor(), graphics::ResourceStates::kRenderTarget);
  if (requires_scene_depth) {
    recorder.RequireResourceState(
      scene_textures.GetSceneDepth(), graphics::ResourceStates::kDepthRead);
  }
  if (requires_gbuffer) {
    recorder.RequireResourceState(scene_textures.GetGBufferNormal(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(scene_textures.GetGBufferMaterial(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(scene_textures.GetGBufferBaseColor(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(scene_textures.GetGBufferCustomData(),
      graphics::ResourceStates::kShaderResource);
  }

  return true;
}

auto SceneRenderer::RenderDeferredLighting(RenderContext& ctx,
  graphics::CommandRecorder& recorder, const SceneTextures& scene_textures)
  -> bool
{
  deferred_lighting_state_ = {};
  deferred_lighting_state_.published_view_id = published_view_id_;
  deferred_lighting_state_.published_view_frame_bindings_slot
    = published_view_frame_bindings_slot_;
  deferred_lighting_state_.published_scene_texture_frame_slot
    = published_view_frame_bindings_.scene_texture_frame_slot;
  deferred_lighting_state_.published_lighting_frame_slot
    = published_view_frame_bindings_.lighting_frame_slot;
  deferred_lighting_state_.published_shadow_frame_slot
    = published_view_frame_bindings_.shadow_frame_slot;

  if (!renderer_.HasCapability(RendererCapabilityFamily::kDeferredShading)
    || !renderer_.HasCapability(RendererCapabilityFamily::kLightingData)) {
    return true;
  }
  if (ResolveShadingModeForCurrentView(ctx) != ShadingMode::kDeferred) {
    return true;
  }
  if (!ctx.view_constants.IsValid()) {
    return true;
  }
  if (published_view_id_ == kInvalidViewId
    || published_view_id_ != ctx.current_view.view_id) {
    return true;
  }
  if (published_view_frame_bindings_slot_ == kInvalidShaderVisibleIndex) {
    return true;
  }
  if (!HasPublishedDeferredLightingInputs(scene_texture_bindings_)) {
    return true;
  }

  deferred_lighting_state_.consumed_published_scene_textures = true;
  deferred_lighting_state_.consumed_scene_depth_srv
    = scene_texture_bindings_.scene_depth_srv;
  deferred_lighting_state_.consumed_scene_color_uav
    = scene_texture_bindings_.scene_color_uav;
  std::copy_n(scene_texture_bindings_.gbuffer_srvs.begin(),
    deferred_lighting_state_.consumed_gbuffer_srvs.size(),
    deferred_lighting_state_.consumed_gbuffer_srvs.begin());

  if (lighting_ == nullptr) {
    return true;
  }
  auto shadow_inputs = DeferredShadowInputs {};
  if (shadows_ != nullptr) {
    const auto view_id = ctx.current_view.view_id;
    shadow_inputs = DeferredShadowInputs {
      .data = shadows_->InspectShadowData(view_id),
      .directional_surfaces
      = shadows_->InspectDirectionalShadowSurfaces(view_id),
      .spot_surfaces = shadows_->InspectSpotShadowSurfaces(view_id),
      .point_surfaces = shadows_->InspectPointShadowSurfaces(view_id),
    };
  }
  if (!lighting_->RenderDeferredLighting(
        ctx, recorder, scene_textures, frame_light_selection_, shadow_inputs)) {
    return false;
  }
  const auto& lighting_state = lighting_->GetLastDeferredLightingState();
  deferred_lighting_state_.owned_by_lighting_service = true;
  deferred_lighting_state_.used_service_owned_local_light_geometry
    = lighting_state.used_service_owned_geometry;
  deferred_lighting_state_.directional_light_count
    = lighting_state.directional_draw_count != 0U
    ? static_cast<std::uint32_t>(
        frame_light_selection_.directional_lights.size())
    : 0U;
  deferred_lighting_state_.point_light_count = lighting_state.point_light_count;
  deferred_lighting_state_.spot_light_count = lighting_state.spot_light_count;
  deferred_lighting_state_.local_light_count = lighting_state.local_light_count;
  deferred_lighting_state_.outside_volume_local_light_count
    = lighting_state.outside_volume_local_light_count;
  deferred_lighting_state_.camera_inside_local_light_count
    = lighting_state.camera_inside_local_light_count;
  deferred_lighting_state_.direct_local_light_pass_count
    = lighting_state.local_light_draw_count;
  deferred_lighting_state_.non_perspective_local_light_count
    = lighting_state.non_perspective_local_light_count;
  deferred_lighting_state_.used_outside_volume_local_lights
    = lighting_state.used_outside_volume_local_lights;
  deferred_lighting_state_.used_camera_inside_local_lights
    = lighting_state.used_camera_inside_local_lights;
  deferred_lighting_state_.used_non_perspective_local_lights
    = lighting_state.used_non_perspective_local_lights;
  deferred_lighting_state_.accumulated_into_scene_color
    = lighting_state.accumulated_into_scene_color;
  deferred_lighting_state_.consumed_directional_shadow_product
    = lighting_state.consumed_directional_shadow_product;
  deferred_lighting_state_.directional_shadow_vsm_active
    = lighting_state.directional_shadow_vsm_active;
  deferred_lighting_state_.directional_shadow_cascade_count
    = lighting_state.directional_shadow_cascade_count;
  deferred_lighting_state_.directional_shadow_surface_srvs
    = lighting_state.directional_shadow_surface_srvs;
  deferred_lighting_state_.consumed_spot_shadow_product
    = lighting_state.consumed_spot_shadow_product;
  deferred_lighting_state_.spot_shadow_count = lighting_state.spot_shadow_count;
  deferred_lighting_state_.spot_shadow_surface_srv
    = lighting_state.spot_shadow_surface_srv;
  deferred_lighting_state_.consumed_point_shadow_product
    = lighting_state.consumed_point_shadow_product;
  deferred_lighting_state_.point_shadow_count
    = lighting_state.point_shadow_count;
  deferred_lighting_state_.point_shadow_surface_srv
    = lighting_state.point_shadow_surface_srv;
  return true;
}

} // namespace oxygen::vortex
