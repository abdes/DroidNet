//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <shared_mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <glm/ext/vector_uint2.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/Scissors.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Data/Schema/Generated.Units.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Graphics/Common/AllocationBudget.h>
#include <Oxygen/Graphics/Common/AllocationBudgetTag.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Surface.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/Color.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Profiling/GpuEventScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/SceneSync/RuntimeMotionProducerModule.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsService.h>
#include <Oxygen/Vortex/Diagnostics/Internal/GpuWorkStageTable.h>
#include <Oxygen/Vortex/Diagnostics/ShaderDebugModeRegistry.h>
#include <Oxygen/Vortex/Environment/Types/IblCaptureLease.h>
#include <Oxygen/Vortex/Internal/CompositingPass.h>
#include <Oxygen/Vortex/Internal/DeformationHistoryCache.h>
#include <Oxygen/Vortex/Internal/GpuTimelineProfiler.h>
#include <Oxygen/Vortex/Internal/PerViewStructuredPublisher.h>
#include <Oxygen/Vortex/Internal/PreviousViewHistoryCache.h>
#include <Oxygen/Vortex/Internal/RenderContextMaterializer.h>
#include <Oxygen/Vortex/Internal/RenderContextPool.h>
#include <Oxygen/Vortex/Internal/SurfaceLayers.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/PostProcess/Passes/ExposurePass.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/RenderMode.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Resources/TextureResidency.h>
#include <Oxygen/Vortex/SceneCameraViewResolver.h>
#include <Oxygen/Vortex/SceneRenderer/Generated.SceneTextureBindings.h>
#include <Oxygen/Vortex/SceneRenderer/SceneRenderBuilder.h>
#include <Oxygen/Vortex/SceneRenderer/SceneRenderer.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/SceneRenderer/ShadingMode.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadowSettings.h>
#include <Oxygen/Vortex/SurfaceLayerSource.h>
#include <Oxygen/Vortex/Types/CompositingTask.h>
#include <Oxygen/Vortex/Types/EnvironmentLightingState.h>
#include <Oxygen/Vortex/Types/ExposureSettingsStatus.h>
#include <Oxygen/Vortex/Types/ExposureTransition.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/Generated.ExposureContracts.h>
#include <Oxygen/Vortex/Types/Generated.ViewContracts.h>
#include <Oxygen/Vortex/Types/GroundGridConfig.h>
#include <Oxygen/Vortex/Types/ResidentContentRevision.h>
#include <Oxygen/Vortex/Types/ScreenHzbFrameBindings.h>
#include <Oxygen/Vortex/Types/SkyLightRuntimeState.h>
#include <Oxygen/Vortex/Types/ViewHistoryFrameBindings.h>
#include <Oxygen/Vortex/Types/ViewOutline.h>
#include <Oxygen/Vortex/Types/ViewOverlay.h>
#include <Oxygen/Vortex/Types/ViewPick.h>
#include <Oxygen/Vortex/Types/ViewRenderStatus.h>
#include <Oxygen/Vortex/Upload/Errors.h>
#include <Oxygen/Vortex/Upload/InlineTransfersCoordinator.h>
#include <Oxygen/Vortex/Upload/RingBufferStaging.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/Upload/TransientConstantBuffer.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/Upload/UploaderTag.h>
#include <Oxygen/Vortex/ViewExtension.h>
#include <Oxygen/Vortex/ViewFeatureProfile.h>

namespace oxygen::vortex::internal {

auto RendererTagFactory::Get() noexcept -> RendererTag
{
  return RendererTag {};
}

} // namespace oxygen::vortex::internal

namespace oxygen::vortex {

struct RendererPublicationState {
  std::unique_ptr<internal::PerViewStructuredPublisher<DrawFrameBindings>>
    draw_frame_bindings_publisher;
  std::unique_ptr<
    internal::PerViewStructuredPublisher<ViewHistoryFrameBindings>>
    view_history_frame_bindings_publisher;
  std::unique_ptr<internal::PerViewStructuredPublisher<SceneTextureBindings>>
    scene_texture_bindings_publisher;
  std::unique_ptr<internal::PerViewStructuredPublisher<FrameExposureData>>
    frame_exposure_publisher;
  std::unique_ptr<internal::PerViewStructuredPublisher<ScreenHzbFrameBindings>>
    screen_hzb_bindings_publisher;
  std::unique_ptr<internal::PerViewStructuredPublisher<ViewFrameBindings>>
    view_frame_bindings_publisher;
  std::unique_ptr<upload::TransientConstantBuffer> view_constants_writer;
  frame::SequenceNumber prepared_frame_sequence { 0U };
  frame::Slot prepared_frame_slot { frame::kInvalidSlot };
};

namespace {
  //! Makes a scene ready to be drawn. From here on it is only read.
  /*!
   The two belong together: an update that changes the flags of a light only
   notes it for those who watch the scene, and the resolver that knows the sun
   is one of them.
  */
  auto PrepareSceneForDrawing(scene::Scene& scene) -> void
  {
    scene.Update();
    scene.SyncObservers();
  }

  constexpr auto kLightingStagingPartitionBytes = SizeBytes { 64ULL * 1024ULL };

  constexpr auto kCVarVortexLocalFogEnabled = "vtx.local_fog.enable";
  constexpr auto kCVarVortexLocalFogRenderDuringHeightFogPass
    = "vtx.local_fog.render_during_height_fog_pass";
  constexpr auto kCVarVortexLocalFogRenderIntoVolumetricFog
    = "vtx.local_fog.render_into_volumetric_fog";
  constexpr auto kCVarVortexLocalFogMaxDensityIntoVolumetricFog
    = "vtx.local_fog.max_density_into_volumetric_fog";
  constexpr auto kCVarVortexLocalFogTilePixelSize
    = "vtx.local_fog.tile_pixel_size";
  constexpr auto kCVarVortexLocalFogTileMaxInstanceCount
    = "vtx.local_fog.tile_max_instance_count";
  constexpr auto kCVarVortexLocalFogTileCullingUseAsync
    = "vtx.local_fog.tile_culling_use_async";
  constexpr auto kCVarVortexLocalFogTileDebug = "vtx.local_fog.tile_debug";
  constexpr auto kCVarVortexLocalFogGlobalStartDistance
    = "vtx.local_fog.global_start_distance_m";
  constexpr auto kCVarVortexLocalFogUseHzb = "vtx.local_fog.use_hzb";
  constexpr auto kCVarVortexLocalFogHalfResolution
    = "vtx.local_fog.half_resolution";
  constexpr auto kCVarVortexVolumetricFogDirectionalShadows
    = "vtx.volumetric_fog.directional_shadows";
  constexpr auto kCVarVortexVolumetricFogTemporalReprojection
    = "vtx.volumetric_fog.temporal_reprojection";
  constexpr auto kCVarVortexVolumetricFogJitter = "vtx.volumetric_fog.jitter";
  constexpr auto kCVarVortexVolumetricFogHistoryMissSupersampleCount
    = "vtx.volumetric_fog.history_miss_supersample_count";
  constexpr auto kCVarVortexAerialPerspectiveLutWidth
    = "vtx.sky_atmosphere.aerial_perspective_lut.width";
  constexpr auto kCVarVortexAerialPerspectiveLutDepthResolution
    = "vtx.sky_atmosphere.aerial_perspective_lut.depth_resolution";
  constexpr auto kCVarVortexAerialPerspectiveLutDepthKm
    = "vtx.sky_atmosphere.aerial_perspective_lut.depth_km";
  constexpr auto kCVarVortexAerialPerspectiveLutSampleCountMaxPerSlice
    = "vtx.sky_atmosphere.aerial_perspective_lut.sample_count_max_per_slice";
  constexpr auto kCommandVortexResidencyStats = "vtx.residency.stats";
  constexpr auto kCVarVortexOcclusionEnabled = "vtx.occlusion.enable";
  constexpr auto kCVarVortexContactShadowsEnabled
    = "vtx.shadows.contact.enable";
  constexpr auto kCVarVortexLightingMemoryLimit
    = "vtx.lighting.memory_limit_mib";
  constexpr auto kCVarVortexLocalShadowsMaxResolution
    = "vtx.local_shadows.max_resolution";
  constexpr auto kCVarVortexLocalShadowsRefinedSides
    = "vtx.local_shadows.refined_sides_per_frame";
  constexpr auto kCVarVortexLocalShadowsStillMaps
    = "vtx.local_shadows.still_maps";

  //! Default and accepted range of a numeric tuning variable. The console
  //! definition and the getter that clamps its value share one instance.
  template <typename T> struct CVarRange {
    T fallback;
    T min;
    T max;
  };

  constexpr auto kDefaultLocalShadows = LocalShadowSettings {};
  constexpr CVarRange<std::int64_t> kLocalShadowResolutionRange {
    .fallback = kDefaultLocalShadows.max_resolution,
    .min = 32,
    .max = kDefaultLocalShadows.max_resolution,
  };
  constexpr CVarRange<std::int64_t> kLocalShadowRefinedSidesRange {
    .fallback = kDefaultLocalShadows.refined_sides_per_frame,
    .min = 6, // One point light, or nothing would ever get finer.
    .max = 6'000,
  };

  constexpr auto kBytesPerMebibyte = std::uint64_t { 1024U } * 1024U;

  //! In MiB. A host can start with less or more than the console allows else.
  auto LightingMemoryRange(const RendererConfig& config)
    -> CVarRange<std::int64_t>
  {
    constexpr auto kLeast = std::int64_t { 64 };
    constexpr auto kMost = std::int64_t { 65'536 };
    const auto by_host = static_cast<std::int64_t>(
      config.lighting_allocation_limit_bytes / kBytesPerMebibyte);
    return {
      .fallback = by_host,
      .min = (std::min)(kLeast, by_host),
      .max = (std::max)(kMost, by_host),
    };
  }

  constexpr CVarRange<double> kLocalFogMaxDensityRange {
    .fallback = 0.01,
    .min = 0.0,
    .max = 1.0,
  };
  constexpr CVarRange<std::int64_t> kLocalFogTilePixelSizeRange {
    .fallback = 128,
    .min = 8,
    .max = 512,
  };
  constexpr CVarRange<std::int64_t> kLocalFogTileMaxInstanceRange {
    .fallback = 32,
    .min = 1,
    .max = 256,
  };
  constexpr CVarRange<double> kLocalFogStartDistanceRange {
    .fallback = 20.0,
    .min = 0.1,
    .max = 1000.0,
  };
  constexpr CVarRange<std::int64_t> kAerialLutWidthRange {
    .fallback = 64,
    .min = 4,
    .max = 256,
  };
  constexpr CVarRange<std::int64_t> kAerialLutDepthResolutionRange {
    .fallback = 32,
    .min = 4,
    .max = 256,
  };
  constexpr CVarRange<double> kAerialLutDepthKmRange {
    .fallback = 96.0,
    .min = 0.1,
    .max = 100000.0,
  };
  constexpr CVarRange<double> kAerialLutSamplesPerSliceRange {
    .fallback = 2.0,
    .min = 1.0,
    .max = 64.0,
  };

  constexpr auto kRendererStagingAlignment
    = packing::kStructuredBufferAlignment;

  auto ClampViewportDimension(const float value) -> std::uint32_t
  {
    return std::max(1U, static_cast<std::uint32_t>(value));
  }

  auto IsPerspectiveProjection(const ResolvedView& view) -> bool
  {
    return std::abs(glm::column(view.ProjectionMatrix(), 2).w) > 0.5F;
  }

  auto ResolveBootstrapExtent(const CompositionView* composition_view)
    -> glm::uvec2
  {
    if (composition_view != nullptr
      && composition_view->view.viewport.IsValid()) {
      return {
        ClampViewportDimension(composition_view->view.viewport.width),
        ClampViewportDimension(composition_view->view.viewport.height),
      };
    }

    return { 1U, 1U };
  }

  auto ResolveFramebufferExtent(const graphics::Framebuffer& framebuffer)
    -> std::optional<glm::uvec2>
  {
    const auto& desc = framebuffer.GetDescriptor();
    if (!desc.color_attachments.empty()
      && desc.color_attachments.front().texture != nullptr) {
      const auto& texture_desc
        = desc.color_attachments.front().texture->GetDescriptor();
      return glm::uvec2 { texture_desc.width, texture_desc.height };
    }
    if (desc.depth_attachment.texture != nullptr) {
      const auto& texture_desc = desc.depth_attachment.texture->GetDescriptor();
      return glm::uvec2 { texture_desc.width, texture_desc.height };
    }
    return std::nullopt;
  }

  //! Whether one of the layers hides all that was in an image of this size.
  auto IsCovered(const glm::uvec2& extent,
    const std::span<const Renderer::RuntimeCompositionLayer> layers) -> bool
  {
    return std::ranges::any_of(
      layers, [&](const Renderer::RuntimeCompositionLayer& layer) -> bool {
        const auto& place = layer.viewport;
        return layer.intent_view_id != kInvalidViewId && layer.opacity >= 1.0F
          && place.top_left_x <= 0.0F && place.top_left_y <= 0.0F
          && place.top_left_x + place.width >= static_cast<float>(extent.x)
          && place.top_left_y + place.height >= static_cast<float>(extent.y);
      });
  }

  auto IsSameRect(const ViewPort& a, const ViewPort& b) -> bool
  {
    return a.top_left_x == b.top_left_x && a.top_left_y == b.top_left_y
      && a.width == b.width && a.height == b.height;
  }

  auto ToScissors(const ViewPort& viewport) -> Scissors
  {
    return {
      .left = static_cast<std::int32_t>(viewport.top_left_x),
      .top = static_cast<std::int32_t>(viewport.top_left_y),
      .right = static_cast<std::int32_t>(viewport.top_left_x + viewport.width),
      .bottom
      = static_cast<std::int32_t>(viewport.top_left_y + viewport.height),
    };
  }

  // Maps the framed content rectangle into a layer that shows the full target.
  auto PlaceContentRect(const ViewPort& layer,
    const std::pair<ViewPort, ViewPort>& framing) -> ViewPort
  {
    const auto& [target, content] = framing;
    const auto scale_x = layer.width / target.width;
    const auto scale_y = layer.height / target.height;
    auto placed = layer;
    placed.top_left_x
      += std::round((content.top_left_x - target.top_left_x) * scale_x);
    placed.top_left_y
      += std::round((content.top_left_y - target.top_left_y) * scale_y);
    placed.width = std::round(content.width * scale_x);
    placed.height = std::round(content.height * scale_y);
    return placed;
  }

  auto ResolveViewOutputTexture(const engine::FrameContext& context,
    const ViewId view_id) -> std::shared_ptr<graphics::Texture>
  {
    try {
      const auto& view_ctx = context.GetViewContext(view_id);
      if (!view_ctx.composite_source) {
        LOG_F(ERROR,
          "View {} ('{}'/{}) missing composite_source framebuffer for "
          "compositing",
          view_id.get(), view_ctx.metadata.name, view_ctx.metadata.purpose);
        return {};
      }

      const auto& fb_desc = view_ctx.composite_source->GetDescriptor();
      if (fb_desc.color_attachments.empty()
        || !fb_desc.color_attachments.front().texture) {
        LOG_F(ERROR,
          "View {} ('{}'/{}) composite_source has no color attachment texture",
          view_id.get(), view_ctx.metadata.name, view_ctx.metadata.purpose);
        return {};
      }

      return fb_desc.color_attachments.front().texture;
    } catch (const std::exception& ex) {
      LOG_F(ERROR, "View {} output could not be resolved: {}", view_id.get(),
        ex.what());
      return {};
    }
  }

  auto TrackCompositionFramebuffer(graphics::CommandRecorder& recorder,
    const graphics::Framebuffer& framebuffer) -> void
  {
    const auto& fb_desc = framebuffer.GetDescriptor();
    for (const auto& attachment : fb_desc.color_attachments) {
      if (!attachment.texture) {
        continue;
      }

      auto initial = attachment.texture->GetDescriptor().initial_state;
      if (initial == graphics::ResourceStates::kUnknown
        || initial == graphics::ResourceStates::kUndefined) {
        initial = graphics::ResourceStates::kPresent;
      }
      recorder.BeginTrackingResourceState(*attachment.texture, initial, true);
    }

    if (fb_desc.depth_attachment.texture) {
      recorder.BeginTrackingResourceState(*fb_desc.depth_attachment.texture,
        graphics::ResourceStates::kDepthWrite, true);
      recorder.FlushBarriers();
    }
  }

  auto TrackCompositionSourceTexture(graphics::ResourceRegistry& registry,
    graphics::CommandRecorder& recorder, const graphics::Texture& texture)
    -> void
  {
    CHECK_F(registry.Contains(texture),
      "Vortex: composition source texture '{}' must be registered in the "
      "ResourceRegistry before compositing",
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
      "Vortex: composition source texture '{}' must either already have "
      "resource-state tracking or declare a valid initial_state",
      texture.GetDescriptor().debug_name);
    recorder.BeginTrackingResourceState(texture, initial);
  }

  auto ResolveFramebufferColorTexture(graphics::Framebuffer& framebuffer)
    -> std::shared_ptr<graphics::Texture>
  {
    const auto& desc = framebuffer.GetDescriptor();
    if (desc.color_attachments.empty()) {
      return {};
    }
    return desc.color_attachments.front().texture;
  }

  auto FinalizeOffscreenOutputProduct(
    Renderer& renderer, graphics::Framebuffer& framebuffer) -> void
  {
    auto gfx = renderer.GetGraphics();
    CHECK_NOTNULL_F(gfx.get(),
      "Vortex offscreen output finalization requires a live Graphics backend");

    auto output_texture = ResolveFramebufferColorTexture(framebuffer);
    CHECK_F(static_cast<bool>(output_texture),
      "Vortex offscreen output finalization requires a color attachment");

    auto& registry = gfx->GetResourceRegistry();
    CHECK_F(registry.Contains(*output_texture),
      "Vortex offscreen output texture '{}' must be registered before "
      "product finalization",
      output_texture->GetDescriptor().debug_name);

    const auto queue_key = gfx->QueueKeyFor(graphics::QueueRole::kGraphics);
    auto recorder
      = gfx->AcquireCommandRecorder(queue_key, "Vortex Offscreen Finalize");
    CHECK_F(static_cast<bool>(recorder),
      "Vortex offscreen output finalization failed to acquire a recorder");

    TrackCompositionSourceTexture(registry, *recorder, *output_texture);
    recorder->RequireResourceState(
      *output_texture, graphics::ResourceStates::kShaderResource);
    recorder->RequireResourceStateFinal(
      *output_texture, graphics::ResourceStates::kShaderResource);
    recorder->FlushBarriers();
  }

  auto CopyTextureToRegion(graphics::CommandRecorder& recorder,
    graphics::Texture& source, graphics::Texture& backbuffer,
    const ViewPort& viewport) -> void
  {
    CHECK_F(recorder.IsResourceTracked(source),
      "Vortex: copy source texture '{}' must already be tracked for "
      "compositing",
      source.GetDescriptor().debug_name);
    CHECK_F(recorder.IsResourceTracked(backbuffer),
      "Vortex: compositing backbuffer '{}' must already be tracked",
      backbuffer.GetDescriptor().debug_name);

    const auto& src_desc = source.GetDescriptor();
    const auto& dst_desc = backbuffer.GetDescriptor();

    const uint32_t dst_x = static_cast<uint32_t>(std::clamp(
      viewport.top_left_x, 0.0F, static_cast<float>(dst_desc.width)));
    const uint32_t dst_y = static_cast<uint32_t>(std::clamp(
      viewport.top_left_y, 0.0F, static_cast<float>(dst_desc.height)));

    const uint32_t max_dst_w
      = dst_desc.width > dst_x ? dst_desc.width - dst_x : 0U;
    const uint32_t max_dst_h
      = dst_desc.height > dst_y ? dst_desc.height - dst_y : 0U;

    const uint32_t copy_width = std::min(src_desc.width, max_dst_w);
    const uint32_t copy_height = std::min(src_desc.height, max_dst_h);

    if (copy_width == 0 || copy_height == 0) {
      return;
    }

    recorder.RequireResourceState(
      source, graphics::ResourceStates::kCopySource);
    recorder.RequireResourceState(
      backbuffer, graphics::ResourceStates::kCopyDest);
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
      source, src_slice, subresources, backbuffer, dst_slice, subresources);
  }

  auto FormatCompositingTaskScopeLabel(const CompositingTask& task)
    -> std::string
  {
    if (!task.debug_name.empty()) {
      return task.debug_name;
    }
    switch (task.type) {
    case CompositingTaskType::kCopy:
      return fmt::format(
        "Composite Copy View {}", task.copy.source_view_id.get());
    case CompositingTaskType::kBlend:
      return fmt::format("Composite Blend View {} (alpha {:.2f})",
        task.blend.source_view_id.get(), task.blend.alpha);
    case CompositingTaskType::kBlendTexture:
      if (task.texture_blend.source_texture) {
        const auto& name
          = task.texture_blend.source_texture->GetDescriptor().debug_name;
        if (!name.empty()) {
          return fmt::format("Composite Blend Texture {} (alpha {:.2f})", name,
            task.texture_blend.alpha);
        }
      }
      return fmt::format(
        "Composite Blend Texture (alpha {:.2f})", task.texture_blend.alpha);
    case CompositingTaskType::kFill:
      return fmt::format("Composite Fill ({}x{})", task.fill.viewport.width,
        task.fill.viewport.height);
    case CompositingTaskType::kTaa:
      return fmt::format(
        "Composite TAA (jitter {:.2f})", task.taa.jitter_scale);
    default:
      return "Composite Task";
    }
  }

  auto AuxiliaryOutputKindName(
    const CompositionView::AuxOutputKind kind) noexcept -> std::string_view
  {
    switch (kind) {
    case CompositionView::AuxOutputKind::kColorTexture:
      return "ColorTexture";
    case CompositionView::AuxOutputKind::kDepthTexture:
      return "DepthTexture";
    case CompositionView::AuxOutputKind::kSceneTextureBinding:
      return "SceneTextureBinding";
    case CompositionView::AuxOutputKind::kCustomPassProduct:
      return "CustomPassProduct";
    }
    return "Unknown";
  }

  auto ResolveRuntimeAuxiliaryDependencies(
    std::vector<RenderContext::ViewExecutionEntry>& entries,
    const frame::SequenceNumber frame_sequence) -> void
  {
    using AuxOutputId = CompositionView::AuxOutputId;

    auto has_aux_descriptors = false;
    std::unordered_map<AuxOutputId, std::size_t> producers;
    for (std::size_t index = 0U; index < entries.size(); ++index) {
      auto& entry = entries.at(index);
      entry.resolved_aux_inputs.clear();
      has_aux_descriptors = has_aux_descriptors
        || !entry.produced_aux_outputs.empty()
        || !entry.consumed_aux_outputs.empty();
      for (const auto& output : entry.produced_aux_outputs) {
        CHECK_F(output.id.get() != 0U,
          "Runtime auxiliary output from view '{}' uses invalid AuxOutputId 0",
          entry.debug_name);
        const auto [_, inserted] = producers.emplace(output.id, index);
        CHECK_F(inserted,
          "Runtime auxiliary output {} has more than one producer",
          output.id.get());
      }
    }

    if (!has_aux_descriptors) {
      return;
    }

    auto edges = std::vector<std::vector<std::size_t>>(entries.size());
    auto indegree = std::vector<std::size_t>(entries.size(), 0U);
    for (std::size_t consumer_index = 0U; consumer_index < entries.size();
      ++consumer_index) {
      auto& consumer = entries.at(consumer_index);
      for (const auto& input : consumer.consumed_aux_outputs) {
        CHECK_F(input.id.get() != 0U,
          "Runtime auxiliary input from view '{}' uses invalid AuxOutputId 0",
          consumer.debug_name);

        const auto producer_it = producers.find(input.id);
        if (producer_it == producers.end()) {
          if (input.required) {
            CHECK_F(false,
              "Runtime auxiliary input {} for view '{}' is required but has "
              "no producer",
              input.id.get(), consumer.debug_name);
          }
          consumer.resolved_aux_inputs.push_back(
            RenderContext::AuxiliaryResolvedInput {
              .input = input,
              .kind = input.kind,
              .producer_view_id = kInvalidViewId,
              .valid = false,
              .debug_name = {},
            });
          continue;
        }

        const auto producer_index = producer_it->second;
        CHECK_F(producer_index != consumer_index,
          "Runtime auxiliary view '{}' cannot consume its own same-frame "
          "output {}",
          consumer.debug_name, input.id.get());

        const auto& producer = entries.at(producer_index);
        const auto output_it
          = std::ranges::find_if(producer.produced_aux_outputs,
            [&input](const CompositionView::AuxOutputDesc& output) -> bool {
              return output.id == input.id;
            });
        CHECK_F(output_it != producer.produced_aux_outputs.end());
        CHECK_F(output_it->kind == input.kind,
          "Runtime auxiliary input {} for view '{}' expects kind {} but "
          "producer '{}' publishes kind {}",
          input.id.get(), consumer.debug_name,
          AuxiliaryOutputKindName(input.kind), producer.debug_name,
          AuxiliaryOutputKindName(output_it->kind));

        consumer.resolved_aux_inputs.push_back(
          RenderContext::AuxiliaryResolvedInput {
            .input = input,
            .kind = output_it->kind,
            .producer_view_id = producer.view_id,
            .valid = true,
            .debug_name = std::string(output_it->debug_name),
          });

        edges.at(producer_index).push_back(consumer_index);
        ++indegree.at(consumer_index);
        LOG_F(2,
          "Vortex.AuxView.Dependency frame={} aux_id={} producer_view={} "
          "consumer_view={} kind={} valid=true",
          frame_sequence.get(), input.id.get(), producer.view_id.get(),
          consumer.view_id.get(), AuxiliaryOutputKindName(output_it->kind));
      }
    }

    auto ordered_indices = std::vector<std::size_t> {};
    ordered_indices.reserve(entries.size());
    auto emitted = std::vector<bool>(entries.size(), false);
    while (ordered_indices.size() < entries.size()) {
      auto made_progress = false;
      for (std::size_t index = 0U; index < entries.size(); ++index) {
        if (emitted.at(index) || indegree.at(index) != 0U) {
          continue;
        }
        emitted.at(index) = true;
        ordered_indices.push_back(index);
        for (const auto consumer_index : edges.at(index)) {
          CHECK_GT_F(indegree.at(consumer_index), 0U);
          --indegree.at(consumer_index);
        }
        made_progress = true;
      }
      CHECK_F(made_progress, "Runtime auxiliary dependencies contain a cycle");
    }

    auto ordered_entries = std::vector<RenderContext::ViewExecutionEntry> {};
    ordered_entries.reserve(entries.size());
    for (const auto index : ordered_indices) {
      ordered_entries.push_back(std::move(entries.at(index)));
    }
    entries = std::move(ordered_entries);
    LOG_F(2, "Vortex.AuxView.Order frame={} view_ids={}", frame_sequence.get(),
      fmt::join(entries | std::views::transform([](const auto& entry) -> auto {
        return entry.view_id.get();
      }),
        ","));
  }

} // namespace

namespace {
  auto AllocateExposureLifetime() -> std::optional<std::uint64_t>
  {
    // Process-wide, so lifetimes stay unique across renderer instances.
    static std::atomic<std::uint64_t> next_exposure_lifetime { 1U };
    auto value = next_exposure_lifetime.load(std::memory_order_relaxed);
    while (value != std::numeric_limits<std::uint64_t>::max()) {
      if (next_exposure_lifetime.compare_exchange_weak(
            value, value + 1U, std::memory_order_relaxed)) {
        return value;
      }
    }
    return std::nullopt;
  }

  auto ValidateTransitionSyntax(CompositionView::ViewStateHandle target,
    ExposureTransitionPolicy policy, std::optional<float> seed)
    -> std::optional<ExposureTransitionError>
  {
    if (target == CompositionView::kInvalidViewStateHandle) {
      return ExposureTransitionError::kInvalidTarget;
    }
    if (policy != ExposureTransitionPolicy::kPreserve
      && policy != ExposureTransitionPolicy::kRemeter
      && policy != ExposureTransitionPolicy::kSeedFromEv100) {
      return ExposureTransitionError::kInvalidPolicy;
    }
    if ((policy == ExposureTransitionPolicy::kSeedFromEv100) != seed.has_value()
      || (seed && !std::isfinite(*seed))) {
      return ExposureTransitionError::kInvalidSeed;
    }
    return std::nullopt;
  }
} // namespace

auto Renderer::InspectExposureSettings(const ViewId view_id) const
  -> std::optional<ExposureSettingsStatus>
{
  auto handle = CompositionView::kInvalidViewStateHandle;
  bool uses_view_override = false;
  bool shared_source = false;
  {
    std::shared_lock registration_lock(view_registration_mutex_);
    std::shared_lock state_lock(view_state_mutex_);
    const auto* root = ResolvePublishedExposureRootLocked(view_id);
    if (root == nullptr) {
      return std::nullopt;
    }
    handle = root->view_state_handle;
    uses_view_override = root->exposure_override.has_value();
    shared_source = root->published_view_id != view_id;
  }
  auto status = scene_renderer_
    ? scene_renderer_->InspectExposureSettings(handle)
    : std::nullopt;
  if (status) {
    status->uses_view_override = uses_view_override;
    status->shared_source = shared_source;
  }
  return status;
}

auto Renderer::QueueExposureTransition(
  const CompositionView::ViewStateHandle target,
  const ExposureTransitionPolicy policy, const std::optional<float> seed_ev)
  -> Result<ExposureTransitionToken, ExposureTransitionError>
{
  if (const auto error = ValidateTransitionSyntax(target, policy, seed_ev)) {
    return ::oxygen::Err(*error);
  }
  std::unique_lock lock(view_state_mutex_);
  return IssueExposureTransitionLocked(target, policy, seed_ev, false);
}

auto Renderer::IssueExposureTransitionLocked(
  CompositionView::ViewStateHandle target, ExposureTransitionPolicy policy,
  std::optional<float> seed_ev, bool implicit)
  -> Result<ExposureTransitionToken, ExposureTransitionError>
{
  if (shutdown_called_) {
    return ::oxygen::Err(ExposureTransitionError::kRendererUnavailable);
  }
  auto [it, inserted] = exposure_transitions_.try_emplace(target);
  auto& entry = it->second;
  if (inserted) {
    const auto lifetime = AllocateExposureLifetime();
    if (!lifetime) {
      exposure_transitions_.erase(it);
      return ::oxygen::Err(ExposureTransitionError::kGenerationExhausted);
    }
    entry.lifetime = *lifetime;
  }
  if (entry.generation == std::numeric_limits<std::uint64_t>::max()) {
    return ::oxygen::Err(ExposureTransitionError::kGenerationExhausted);
  }
  const auto token = ExposureTransitionToken {
    .target = target,
    .lifetime = entry.lifetime,
    .generation = ++entry.generation,
    .policy = policy,
    .seed_ev = seed_ev,
  };
  const auto applied = entry.status ? entry.status->applied_generation : 0U;
  entry.status = ExposureTransitionStatus {
    .request = token,
    .phase = ExposureTransitionPhase::kQueued,
    .applied_generation = applied,
    .error = std::nullopt,
  };
  entry.implicit_request = implicit;
  return ::oxygen::Ok(token);
}

auto Renderer::NotifyViewDiscontinuity(CompositionView::ViewStateHandle target,
  const ViewDiscontinuity reason) -> Result<void, ExposureTransitionError>
{
  if (target == CompositionView::kInvalidViewStateHandle) {
    return ::oxygen::Err(ExposureTransitionError::kInvalidTarget);
  }
  if (static_cast<unsigned>(reason)
    > static_cast<unsigned>(ViewDiscontinuity::kDeviceRecovery)) {
    return ::oxygen::Err(ExposureTransitionError::kInvalidDiscontinuity);
  }
  std::unique_lock lock(view_state_mutex_);
  if (shutdown_called_) {
    return ::oxygen::Err(ExposureTransitionError::kRendererUnavailable);
  }
  EnsureExposureLifetimeLocked(target);
  exposure_transitions_.at(target).pending_discontinuities |= 1U
    << static_cast<unsigned>(reason);
  return {};
}

auto Renderer::ObserveExposureWorld(
  CompositionView::ViewStateHandle target, const scene::Scene* world) -> void
{
  if (target == CompositionView::kInvalidViewStateHandle) {
    return;
  }
  const auto identity
    = world ? world->weak_from_this() : std::weak_ptr<const scene::Scene> {};
  std::unique_lock lock(view_state_mutex_);
  EnsureExposureLifetimeLocked(target);
  auto& entry = exposure_transitions_.at(target);
  const bool changed = entry.world_pointer != world
    || entry.world.owner_before(identity) || identity.owner_before(entry.world);
  if (entry.world_observed && changed) {
    entry.pending_discontinuities |= 1U
      << static_cast<unsigned>(ViewDiscontinuity::kWorldReplacement);
  }
  entry.world_observed = true;
  entry.world = identity;
  entry.world_pointer = world;
}

auto Renderer::CapturedViewDiscontinuities(
  CompositionView::ViewStateHandle target, frame::SequenceNumber frame) const
  -> std::uint32_t
{
  std::shared_lock lock(view_state_mutex_);
  const auto found = exposure_transitions_.find(target);
  return found != exposure_transitions_.end()
      && found->second.captured_frame == frame
    ? found->second.captured_discontinuities
    : 0U;
}

auto Renderer::PrepareExposureTransition(
  CompositionView::ViewStateHandle target, ExposureTransitionPolicy policy,
  frame::SequenceNumber frame, const bool suppressed) -> void
{
  if (target == CompositionView::kInvalidViewStateHandle) {
    return;
  }
  std::unique_lock lock(view_state_mutex_);
  EnsureExposureLifetimeLocked(target);
  auto& entry = exposure_transitions_.at(target);
  if (entry.captured_frame == frame) {
    return;
  }
  entry.captured_discontinuities = 0U;
  if (suppressed) {
    return;
  }
  const auto view = std::ranges::find_if(
    published_runtime_views_by_intent_, [target](const auto& item) -> auto {
      return item.second.view_state_handle == target;
    });
  const bool registered = view != published_runtime_views_by_intent_.end();
  const bool borrowing
    = registered && view->second.exposure_source_view_id != kInvalidViewId;
  const bool source_loss
    = registered && static_cast<bool>(view->second.pending_source_loss);
  const bool detach = registered && view->second.pending_exposure_detach;
  const auto discontinuities = entry.pending_discontinuities;
  const bool needs_exposure
    = !borrowing && (discontinuities != 0U || detach || source_loss);
  const bool explicit_override = entry.status && !entry.implicit_request
    && entry.status->phase == ExposureTransitionPhase::kQueued
    && entry.status->request.generation > entry.submitted_generation;
  if (needs_exposure && !explicit_override) {
    const auto issued = IssueExposureTransitionLocked(target,
      source_loss ? ExposureTransitionPolicy::kPreserve : policy, {}, true);
    CHECK_F(issued.has_value(),
      "Exposure lifecycle generation could not be allocated");
  }
  if (registered) {
    view->second.pending_exposure_detach = false;
    view->second.pending_source_loss.reset();
  }
  entry.pending_discontinuities = 0U;
  entry.captured_discontinuities = discontinuities;
  lock.unlock();
  if (discontinuities != 0U) {
    previous_view_history_cache_->Invalidate(target);
  }
}

auto Renderer::RequestExposureRecovery(CompositionView::ViewStateHandle target,
  const std::uint64_t lifetime, const std::uint64_t generation) -> void
{
  std::unique_lock lock(view_state_mutex_);
  const auto found = exposure_transitions_.find(target);
  if (found == exposure_transitions_.end() || found->second.lifetime != lifetime
    || found->second.generation != generation
    || (found->second.status
      && found->second.status->phase == ExposureTransitionPhase::kQueued)) {
    return;
  }
  // A concurrent explicit request or recreated view wins over old GPU status.
  const auto issued = IssueExposureTransitionLocked(
    target, ExposureTransitionPolicy::kRemeter, {}, true);
  CHECK_F(
    issued.has_value(), "Exposure recovery generation could not be allocated");
}

auto Renderer::EnsureExposureLifetime(CompositionView::ViewStateHandle target)
  -> std::uint64_t
{
  if (target == CompositionView::kInvalidViewStateHandle) {
    return 0U;
  }
  std::unique_lock lock(view_state_mutex_);
  return EnsureExposureLifetimeLocked(target);
}

auto Renderer::EnsureExposureLifetimeLocked(
  CompositionView::ViewStateHandle target) -> std::uint64_t
{
  const auto [found, inserted] = exposure_transitions_.try_emplace(target);
  if (inserted) {
    const auto lifetime = AllocateExposureLifetime();
    CHECK_F(lifetime.has_value(), "Exposure identity space exhausted");
    found->second.lifetime = *lifetime;
  }
  return found->second.lifetime;
}

auto Renderer::RetryExposureTransition(const ExposureTransitionToken& token)
  -> Result<ExposureTransitionPhase, ExposureTransitionError>
{
  if (const auto error
    = ValidateTransitionSyntax(token.target, token.policy, token.seed_ev)) {
    return ::oxygen::Err(*error);
  }
  std::shared_lock lock(view_state_mutex_);
  if (shutdown_called_) {
    return ::oxygen::Err(ExposureTransitionError::kRendererUnavailable);
  }
  const auto found = exposure_transitions_.find(token.target);
  if (found == exposure_transitions_.end()) {
    return ::oxygen::Err(ExposureTransitionError::kUnknownToken);
  }
  const auto& transition = found->second;
  if (!transition.status || token.lifetime != transition.lifetime
    || token.generation == 0U || token.generation > transition.generation) {
    return ::oxygen::Err(ExposureTransitionError::kUnknownToken);
  }
  const auto& status = *transition.status;
  if (token.generation < status.request.generation) {
    return ::oxygen::Ok(ExposureTransitionPhase::kSuperseded);
  }
  if (status.request != token) {
    return ::oxygen::Err(ExposureTransitionError::kConflictingToken);
  }
  return ::oxygen::Ok(status.phase);
}

auto Renderer::InspectExposureTransition(
  const CompositionView::ViewStateHandle target) const
  -> std::optional<ExposureTransitionStatus>
{
  std::shared_lock lock(view_state_mutex_);
  const auto found = exposure_transitions_.find(target);
  return found == exposure_transitions_.end() ? std::nullopt
                                              : found->second.status;
}

auto Renderer::GetExposureOwners() const
  -> std::vector<CompositionView::ViewStateHandle>
{
  std::shared_lock lock(view_state_mutex_);
  auto owners = std::vector<CompositionView::ViewStateHandle> {};
  for (const auto& [_, view] : published_runtime_views_by_intent_) {
    if (view.view_state_handle != CompositionView::kInvalidViewStateHandle
      && view.exposure_source_view_id == kInvalidViewId) {
      owners.push_back(view.view_state_handle);
    }
  }
  std::ranges::sort(owners);
  return owners;
}

auto Renderer::CaptureExposureTransition(
  CompositionView::ViewStateHandle target, frame::SequenceNumber frame)
  -> std::optional<ExposureTransitionToken>
{
  if (target == CompositionView::kInvalidViewStateHandle) {
    return std::nullopt;
  }
  std::unique_lock lock(view_state_mutex_);
  auto [it, inserted] = exposure_transitions_.try_emplace(target);
  auto& entry = it->second;
  if (inserted) {
    const auto lifetime = AllocateExposureLifetime();
    CHECK_F(lifetime.has_value(), "Exposure identity space exhausted");
    entry.lifetime = *lifetime;
  }
  if (entry.captured_frame != frame) {
    entry.captured_frame = frame;
    entry.captured_request = entry.status
        && (entry.status->phase == ExposureTransitionPhase::kQueued
          || entry.status->phase == ExposureTransitionPhase::kRejected)
      ? std::optional { entry.status->request }
      : std::nullopt;
    entry.captured_rejection = entry.status
        && entry.status->phase == ExposureTransitionPhase::kRejected
      ? entry.status->error
      : std::nullopt;
  }
  return entry.captured_request;
}

auto Renderer::CapturedExposureRejection(
  CompositionView::ViewStateHandle target, frame::SequenceNumber frame) const
  -> std::optional<ExposureTransitionError>
{
  std::shared_lock lock(view_state_mutex_);
  const auto found = exposure_transitions_.find(target);
  return found != exposure_transitions_.end()
      && found->second.captured_frame == frame
    ? found->second.captured_rejection
    : std::nullopt;
}

auto Renderer::RejectUnsubmittedExposureTransition(
  const ExposureTransitionToken& token, const ExposureTransitionError error)
  -> void
{
  std::unique_lock lock(view_state_mutex_);
  const auto found = exposure_transitions_.find(token.target);
  if (found == exposure_transitions_.end()
    || found->second.lifetime != token.lifetime
    || found->second.submitted_generation >= token.generation
    || found->second.captured_request != token
    || found->second.captured_rejection) {
    return;
  }
  auto& entry = found->second;
  entry.captured_rejection = error;
  if (entry.status && entry.status->request == token
    && entry.status->phase == ExposureTransitionPhase::kQueued) {
    entry.status->phase = ExposureTransitionPhase::kRejected;
    entry.status->error = error;
  }
}

auto Renderer::MarkExposureTransitionSubmitted(
  const ExposureTransitionToken& token) -> void
{
  std::unique_lock lock(view_state_mutex_);
  const auto found = exposure_transitions_.find(token.target);
  if (found != exposure_transitions_.end()
    && found->second.lifetime == token.lifetime && token.generation != 0U
    && token.generation <= found->second.generation) {
    found->second.submitted_generation
      = std::max(found->second.submitted_generation, token.generation);
  }
}

auto Renderer::NeedsExposureAcknowledgement(
  const ExposureTransitionToken& token) const -> bool
{
  std::shared_lock lock(view_state_mutex_);
  const auto found = exposure_transitions_.find(token.target);
  if (found == exposure_transitions_.end()) {
    return false;
  }
  const auto& transition = found->second;
  if (transition.lifetime != token.lifetime
    || transition.submitted_generation < token.generation
    || !transition.status) {
    return false;
  }
  const auto& status = *transition.status;
  return status.request.generation >= token.generation
    && status.applied_generation < token.generation
    && (status.request.generation != token.generation
      || status.phase != ExposureTransitionPhase::kRejected);
}

auto Renderer::CompleteExposureTransition(const ExposureTransitionToken& token,
  std::uint64_t applied_generation,
  std::optional<ExposureTransitionError> rejection) -> void
{
  std::unique_lock lock(view_state_mutex_);
  const auto found = exposure_transitions_.find(token.target);
  if (found == exposure_transitions_.end()) {
    return;
  }
  auto& transition = found->second;
  if (transition.lifetime != token.lifetime || !transition.status) {
    return;
  }
  auto& status = *transition.status;
  status.applied_generation
    = std::max(status.applied_generation, applied_generation);
  if (status.request.generation != token.generation) {
    return;
  }
  if (applied_generation >= token.generation) {
    status.phase = ExposureTransitionPhase::kApplied;
    status.error.reset();
  } else if (rejection) {
    status.phase = ExposureTransitionPhase::kRejected;
    status.error = rejection;
  }
}

auto Renderer::RetireExposureTransitions(
  CompositionView::ViewStateHandle target) -> void
{
  std::unique_lock lock(view_state_mutex_);
  exposure_transitions_.erase(target);
  // Reusing a retired producer handle must not revive its camera history.
  previous_view_history_cache_->Invalidate(target);
}

Renderer::Renderer(std::weak_ptr<Graphics> graphics, RendererConfig config,
  const CapabilitySet capability_families)
  : gfx_weak_(std::move(graphics))
  , config_(std::move(config))
  , lighting_allocation_budget_(std::make_shared<graphics::AllocationBudget>(
      graphics::AllocationBudgetLimits {
        .total = SizeBytes { config_.lighting_allocation_limit_bytes },
        .compact_indices
        = SizeBytes { config_.lighting_compact_index_limit_bytes },
        .driver_headroom = SizeBytes { config_.lighting_driver_headroom_bytes },
      }))
  , capability_families_(capability_families)
{
  CHECK_F(!gfx_weak_.expired(), "Renderer constructed with expired Graphics");
  CHECK_F(!config_.upload_queue_key.empty(),
    "RendererConfig.upload_queue_key must not be empty");

  surface_layers_ = std::make_unique<internal::SurfaceLayers>();
  auto gfx = gfx_weak_.lock();
  auto policy = upload::DefaultUploadPolicy();
  policy.upload_queue_key = graphics::QueueKey { config_.upload_queue_key };

  uploader_ = std::make_unique<upload::UploadCoordinator>(
    observer_ptr { gfx.get() }, policy);
  upload_staging_provider_ = uploader_->CreateRingBufferStaging(
    frame::kFramesInFlight, kRendererStagingAlignment,
    upload::kDefaultRingBufferStagingSlack, "Vortex.UploadStaging");

  inline_transfers_ = std::make_unique<upload::InlineTransfersCoordinator>(
    observer_ptr { gfx.get() });
  inline_staging_provider_ = std::make_shared<upload::RingBufferStaging>(
    upload::internal::UploaderTagFactory::Get(), observer_ptr { gfx.get() },
    frame::kFramesInFlight, kRendererStagingAlignment,
    upload::kDefaultRingBufferStagingSlack, "Vortex.InlineStaging");
  inline_transfers_->RegisterProvider(inline_staging_provider_);
  lighting_staging_provider_ = std::make_shared<upload::RingBufferStaging>(
    upload::internal::UploaderTagFactory::Get(), observer_ptr { gfx.get() },
    frame::kFramesInFlight, kRendererStagingAlignment,
    upload::kDefaultRingBufferStagingSlack, "Vortex.LightingStaging",
    graphics::AllocationBudgetTag { .owner = lighting_allocation_budget_ },
    kLightingStagingPartitionBytes);
  inline_transfers_->RegisterProvider(lighting_staging_provider_);
  row_write_pass_ = std::make_unique<RowWritePass>(observer_ptr { gfx.get() },
    *upload_staging_provider_, observer_ptr { inline_transfers_.get() });

  diagnostics_service_
    = std::make_unique<DiagnosticsService>(capability_families_);
  gpu_timeline_profiler_ = std::make_unique<internal::GpuTimelineProfiler>(
    observer_ptr { gfx.get() }, true);
  diagnostics_service_->SetGpuTimelineProfiler(
    observer_ptr { gpu_timeline_profiler_.get() });
  render_context_pool_
    = std::make_unique<internal::BasicRenderContextPool<RenderContext>>();
  deformation_history_cache_
    = std::make_unique<internal::DeformationHistoryCache>();
  previous_view_history_cache_
    = std::make_unique<internal::PreviousViewHistoryCache>();
}

Renderer::Renderer(std::weak_ptr<Graphics> graphics, RendererConfig config)
  : Renderer(std::move(graphics), std::move(config),
      kPhase1DefaultRuntimeCapabilityFamilies)
{
}

Renderer::~Renderer()
{
  CHECK_F(shutdown_called_,
    "Renderer destroyed without prior OnShutdown(); EngineModule users must "
    "call OnShutdown() before destruction");
}

auto Renderer::OnAttached(observer_ptr<IAsyncEngine> engine) noexcept -> bool
{
  CHECK_F(!shutdown_called_,
    "Renderer::OnAttached() must not be called after shutdown");
  engine_ = engine;
  return true;
}

// Registration only allocates; running out of memory while installing the
// console bindings is not recoverable.
// NOLINTNEXTLINE(bugprone-exception-escape)
auto Renderer::RegisterConsoleBindings(
  observer_ptr<console::Console> console) noexcept -> void
{
  console_ = console;
  if (console == nullptr) {
    return;
  }

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogEnabled),
    .help = "Enable local fog volume rendering",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogRenderDuringHeightFogPass),
    .help = "Compose local fog during the height fog pass when supported",
    .default_value = false,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogRenderIntoVolumetricFog),
    .help
    = "Inject local fog into volumetric fog when volumetric fog is enabled",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogMaxDensityIntoVolumetricFog),
    .help = "Clamp local fog density when injecting into volumetric fog",
    .default_value = kLocalFogMaxDensityRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = kLocalFogMaxDensityRange.min,
    .max_value = kLocalFogMaxDensityRange.max,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogTilePixelSize),
    .help = "Screen-space local fog tile size in pixels",
    .unit = std::string(data::units::kPixel),
    .default_value = kLocalFogTilePixelSizeRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = static_cast<double>(kLocalFogTilePixelSizeRange.min),
    .max_value = static_cast<double>(kLocalFogTilePixelSizeRange.max),
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogTileMaxInstanceCount),
    .help = "Maximum local fog volumes retained per view/tile list",
    .default_value = kLocalFogTileMaxInstanceRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = static_cast<double>(kLocalFogTileMaxInstanceRange.min),
    .max_value = static_cast<double>(kLocalFogTileMaxInstanceRange.max),
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogTileCullingUseAsync),
    .help = "Request async local fog tile culling when supported",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogTileDebug),
    .help = "Local fog tile debug mode",
    .default_value = 0,
    .flags = console::CVarFlags::kArchive,
    .min_value = 0,
    .max_value = 2,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogGlobalStartDistance),
    .help = "Global local fog start distance in meters",
    .unit = std::string(data::units::kMetre),
    .default_value = kLocalFogStartDistanceRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = kLocalFogStartDistanceRange.min,
    .max_value = kLocalFogStartDistanceRange.max,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogUseHzb),
    .help = "Enable local fog HZB culling",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalFogHalfResolution),
    .help = "Render local fog at half resolution when supported",
    .default_value = false,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexVolumetricFogDirectionalShadows),
    .help = "Enable directional shadow-map visibility in volumetric fog",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexVolumetricFogTemporalReprojection),
    .help = "Enable volumetric fog temporal reprojection",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexVolumetricFogJitter),
    .help = "Enable UE-style volumetric fog Halton jitter when temporal "
            "reprojection is enabled",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexVolumetricFogHistoryMissSupersampleCount),
    .help = "Volumetric fog sample count used when temporal history is missing",
    .default_value = int64_t { 4 },
    .flags = console::CVarFlags::kArchive,
    .min_value = 1,
    .max_value = 16,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexAerialPerspectiveLutWidth),
    .help = "Sky atmosphere aerial perspective LUT screen resolution",
    .default_value = kAerialLutWidthRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = static_cast<double>(kAerialLutWidthRange.min),
    .max_value = static_cast<double>(kAerialLutWidthRange.max),
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexAerialPerspectiveLutDepthResolution),
    .help = "Sky atmosphere aerial perspective LUT depth resolution",
    .default_value = kAerialLutDepthResolutionRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = static_cast<double>(kAerialLutDepthResolutionRange.min),
    .max_value = static_cast<double>(kAerialLutDepthResolutionRange.max),
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexAerialPerspectiveLutDepthKm),
    .help = "Sky atmosphere aerial perspective LUT depth in kilometers",
    .unit = std::string(data::units::kKilometre),
    .default_value = kAerialLutDepthKmRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = kAerialLutDepthKmRange.min,
    .max_value = kAerialLutDepthKmRange.max,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexAerialPerspectiveLutSampleCountMaxPerSlice),
    .help = "Sky atmosphere aerial perspective LUT max samples per depth slice",
    .default_value = kAerialLutSamplesPerSliceRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = kAerialLutSamplesPerSliceRange.min,
    .max_value = kAerialLutSamplesPerSliceRange.max,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexOcclusionEnabled),
    .help = "Enable two-phase GPU occlusion culling",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexContactShadowsEnabled),
    .help = "Enable screen-space contact shadows for lights that request them",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  const auto memory_range = LightingMemoryRange(config_);
  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLightingMemoryLimit),
    .help = "The most memory for lighting and shadows, in MiB. The host says "
            "with how much it starts",
    .unit = std::string(data::units::kMebibyte),
    .default_value = memory_range.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = static_cast<double>(memory_range.min),
    .max_value = static_cast<double>(memory_range.max),
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalShadowsMaxResolution),
    .help = "Pixels along the edge of the largest shadow map of a local "
            "light. The next lower power of two counts",
    .unit = std::string(data::units::kPixel),
    .default_value = kLocalShadowResolutionRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = static_cast<double>(kLocalShadowResolutionRange.min),
    .max_value = static_cast<double>(kLocalShadowResolutionRange.max),
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalShadowsRefinedSides),
    .help = "Sides of shadow maps of local lights that are drawn in one frame "
            "only for a better resolution or LOD. A point light has six",
    .default_value = kLocalShadowRefinedSidesRange.fallback,
    .flags = console::CVarFlags::kArchive,
    .min_value = static_cast<double>(kLocalShadowRefinedSidesRange.min),
    .max_value = static_cast<double>(kLocalShadowRefinedSidesRange.max),
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarVortexLocalShadowsStillMaps),
    .help = "Keep what never moved in shadow maps of its own, so that it is "
            "not drawn again when something else moves near a local light",
    .default_value = kDefaultLocalShadows.has_still_maps,
    .flags = console::CVarFlags::kArchive,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });
}

namespace {

  auto ToJson(const resources::ResidencyStats& stats) -> nlohmann::json
  {
    return {
      { "ready", stats.ready },
      { "coming", stats.coming },
      { "failed", stats.failed },
      { "bytes", stats.bytes },
      { "most", stats.most },
      { "added", stats.added },
      { "evicted", stats.evicted },
      { "sent_bytes", stats.sent_bytes },
    };
  }

} // namespace

auto Renderer::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> commands) noexcept -> void
{
  if (commands == nullptr) {
    return;
  }
  static_cast<void>(commands->Register(commands::CommandDefinition {
    .name = std::string { kCommandVortexResidencyStats },
    .label = "Residency Statistics",
    .help
    = "Tell which textures, materials, meshes, places of shapes and lights "
      "are on the GPU, what was sent there, and the memory of lighting",
    .flags = commands::CommandFlags::kDevOnly,
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      return ReportResidency();
    },
  }));
}

auto Renderer::ReportResidency() const -> commands::CommandResult
{
  auto lines = std::vector<std::string> {};
  auto data = nlohmann::json::object();
  const auto add = [&](const char* const name,
                     const resources::ResidencyStats& stats) -> void {
    lines.push_back(fmt::format("{}: {}", name, to_string(stats)));
    LOG_F(INFO, "{}", lines.back());
    data[name] = ToJson(stats);
  };
  if (texture_residency_ != nullptr) {
    add("textures", texture_residency_->GetStats());
  }
  if (material_residency_ != nullptr) {
    add("materials", material_residency_->GetStats());
  }
  if (geometry_residency_ != nullptr) {
    add("meshes", geometry_residency_->GetStats());
  }
  if (scene_renderer_ != nullptr) {
    add("shapes", scene_renderer_->GetShapeStats());
    add("draws", scene_renderer_->GetDrawStats());
    add("local lights", scene_renderer_->GetLocalLightStats());
  }
  const auto lighting = lighting_allocation_budget_->Snapshot();
  const auto mebibytes = [](const SizeBytes bytes) -> double {
    return static_cast<double>(bytes.get())
      / static_cast<double>(kBytesPerMebibyte);
  };
  lines.push_back(fmt::format(
    "lighting and shadows: {:.1f} MiB in use, {:.1f} MiB at most so far, and "
    "{:.1f} MiB allowed",
    mebibytes(lighting.allocated), mebibytes(lighting.peak_allocated),
    mebibytes(lighting.limits.total)));
  LOG_F(INFO, "{}", lines.back());
  data["lighting and shadows"] = {
    { "bytes", lighting.allocated.get() },
    { "most_bytes", lighting.peak_allocated.get() },
    { "limit_bytes", lighting.limits.total.get() },
  };
  return commands::CommandResult::Success(
    fmt::format("{}", fmt::join(lines, "\n")), std::move(data));
}

auto Renderer::ApplyConsoleCVars(
  observer_ptr<const console::Console> /*console*/) noexcept -> void
{
}

// Teardown only allocates and locks; failing either while shutting down is
// not recoverable, and the renderer must not leave a half-released state.
// NOLINTNEXTLINE(bugprone-exception-escape)
auto Renderer::OnShutdown() noexcept -> void
{
  {
    std::unique_lock lock(view_state_mutex_);
    if (shutdown_called_) {
      return;
    }
    shutdown_called_ = true;
    exposure_transitions_.clear();
  }

  auto published_intent_ids = std::vector<ViewId> {};
  {
    std::shared_lock state_lock(view_state_mutex_);
    published_intent_ids.reserve(published_runtime_views_by_intent_.size());
    for (const auto& [intent_view_id, _] : published_runtime_views_by_intent_) {
      published_intent_ids.push_back(intent_view_id);
    }
  }
  for (const auto intent_view_id : published_intent_ids) {
    RemovePublishedRuntimeView(intent_view_id);
  }

  // Extensions may own renderer-bound services whose destructors still use
  // renderer services, so release them before any of those services go away.
  {
    auto extensions = std::vector<ViewExtensionPtr> {};
    {
      std::scoped_lock lock(view_extension_mutex_);
      extensions.swap(view_extensions_);
    }
  }

  ResetPublicationState();
  scene_renderer_.reset();
  // After all that use them, and before what they send with. Materials hold
  // textures.
  geometry_residency_.reset();
  material_residency_.reset();
  texture_residency_.reset();
  row_write_pass_.reset();
  surface_layers_->Clear();
  if (uploader_) {
    [[maybe_unused]] const auto result = uploader_->Shutdown();
  }
  render_context_pool_.reset();
  gpu_timeline_profiler_.reset();
  diagnostics_service_.reset();
  compositing_pass_.reset();
  compositing_pass_config_.reset();
  inline_transfers_.reset();
  lighting_staging_provider_.reset();
  inline_staging_provider_.reset();
  upload_staging_provider_.reset();
  uploader_.reset();
  render_graphs_.clear();
  resolved_views_.clear();
  view_ready_states_.clear();
  published_runtime_views_by_intent_.clear();
  console_.reset();
  engine_.reset();
}

auto Renderer::EnsurePublicationState(Graphics& gfx)
  -> RendererPublicationState&
{
  if (!publication_state_) {
    publication_state_ = std::make_unique<RendererPublicationState>();
  }

  auto& state = *publication_state_;
  if (!state.scene_texture_bindings_publisher) {
    state.scene_texture_bindings_publisher = std::make_unique<
      internal::PerViewStructuredPublisher<SceneTextureBindings>>(
      observer_ptr { &gfx }, GetStagingProvider(),
      observer_ptr { &GetInlineTransfersCoordinator() },
      "SceneTextureBindings");
  }
  if (!state.draw_frame_bindings_publisher) {
    state.draw_frame_bindings_publisher = std::make_unique<
      internal::PerViewStructuredPublisher<DrawFrameBindings>>(
      observer_ptr { &gfx }, GetStagingProvider(),
      observer_ptr { &GetInlineTransfersCoordinator() }, "DrawFrameBindings");
  }
  if (!state.screen_hzb_bindings_publisher) {
    state.screen_hzb_bindings_publisher = std::make_unique<
      internal::PerViewStructuredPublisher<ScreenHzbFrameBindings>>(
      observer_ptr { &gfx }, GetStagingProvider(),
      observer_ptr { &GetInlineTransfersCoordinator() },
      "ScreenHzbFrameBindings");
  }

  if (!state.frame_exposure_publisher) {
    state.frame_exposure_publisher = std::make_unique<
      internal::PerViewStructuredPublisher<FrameExposureData>>(
      observer_ptr { &gfx }, GetStagingProvider(),
      observer_ptr { &GetInlineTransfersCoordinator() }, "FrameExposureData");
  }
  if (!state.view_history_frame_bindings_publisher) {
    state.view_history_frame_bindings_publisher = std::make_unique<
      internal::PerViewStructuredPublisher<ViewHistoryFrameBindings>>(
      observer_ptr { &gfx }, GetStagingProvider(),
      observer_ptr { &GetInlineTransfersCoordinator() },
      "ViewHistoryFrameBindings");
  }
  if (!state.view_frame_bindings_publisher) {
    state.view_frame_bindings_publisher = std::make_unique<
      internal::PerViewStructuredPublisher<ViewFrameBindings>>(
      observer_ptr { &gfx }, GetStagingProvider(),
      observer_ptr { &GetInlineTransfersCoordinator() }, "ViewFrameBindings");
  }
  if (!state.view_constants_writer) {
    state.view_constants_writer
      = std::make_unique<upload::TransientConstantBuffer>(GetStagingProvider(),
        observer_ptr { &GetInlineTransfersCoordinator() }, "ViewConstants");
  }
  return state;
}

auto Renderer::BeginPublicationFrame(Graphics& gfx,
  const frame::SequenceNumber sequence, const frame::Slot slot) -> void
{
  auto& state = EnsurePublicationState(gfx);
  if (state.prepared_frame_sequence == sequence
    && state.prepared_frame_slot == slot) {
    return;
  }

  state.scene_texture_bindings_publisher->OnFrameStart(sequence, slot);
  state.draw_frame_bindings_publisher->OnFrameStart(sequence, slot);
  state.screen_hzb_bindings_publisher->OnFrameStart(sequence, slot);
  state.frame_exposure_publisher->OnFrameStart(sequence, slot);
  state.view_history_frame_bindings_publisher->OnFrameStart(sequence, slot);
  state.view_frame_bindings_publisher->OnFrameStart(sequence, slot);
  state.prepared_frame_sequence = sequence;
  state.prepared_frame_slot = slot;
}

namespace {
  //! The draw-frame record of a prepared scene frame.
  auto BuildDrawFrameBindings(const PreparedSceneFrame& prepared_frame)
    -> DrawFrameBindings
  {
    return DrawFrameBindings {
      .shape_rows_slot
      = BindlessShapeRowsSlot { prepared_frame.bindless_shape_rows_slot },
      .material_shading_constants_slot = BindlessMaterialShadingConstantsSlot {
        prepared_frame.bindless_material_shading_slot,
      },
      .procedural_grid_material_constants_slot
      = BindlessProceduralGridMaterialConstantsSlot {
          prepared_frame.bindless_procedural_grid_material_slot,
        },
      .current_material_wpo_slot = BindlessMaterialWpoPublicationsSlot {
        prepared_frame.bindless_current_material_wpo_slot,
      },
      .previous_material_wpo_slot = BindlessMaterialWpoPublicationsSlot {
        prepared_frame.bindless_previous_material_wpo_slot,
      },
      .current_motion_vector_status_slot
      = BindlessMotionVectorStatusPublicationsSlot {
        prepared_frame.bindless_current_motion_vector_status_slot,
      },
      .previous_motion_vector_status_slot
      = BindlessMotionVectorStatusPublicationsSlot {
        prepared_frame.bindless_previous_motion_vector_status_slot,
      },
      .draw_rows_slot
      = BindlessDrawRowsSlot { prepared_frame.bindless_draw_rows_slot },
      .draw_motion_slot = BindlessVelocityDrawMetadataSlot {
        prepared_frame.bindless_draw_motion_slot,
      },
      .effect_rows_slot = BindlessEffectRowsSlot {
        prepared_frame.bindless_effect_rows_slot,
      },
    };
  }
} // namespace

auto Renderer::PublishCurrentViewHistoryFrameBindings(
  RenderContext& render_context, RendererPublicationState& publication_state)
  -> Result<ShaderVisibleIndex>
{
  if (render_context.current_view.resolved_view == nullptr) {
    return Ok(kInvalidShaderVisibleIndex);
  }

  const auto published
    = publication_state.view_history_frame_bindings_publisher->Publish(
      render_context.current_view.view_id,
      BuildViewHistoryFrameBindings(
        render_context.current_view.view_state_handle,
        *render_context.current_view.resolved_view,
        observer_ptr<const scene::Scene> { render_context.scene.get() }));
  if (!published) {
    return Err(published.error());
  }
  return Ok(*published);
}

auto Renderer::RejectCurrentViewPublication(RenderContext& render_context,
  const std::string_view record, const std::error_code error) -> void
{
  LOG_F(ERROR, "View {}: {} was not published ({}); the view is rejected",
    render_context.current_view.view_id.get(), record, error.message());
  render_context.view_constants = {};
  render_context.current_view.view_frame_bindings_slot
    = kInvalidShaderVisibleIndex;
}

auto Renderer::WriteCurrentViewConstants(RenderContext& render_context,
  Graphics& gfx, const ShaderVisibleIndex view_frame_bindings_slot) -> bool
{
  if (render_context.current_view.resolved_view != nullptr) {
    UpdateViewConstantsFromView(*render_context.current_view.resolved_view);
  }
  view_const_cpu_
    .SetTimeSeconds(last_frame_dt_seconds_, ViewConstants::kRenderer)
    .SetFrameSlot(render_context.frame_slot, ViewConstants::kRenderer)
    .SetFrameSequenceNumber(
      render_context.frame_sequence, ViewConstants::kRenderer)
    .SetBindlessViewFrameBindingsSlot(
      BindlessViewFrameBindingsSlot { view_frame_bindings_slot },
      ViewConstants::kRenderer);
  render_context.current_view.view_frame_bindings_slot
    = view_frame_bindings_slot;
  return PublishViewConstantsRecord(render_context, gfx);
}

auto Renderer::PublishViewConstantsRecord(
  RenderContext& render_context, Graphics& gfx) -> bool
{
  auto& publication_state = EnsurePublicationState(gfx);
  const auto snapshot = view_const_cpu_.GetSnapshot();
  auto record = publication_state.view_constants_writer->Write(snapshot);
  if (!record) {
    RejectCurrentViewPublication(
      render_context, "view constants", record.error());
    return false;
  }
  render_context.view_constants = *record;
  return true;
}

auto Renderer::RefreshCurrentViewFrameBindings(
  RenderContext& render_context, SceneRenderer& scene_renderer) -> bool
{
  if (render_context.current_view.view_id == kInvalidViewId) {
    return false;
  }
  auto gfx = GetGraphics();
  if (gfx == nullptr) {
    return false;
  }

  BeginPublicationFrame(
    *gfx, render_context.frame_sequence, render_context.frame_slot);
  auto& publication_state = EnsurePublicationState(*gfx);
  const auto view_id = render_context.current_view.view_id;

  // Refresh builds on this view's pre-scene record, never another view's.
  const auto published = scene_renderer.GetPublishedViewFrameBindings(view_id);
  if (!published) {
    RejectCurrentViewPublication(render_context,
      "pre-scene view frame bindings",
      make_error_code(upload::UploadError::kInvalidRequest));
    return false;
  }
  auto view_bindings = *published;
  const auto history
    = PublishCurrentViewHistoryFrameBindings(render_context, publication_state);
  if (!history) {
    RejectCurrentViewPublication(
      render_context, "view history bindings", history.error());
    return false;
  }
  view_bindings.history_frame_slot = *history;
  const auto scene_textures
    = publication_state.scene_texture_bindings_publisher->Publish(
      view_id, scene_renderer.GetSceneTextureBindings());
  if (!scene_textures) {
    RejectCurrentViewPublication(
      render_context, "scene texture bindings", scene_textures.error());
    return false;
  }
  view_bindings.scene_texture_frame_slot = *scene_textures;
  const auto screen_hzb
    = publication_state.screen_hzb_bindings_publisher->Publish(
      view_id, scene_renderer.GetPublishedScreenHzbBindings());
  if (!screen_hzb) {
    RejectCurrentViewPublication(
      render_context, "screen HZB bindings", screen_hzb.error());
    return false;
  }
  view_bindings.screen_hzb_frame_slot = *screen_hzb;

  const auto view_frame_bindings
    = publication_state.view_frame_bindings_publisher->Publish(
      view_id, view_bindings);
  if (!view_frame_bindings) {
    RejectCurrentViewPublication(
      render_context, "view frame bindings", view_frame_bindings.error());
    return false;
  }
  scene_renderer.PublishViewFrameBindings(
    view_id, view_bindings, *view_frame_bindings);

  return WriteCurrentViewConstants(render_context, *gfx, *view_frame_bindings);
}

auto Renderer::PublishCurrentViewPreSceneFrameBindings(
  RenderContext& render_context, graphics::CommandRecorder& recorder,
  SceneRenderer& scene_renderer) -> bool
{
  if (render_context.current_view.view_id == kInvalidViewId) {
    return false;
  }
  auto gfx = GetGraphics();
  if (gfx == nullptr) {
    return false;
  }

  BeginPublicationFrame(
    *gfx, render_context.frame_sequence, render_context.frame_slot);
  auto& publication_state = EnsurePublicationState(*gfx);
  const auto view_id = render_context.current_view.view_id;

  auto view_bindings = ViewFrameBindings {};
  if (const auto prepared_frame = render_context.current_view.prepared_frame;
    prepared_frame != nullptr) {
    const auto draw_frame
      = publication_state.draw_frame_bindings_publisher->Publish(
        view_id, BuildDrawFrameBindings(*prepared_frame));
    if (!draw_frame) {
      RejectCurrentViewPublication(
        render_context, "draw frame bindings", draw_frame.error());
      return false;
    }
    view_bindings.draw_frame_slot = *draw_frame;
  }
  if (!scene_renderer.PrepareExposureDomain(render_context, recorder)) {
    return false;
  }
  view_bindings.debug_frame_slot
    = scene_renderer.PrepareGpuDebugPrimitives(render_context, recorder);
  if (render_context.current_view.frame_exposure) {
    view_bindings.frame_exposure_slot
      = render_context.current_view.frame_exposure->srv_index;
    view_bindings.exposure_status_uav
      = render_context.current_view.frame_exposure->current_state
          ->status_uav_index;
  } else {
    const auto frame_exposure
      = publication_state.frame_exposure_publisher->Publish(
        view_id, FrameExposureData {});
    if (!frame_exposure) {
      RejectCurrentViewPublication(
        render_context, "frame exposure", frame_exposure.error());
      return false;
    }
    view_bindings.frame_exposure_slot = *frame_exposure;
    view_bindings.exposure_status_uav = kInvalidShaderVisibleIndex;
  }
  const auto history
    = PublishCurrentViewHistoryFrameBindings(render_context, publication_state);
  if (!history) {
    RejectCurrentViewPublication(
      render_context, "view history bindings", history.error());
    return false;
  }
  view_bindings.history_frame_slot = *history;

  const auto view_frame_bindings
    = publication_state.view_frame_bindings_publisher->Publish(
      view_id, view_bindings);
  if (!view_frame_bindings) {
    RejectCurrentViewPublication(
      render_context, "view frame bindings", view_frame_bindings.error());
    return false;
  }
  LOG_F(2,
    "view_frame_cpu_pre_scene view={} draw_slot={} color_slot={} "
    "history_slot={} frame_slot={}",
    view_id.get(), view_bindings.draw_frame_slot.get(),
    view_bindings.frame_exposure_slot.get(),
    view_bindings.history_frame_slot.get(), view_frame_bindings->get());
  scene_renderer.PublishViewFrameBindings(
    view_id, view_bindings, *view_frame_bindings);

  return WriteCurrentViewConstants(render_context, *gfx, *view_frame_bindings);
}

auto Renderer::PublishCurrentViewPostSceneFrameBindings(
  RenderContext& render_context, SceneRenderer& scene_renderer) -> bool
{
  if (render_context.current_view.view_id == kInvalidViewId) {
    scene_renderer.InvalidatePublishedViewFrameBindings();
    view_const_cpu_.SetBindlessViewFrameBindingsSlot(
      BindlessViewFrameBindingsSlot {}, ViewConstants::kRenderer);
    return false;
  }
  // Post-scene publication only refreshes scene textures, screen HZB and
  // history; the pre-scene exposure record stays pinned for the frame.
  return RefreshCurrentViewFrameBindings(render_context, scene_renderer);
}

auto Renderer::ResetPublicationState() -> void { publication_state_.reset(); }

auto Renderer::SetShaderDebugMode(const ShaderDebugMode mode) noexcept -> void
{
  diagnostics_service_->SetShaderDebugMode(mode);
}

auto Renderer::SetRenderMode(const RenderMode mode) noexcept -> void
{
  render_mode_ = mode;
}

auto Renderer::GetRenderMode() const noexcept -> RenderMode
{
  return render_mode_;
}

auto Renderer::SetWireframeColor(const graphics::Color& color) noexcept -> void
{
  wireframe_color_ = color;
}

auto Renderer::GetWireframeColor() const noexcept -> const graphics::Color&
{
  return wireframe_color_;
}

auto Renderer::SetGroundGridConfig(const GroundGridConfig& config) noexcept
  -> void
{
  ground_grid_config_ = config;
}

auto Renderer::GetShaderDebugMode() const noexcept -> ShaderDebugMode
{
  return diagnostics_service_->GetShaderDebugMode();
}

auto Renderer::GetDiagnosticsService() noexcept -> DiagnosticsService&
{
  return *diagnostics_service_;
}

auto Renderer::GetDiagnosticsService() const noexcept
  -> const DiagnosticsService&
{
  return *diagnostics_service_;
}

auto Renderer::GetLastEnvironmentLightingState() const noexcept
  -> EnvironmentLightingState
{
  return scene_renderer_ != nullptr
    ? scene_renderer_->GetLastEnvironmentLightingState()
    : EnvironmentLightingState {};
}

auto Renderer::InspectSkyLight(const scene::Scene& scene) const
  -> SkyLightRuntimeState
{
  return scene_renderer_ ? scene_renderer_->InspectSkyLight(scene)
                         : SkyLightRuntimeState {};
}

auto Renderer::OnFrameStart(observer_ptr<engine::FrameContext> context) -> void
{
  profiling::CpuProfileScope frame_scope(
    "Vortex.OnFrameStart", profiling::ProfileCategory::kPass);

  resolved_views_.clear();
  {
    std::scoped_lock lock(composition_mutex_);
    pending_compositions_.clear();
    next_composition_sequence_in_frame_ = 0;
  }
  {
    std::unique_lock lock(view_state_mutex_);
    view_ready_states_.clear();
    held_published_views_.clear();
  }

  if (context == nullptr) {
    return;
  }

  frame_slot_ = context->GetFrameSlot();
  frame_seq_num_ = context->GetFrameSequenceNumber();
  deformation_history_cache_->BeginFrame(frame_seq_num_,
    observer_ptr<const scene::Scene> { context->GetScene().get() });
  previous_view_history_cache_->BeginFrame(frame_seq_num_,
    observer_ptr<const scene::Scene> { context->GetScene().get() });
  const auto dt = context->GetModuleTimingData().game_delta_time;
  const auto dt_seconds
    = std::chrono::duration_cast<std::chrono::duration<float>>(dt.get())
        .count();
  CHECK_F(std::isfinite(dt_seconds) && dt_seconds >= 0.0F,
    "Frame delta time must be finite and nonnegative");
  last_frame_dt_seconds_ = dt_seconds;
  if (gpu_timeline_profiler_) {
    gpu_timeline_profiler_->OnFrameStart(context->GetFrameSequenceNumber());
  }
  if (diagnostics_service_) {
    diagnostics_service_->BeginFrame(context->GetFrameSequenceNumber());
    diagnostics_service_->SyncGpuTimelineDiagnostics();
  }

  const auto tag = internal::RendererTagFactory::Get();
  if (uploader_) {
    uploader_->OnFrameStart(
      tag, context->GetFrameSequenceNumber(), frame_slot_);
  }
  if (inline_transfers_) {
    inline_transfers_->OnFrameStart(
      tag, context->GetFrameSequenceNumber(), frame_slot_);
  }
  BeginResidencyFrame();
  lighting_allocation_budget_->SetTotalLimit(GetLightingMemoryLimit());

  if (scene_renderer_) {
    scene_renderer_->OnFrameStart(*context);
    scene_renderer_started_frame_ = context->GetFrameSequenceNumber();
  }
}

auto Renderer::OnTransformPropagation(
  observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  if (context != nullptr) {
    if (auto scene = context->GetScene()) {
      PrepareSceneForDrawing(*scene);
    }
  }
  co_return;
}

auto Renderer::OnPreRender(observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  if (context != nullptr) {
    co_await DispatchSceneRendererPreRender(context);
  }
  co_return;
}

auto Renderer::OnRender(observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  if (context != nullptr) {
    co_await DispatchSceneRendererRender(context);
  }
  co_return;
}

auto Renderer::OnCompositing(observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  const auto finalize_gpu_timestamps
    = oxygen::ScopeGuard { [this] noexcept -> void {
        if (gpu_timeline_profiler_) {
          gpu_timeline_profiler_->OnFrameRecordTailResolve();
        }
      } };

  if (context != nullptr) {
    co_await DispatchSceneRendererCompositing(context);
  }

  if (context != nullptr) {
    ComposeSurfaceLayers();
  }

  if (context == nullptr) {
    std::scoped_lock lock(composition_mutex_);
    pending_compositions_.clear();
    co_return;
  }

  std::vector<PendingComposition> submissions;
  {
    std::scoped_lock lock(composition_mutex_);
    if (pending_compositions_.empty()) {
      co_return;
    }
    submissions = std::move(pending_compositions_);
    pending_compositions_.clear();
  }

  std::ranges::stable_sort(submissions,
    [](const PendingComposition& lhs, const PendingComposition& rhs) -> bool {
      return lhs.sequence_in_frame < rhs.sequence_in_frame;
    });

  auto gfx = GetGraphics();
  CHECK_F(static_cast<bool>(gfx), "Graphics required for compositing");
  auto& scene_renderer = EnsureSceneRenderer();

  if (!compositing_pass_) {
    compositing_pass_config_
      = std::make_shared<internal::CompositingPassConfig>();
    compositing_pass_config_->debug_name = "VortexCompositingPass";
    compositing_pass_ = std::make_shared<internal::CompositingPass>(
      compositing_pass_config_, *this);
  }

  const auto has_work = std::ranges::any_of(
    submissions, [](const PendingComposition& pending) -> bool {
      return !pending.submission.tasks.empty()
        || !pending.submission.surface_overlays.empty();
    });
  if (!has_work) {
    co_return;
  }

  // One recorder composes every surface, so the submission count does not
  // grow with the number of surfaces. Backbuffers reach their final present
  // state once, after the last composition that targets them.
  const auto queue_key = gfx->QueueKeyFor(graphics::QueueRole::kGraphics);
  auto recorder_ptr
    = gfx->AcquireCommandRecorder(queue_key, "Vortex Renderer Compositing");
  CHECK_F(
    static_cast<bool>(recorder_ptr), "Compositing recorder acquisition failed");
  diagnostics_service_->AttachGpuTimelineCollector(*recorder_ptr);
  auto& recorder = *recorder_ptr;
  auto present_backbuffers = std::vector<graphics::Texture*> {};

  for (const auto& pending : submissions) {
    const auto& payload = pending.submission;
    if (payload.tasks.empty() && payload.surface_overlays.empty()) {
      continue;
    }

    CHECK_F(static_cast<bool>(payload.composite_target),
      "Compositing requires a target framebuffer");

    auto& target_fb = *payload.composite_target;
    TrackCompositionFramebuffer(recorder, target_fb);

    const auto& fb_desc = target_fb.GetDescriptor();
    CHECK_F(!fb_desc.color_attachments.empty(),
      "Compositing requires a color attachment");
    CHECK_F(static_cast<bool>(fb_desc.color_attachments.front().texture),
      "Compositing target missing color texture");
    auto& backbuffer = *fb_desc.color_attachments.front().texture;

    RenderContext comp_context {};
    comp_context.SetRenderer(this, gfx.get());
    comp_context.pass_target = observer_ptr { payload.composite_target.get() };
    comp_context.frame_slot = frame_slot_;
    comp_context.frame_sequence = frame_seq_num_;

    const auto resolve_composition_source
      = [&](const ViewId view_id) -> std::shared_ptr<graphics::Texture> {
      if (view_id == scene_renderer.GetPublishedViewId()) {
        if (scene_renderer.IsPublishedViewPostProcessed()) {
          auto post_processed = ResolveViewOutputTexture(*context, view_id);
          if (post_processed) {
            DLOG_F(2,
              "Vortex compositing source for view {}: '{}' (post-process "
              "composite source)",
              view_id.get(), post_processed->GetDescriptor().debug_name);
            return post_processed;
          }
          LOG_F(WARNING,
            "Vortex compositing source for published view {} is missing the "
            "post-process composite source despite a live Stage 22 frame slot",
            view_id.get());
        }

        const auto& resolved_scene_color
          = scene_renderer.GetResolvedSceneColorTexture();
        if (resolved_scene_color) {
          DLOG_F(1,
            "Vortex compositing source for view {}: '{}' (resolved scene-color "
            "artifact)",
            view_id.get(), resolved_scene_color->GetDescriptor().debug_name);
          return resolved_scene_color;
        }
        auto fallback = ResolveViewOutputTexture(*context, view_id);
        if (fallback) {
          const auto feature_spec = ResolveViewFeatureProfileSpec(
            ResolvePublishedRuntimeFeatureProfile(view_id));
          if (feature_spec.requires_color_output) {
            LOG_F(WARNING,
              "Vortex compositing source for published view {} is missing the "
              "resolved scene-color artifact; falling back to published "
              "composite source '{}'",
              view_id.get(), fallback->GetDescriptor().debug_name);
          } else {
            DLOG_F(1,
              "Vortex compositing source for reduced published view {}: '{}' "
              "(published composite source)",
              view_id.get(), fallback->GetDescriptor().debug_name);
          }
          return fallback;
        }
        LOG_F(ERROR,
          "Vortex compositing source for published view {} is missing both "
          "the resolved scene-color artifact and the published composite "
          "source",
          view_id.get());
        return {};
      }
      auto source = ResolveViewOutputTexture(*context, view_id);
      if (source) {
        DLOG_F(1,
          "Vortex compositing source for view {}: '{}' (published composite "
          "source)",
          view_id.get(), source->GetDescriptor().debug_name);
      }
      return source;
    };

    for (const auto& task : payload.tasks) {
      graphics::GpuEventScope task_scope(recorder,
        gpu_work::kCompositingTaskLabel,
        profiling::ProfileGranularity::kTelemetry,
        profiling::ProfileCategory::kPass,
        profiling::Vars(
          profiling::Var("label", FormatCompositingTaskScopeLabel(task))));

      auto source_view = kInvalidViewId;
      if (task.type == CompositingTaskType::kCopy) {
        source_view = task.copy.source_view_id;
      } else if (task.type == CompositingTaskType::kBlend) {
        source_view = task.blend.source_view_id;
      }
      const auto status = source_view != kInvalidViewId
        ? scene_renderer.InspectViewRenderStatus(source_view)
        : std::nullopt;
      compositing_pass_config_->failed_view = status
        && status->frame_sequence == comp_context.frame_sequence
        && status->state == ViewRenderState::kFailed;
      compositing_pass_config_->lighting_frame_slot = status
          && status->frame_sequence == comp_context.frame_sequence
          && status->state == ViewRenderState::kSubmitted
          && !status->output_checks_lighting
        ? scene_renderer.ResolveViewLightingFrameSlot(source_view)
        : kInvalidShaderVisibleIndex;
      if (compositing_pass_config_->failed_view) {
        compositing_pass_config_->source_texture.reset();
        compositing_pass_config_->fill_color.reset();
        compositing_pass_config_->viewport
          = task.type == CompositingTaskType::kCopy ? task.copy.viewport
                                                    : task.blend.viewport;
        compositing_pass_config_->alpha = 1.0F;
        co_await compositing_pass_->PrepareResources(comp_context, recorder);
        co_await compositing_pass_->Execute(comp_context, recorder);
        continue;
      }

      compositing_pass_config_->fill_color.reset();
      switch (task.type) {
      case CompositingTaskType::kCopy: {
        auto source = resolve_composition_source(task.copy.source_view_id);
        if (!source) {
          continue;
        }

        TrackCompositionSourceTexture(
          gfx->GetResourceRegistry(), recorder, *source);
        if (compositing_pass_config_->lighting_frame_slot.IsValid()
          || source->GetDescriptor().format
            != backbuffer.GetDescriptor().format) {
          compositing_pass_config_->source_texture = source;
          compositing_pass_config_->viewport = task.copy.viewport;
          compositing_pass_config_->alpha = 1.0F;
          co_await compositing_pass_->PrepareResources(comp_context, recorder);
          co_await compositing_pass_->Execute(comp_context, recorder);
          break;
        }

        CopyTextureToRegion(recorder, *source, backbuffer, task.copy.viewport);
        break;
      }
      case CompositingTaskType::kBlend: {
        auto source = resolve_composition_source(task.blend.source_view_id);
        if (!source) {
          continue;
        }

        TrackCompositionSourceTexture(
          gfx->GetResourceRegistry(), recorder, *source);
        compositing_pass_config_->source_texture = source;
        compositing_pass_config_->viewport = task.blend.viewport;
        compositing_pass_config_->alpha = task.blend.alpha;
        co_await compositing_pass_->PrepareResources(comp_context, recorder);
        co_await compositing_pass_->Execute(comp_context, recorder);
        break;
      }
      case CompositingTaskType::kBlendTexture: {
        if (!task.texture_blend.source_texture) {
          continue;
        }

        TrackCompositionSourceTexture(gfx->GetResourceRegistry(), recorder,
          *task.texture_blend.source_texture);
        compositing_pass_config_->source_texture
          = task.texture_blend.source_texture;
        compositing_pass_config_->viewport = task.texture_blend.viewport;
        compositing_pass_config_->alpha = task.texture_blend.alpha;
        co_await compositing_pass_->PrepareResources(comp_context, recorder);
        co_await compositing_pass_->Execute(comp_context, recorder);
        break;
      }
      case CompositingTaskType::kFill: {
        compositing_pass_config_->source_texture.reset();
        compositing_pass_config_->fill_color = task.fill.color;
        compositing_pass_config_->viewport = task.fill.viewport;
        compositing_pass_config_->alpha = 1.0F;
        co_await compositing_pass_->PrepareResources(comp_context, recorder);
        co_await compositing_pass_->Execute(comp_context, recorder);
        compositing_pass_config_->fill_color.reset();
        break;
      }
      case CompositingTaskType::kTaa:
      default:
        DLOG_F(1, "Skip compositing: task type not implemented");
        break;
      }
    }

    for (const auto& overlay : payload.surface_overlays) {
      if (!overlay.record) {
        continue;
      }
      graphics::GpuEventScope overlay_scope(recorder,
        gpu_work::kSurfaceOverlayLabel,
        profiling::ProfileGranularity::kTelemetry,
        profiling::ProfileCategory::kPass,
        profiling::Vars(profiling::Var("label", overlay.debug_name)));
      overlay.record(recorder);
    }

    DispatchViewExtensionsOnPostComposition(
      *context, payload.surface_id, target_fb, recorder);

    if (std::ranges::find(present_backbuffers, &backbuffer)
      == present_backbuffers.end()) {
      present_backbuffers.push_back(&backbuffer);
    }

    if (pending.target_surface) {
      const auto surfaces = context->GetSurfaces();
      for (size_t i = 0; i < surfaces.size(); ++i) {
        if (surfaces.at(i).get() == pending.target_surface.get()) {
          context->SetSurfacePresentable(i, true);
          break;
        }
      }
    }
  }

  for (auto* backbuffer : present_backbuffers) {
    recorder.RequireResourceStateFinal(
      *backbuffer, graphics::ResourceStates::kPresent);
  }
  recorder.FlushBarriers();

  co_return;
}

auto Renderer::OnFrameEnd(observer_ptr<engine::FrameContext> context) -> void
{
  // Offscreen inside-frame sessions do not pass through OnCompositing.
  if (gpu_timeline_profiler_) {
    gpu_timeline_profiler_->OnFrameRecordTailResolve();
  }
  if (context != nullptr && scene_renderer_ != nullptr
    && scene_renderer_started_frame_ == context->GetFrameSequenceNumber()) {
    scene_renderer_->OnFrameEnd(*context);
    scene_renderer_started_frame_ = frame::SequenceNumber {};
  }
  if (diagnostics_service_ != nullptr) {
    diagnostics_service_->EndFrame();
  }
  deformation_history_cache_->EndFrame();
  previous_view_history_cache_->EndFrame();
  resolved_views_.clear();
}

auto Renderer::GetRuntimeMotionProducerModule() const noexcept
  -> observer_ptr<scenesync::RuntimeMotionProducerModule>
{
  if (engine_ == nullptr) {
    return nullptr;
  }
  if (const auto module
    = engine_->GetModule<scenesync::RuntimeMotionProducerModule>();
    module.has_value()) {
    return observer_ptr<scenesync::RuntimeMotionProducerModule> {
      &module->get()
    };
  }
  return nullptr;
}

auto Renderer::RegisterViewRenderGraph(
  ViewId view_id, RenderGraphFactory factory, ResolvedView view) -> void
{
  std::unique_lock lock(view_registration_mutex_);
  render_graphs_.insert_or_assign(view_id, std::move(factory));
  resolved_views_.insert_or_assign(view_id, view);
}

auto Renderer::RegisterResolvedView(ViewId view_id, ResolvedView view) -> void
{
  std::unique_lock lock(view_registration_mutex_);
  resolved_views_.insert_or_assign(view_id, view);
}

auto Renderer::PublishRuntimeCompositionView(
  engine::FrameContext& frame_context, const RuntimeViewPublishInput& input,
  const std::optional<ShadingMode> shading_mode_override) -> ViewId
{
  const auto& composition_view = input.composition_view;
  CHECK_F(composition_view.id != kInvalidViewId,
    "Renderer::PublishRuntimeCompositionView requires a valid intent view id");

  auto render_target = input.render_target;
  auto composite_source = input.composite_source;
  if (render_target == nullptr) {
    render_target = composite_source;
  }
  if (composite_source == nullptr) {
    composite_source = render_target;
  }

  CHECK_NOTNULL_F(render_target.get(),
    "Renderer::PublishRuntimeCompositionView requires a render_target or "
    "composite_source framebuffer");
  CHECK_NOTNULL_F(composite_source.get(),
    "Renderer::PublishRuntimeCompositionView requires a composite_source or "
    "render_target framebuffer");

  const auto previous_published_view_id
    = ResolvePublishedRuntimeViewId(composition_view.id);
  auto resolved_exposure_view_id = previous_published_view_id != kInvalidViewId
    ? previous_published_view_id
    : kInvalidViewId;
  if (composition_view.exposure_source_view_id != kInvalidViewId
    && composition_view.exposure_source_view_id != composition_view.id) {
    resolved_exposure_view_id
      = ResolvePublishedRuntimeViewId(composition_view.exposure_source_view_id);
    if (resolved_exposure_view_id == kInvalidViewId) {
      LOG_F(ERROR,
        "Exposure source intent view {} is not registered; view {} "
        "publication rejected",
        composition_view.exposure_source_view_id, composition_view.id);
      return kInvalidViewId;
    }
  }

  // Fixed cameras render at their content size; composition adds the bars.
  const auto target_viewport = composition_view.view.viewport;
  const auto content_viewport = composition_view.camera.has_value()
    ? ResolveCameraContentRect(*composition_view.camera, target_viewport)
    : target_viewport;
  engine::ViewContext view_context {};
  view_context.view = composition_view.view;
  if (!IsSameRect(content_viewport, target_viewport)) {
    const auto extent = ResolveFramebufferExtent(*render_target);
    if (!extent.has_value()
      || static_cast<float>(extent->x) != content_viewport.width
      || static_cast<float>(extent->y) != content_viewport.height) {
      LOG_F(ERROR,
        "View {} frames a {}x{} camera image but its render target is not "
        "that size; publication rejected",
        composition_view.id, content_viewport.width, content_viewport.height);
      return kInvalidViewId;
    }
    view_context.view.viewport = target_viewport;
    view_context.view.viewport.width = content_viewport.width;
    view_context.view.viewport.height = content_viewport.height;
    view_context.view.scissor = ToScissors(view_context.view.viewport);
  }
  view_context.metadata = {
    .name = std::string(composition_view.name),
    .purpose
    = composition_view.view_kind == CompositionView::ViewKind::kCompositionOnly
      ? "overlay"
      : "scene",
    .is_scene_view
    = composition_view.view_kind != CompositionView::ViewKind::kCompositionOnly,
    .with_atmosphere = composition_view.with_atmosphere,
    .with_height_fog = composition_view.with_height_fog,
    .with_local_fog = composition_view.with_local_fog,
    .exposure_view_id = resolved_exposure_view_id,
  };
  view_context.render_target = render_target;
  view_context.composite_source = composite_source;

  const auto view_context_viewport = view_context.view.viewport;
  const auto view_context_scissor = view_context.view.scissor;
  const auto published_view_id = UpsertPublishedRuntimeView(frame_context,
    composition_view.id, std::move(view_context),
    shading_mode_override.has_value() ? shading_mode_override
                                      : composition_view.shading_mode,
    composition_view.force_wireframe
      ? std::optional<RenderMode> { RenderMode::kWireframe }
      : composition_view.render_settings.render_mode,
    composition_view.view_state_handle, composition_view.view_kind,
    composition_view.feature_profile, composition_view.feature_mask,
    composition_view.produced_aux_outputs,
    composition_view.consumed_aux_outputs, std::string(composition_view.name),
    composition_view.render_settings.exposure,
    composition_view.render_settings.shader_debug_mode);

  if (published_view_id == kInvalidViewId) {
    return kInvalidViewId;
  }

  const auto camera_identity = composition_view.camera
    ? std::optional { composition_view.camera->GetHandle() }
    : std::nullopt;
  bool camera_changed = false;
  {
    std::unique_lock state_lock(view_state_mutex_);
    auto& state = published_runtime_views_by_intent_.at(composition_view.id);
    camera_changed
      = state.camera_observed && state.camera_identity != camera_identity;
    state.camera_observed = true;
    state.camera_identity = camera_identity;
    state.framing_target = target_viewport;
    state.framing_content = content_viewport;
    state.outline = composition_view.outline;
    state.overlay = composition_view.overlay;
  }
  if (camera_changed
    && composition_view.view_state_handle
      != CompositionView::kInvalidViewStateHandle) {
    std::ignore = NotifyViewDiscontinuity(
      composition_view.view_state_handle, ViewDiscontinuity::kCameraCut);
  }

  if (composition_view.camera.has_value()) {
    auto camera_node = composition_view.camera.value();
    auto resolver = SceneCameraViewResolver {
      [camera_node](const ViewId& /*view_id*/) -> oxygen::scene::SceneNode {
        return camera_node;
      },
      view_context_viewport,
      view_context_scissor,
    };
    RegisterResolvedView(published_view_id, resolver(published_view_id));
  }

  return published_view_id;
}

auto Renderer::UpsertPublishedRuntimeView(engine::FrameContext& frame_context,
  const ViewId intent_view_id, engine::ViewContext view,
  const std::optional<ShadingMode> shading_mode_override,
  const std::optional<RenderMode> render_mode_override,
  const CompositionView::ViewStateHandle view_state_handle,
  const CompositionView::ViewKind view_kind,
  const CompositionView::ViewFeatureProfile feature_profile,
  const CompositionView::ViewFeatureMask feature_mask,
  std::vector<CompositionView::AuxOutputDesc> produced_aux_outputs,
  std::vector<CompositionView::AuxInputDesc> consumed_aux_outputs,
  std::string debug_name,
  std::optional<scene::ExposureSettings> exposure_override,
  const std::optional<ShaderDebugMode> shader_debug_mode_override) -> ViewId
{
  CHECK_F(intent_view_id != kInvalidViewId,
    "Renderer::UpsertPublishedRuntimeView requires a valid intent view id");

  auto inherited_exposure = scene::ExposureSettings {};
  if (const auto scene = frame_context.GetScene();
    scene && scene->GetEnvironment()) {
    if (const auto post = scene->GetEnvironment()
          ->TryGetSystem<scene::environment::PostProcessVolume>()) {
      inherited_exposure = post->GetExposureSettings();
    }
  }
  std::unique_lock state_lock(view_state_mutex_);
  const auto existing = published_runtime_views_by_intent_.find(intent_view_id);
  const auto existing_id = existing != published_runtime_views_by_intent_.end()
    ? existing->second.published_view_id
    : kInvalidViewId;
  const auto source = view.metadata.exposure_view_id != existing_id
    ? view.metadata.exposure_view_id
    : kInvalidViewId;
  if (source != kInvalidViewId) {
    const auto* root = ResolvePublishedExposureRootLocked(source, existing_id);
    if (!root || view_state_handle == CompositionView::kInvalidViewStateHandle
      || root->view_state_handle == CompositionView::kInvalidViewStateHandle) {
      LOG_F(ERROR,
        "Invalid exposure source {} for intent view {}: unknown "
        "source, cycle or stateless participant; publication rejected",
        source, intent_view_id);
      return kInvalidViewId;
    }
  }
  if (view_state_handle != CompositionView::kInvalidViewStateHandle) {
    for (const auto& [other_intent, other] :
      published_runtime_views_by_intent_) {
      if (other_intent != intent_view_id
        && other.view_state_handle == view_state_handle) {
        LOG_F(ERROR,
          "View state {} already belongs to intent view {}; "
          "publication of {} rejected",
          view_state_handle, other_intent, intent_view_id);
        return kInvalidViewId;
      }
    }
  } else if (existing_id != kInvalidViewId
    && std::ranges::any_of(published_runtime_views_by_intent_,
      [existing_id](const auto& item) -> auto {
        return item.second.exposure_source_view_id == existing_id;
      })) {
    LOG_F(ERROR,
      "Exposure source intent view {} cannot become stateless "
      "while registered consumers depend on it",
      intent_view_id);
    return kInvalidViewId;
  }
  if (const auto it = published_runtime_views_by_intent_.find(intent_view_id);
    it != published_runtime_views_by_intent_.end()) {
    const auto old_handle = it->second.view_state_handle;
    const auto published = it->second.published_view_id;
    frame_context.UpdateView(it->second.published_view_id, std::move(view));
    it->second.last_seen_frame = frame_context.GetFrameSequenceNumber();
    it->second.shading_mode_override = shading_mode_override;
    it->second.render_mode_override = render_mode_override;
    it->second.shader_debug_mode_override = shader_debug_mode_override;
    it->second.view_state_handle = view_state_handle;
    it->second.view_kind = view_kind;
    it->second.feature_profile = feature_profile;
    it->second.feature_mask = feature_mask;
    it->second.produced_aux_outputs = std::move(produced_aux_outputs);
    it->second.consumed_aux_outputs = std::move(consumed_aux_outputs);
    it->second.debug_name = std::move(debug_name);
    it->second.exposure_override = std::move(exposure_override);
    it->second.inherited_exposure = std::move(inherited_exposure);
    if (old_handle != view_state_handle || source != kInvalidViewId) {
      it->second.pending_source_loss.reset();
    }
    if (old_handle != view_state_handle) {
      it->second.camera_observed = false;
      it->second.camera_identity.reset();
    }
    it->second.pending_exposure_detach = old_handle == view_state_handle
      && source == kInvalidViewId
      && (it->second.pending_exposure_detach
        || it->second.exposure_source_view_id != kInvalidViewId);
    it->second.exposure_source_view_id = source;
    state_lock.unlock();
    if (old_handle != view_state_handle) {
      // Service retirement re-enters the transition registry. GPU/frame leases
      // remain owned by their readers while the old lifetime is retired.
      if (scene_renderer_) {
        scene_renderer_->RemoveViewState(published, old_handle);
      } else {
        RetireExposureTransitions(old_handle);
      }
    }
    return published;
  }

  const auto published_view_id = frame_context.RegisterView(std::move(view));
  published_runtime_views_by_intent_[intent_view_id]
    = PublishedRuntimeViewState {
        .published_view_id = published_view_id,
        .last_seen_frame = frame_context.GetFrameSequenceNumber(),
        .shading_mode_override = shading_mode_override,
        .render_mode_override = render_mode_override,
        .shader_debug_mode_override = shader_debug_mode_override,
        .view_state_handle = view_state_handle,
        .view_kind = view_kind,
        .feature_profile = feature_profile,
        .feature_mask = feature_mask,
        .produced_aux_outputs = std::move(produced_aux_outputs),
        .consumed_aux_outputs = std::move(consumed_aux_outputs),
        .debug_name = std::move(debug_name),
        .exposure_override = std::move(exposure_override),
        .exposure_source_view_id = source,
        .inherited_exposure = std::move(inherited_exposure),
        .pending_source_loss = nullptr,
        .camera_observed = false,
        .camera_identity = std::nullopt,
        .framing_target = {},
        .framing_content = {},
        .outline = nullptr,
        .overlay = nullptr,
        .pending_pick = nullptr,
      };
  return published_view_id;
}

auto Renderer::HoldPublishedRuntimeView(
  engine::FrameContext& frame_context, const ViewId intent_view_id) -> bool
{
  std::unique_lock state_lock(view_state_mutex_);
  const auto it = published_runtime_views_by_intent_.find(intent_view_id);
  if (it == published_runtime_views_by_intent_.end()) {
    return false;
  }
  it->second.last_seen_frame = frame_context.GetFrameSequenceNumber();
  held_published_views_.insert(it->second.published_view_id);
  return true;
}

auto Renderer::ResolvePublishedRuntimeViewId(
  const ViewId intent_view_id) const noexcept -> ViewId
{
  if (intent_view_id == kInvalidViewId) {
    return kInvalidViewId;
  }

  std::shared_lock state_lock(view_state_mutex_);
  if (const auto it = published_runtime_views_by_intent_.find(intent_view_id);
    it != published_runtime_views_by_intent_.end()) {
    return it->second.published_view_id;
  }
  return kInvalidViewId;
}

auto Renderer::RequestPublishedRuntimeViewPick(
  const ViewId intent_view_id, std::shared_ptr<ViewPickRequest> request) -> void
{
  if (request == nullptr) {
    return;
  }
  // Replaced and rejected requests complete after the lock is released.
  auto released = std::shared_ptr<ViewPickRequest> {};
  {
    std::unique_lock state_lock(view_state_mutex_);
    const auto it = published_runtime_views_by_intent_.find(intent_view_id);
    if (it == published_runtime_views_by_intent_.end()) {
      released = std::move(request);
    } else {
      // The rendered image is the content rectangle of the published target.
      const auto& target = it->second.framing_target;
      const auto& content = it->second.framing_content;
      const auto& rect = request->Rect();
      const auto left
        = static_cast<float>(rect.x) - (content.top_left_x - target.top_left_x);
      const auto top
        = static_cast<float>(rect.y) - (content.top_left_y - target.top_left_y);
      const auto right
        = (std::min)(left + static_cast<float>(rect.width), content.width);
      const auto bottom
        = (std::min)(top + static_cast<float>(rect.height), content.height);
      const auto clipped_left = (std::max)(left, 0.0F);
      const auto clipped_top = (std::max)(top, 0.0F);
      if (right <= clipped_left || bottom <= clipped_top) {
        // Entirely on the bars: nothing is rendered there to hit.
        state_lock.unlock();
        request->Complete(ViewPickResult {
          .status = ViewPickResult::Status::kCompleted,
          .hits = {},
          .world_position = std::nullopt,
        });
        return;
      }
      released = std::exchange(it->second.pending_pick,
        std::make_shared<ViewPickRequest>(
          ViewPickRect {
            .x = static_cast<std::uint32_t>(clipped_left),
            .y = static_cast<std::uint32_t>(clipped_top),
            .width = static_cast<std::uint32_t>(right - clipped_left),
            .height = static_cast<std::uint32_t>(bottom - clipped_top),
          },
          [request = std::move(request)](ViewPickResult result) -> void {
            request->Complete(std::move(result));
          }));
    }
  }
  released.reset();
}

auto Renderer::FindPublishedRuntimeViewOutline(
  const ViewId published_view_id) const -> std::shared_ptr<const ViewOutline>
{
  std::shared_lock state_lock(view_state_mutex_);
  for (const auto& [_, state] : published_runtime_views_by_intent_) {
    if (state.published_view_id == published_view_id) {
      return state.outline;
    }
  }
  return nullptr;
}

auto Renderer::FindPublishedRuntimeViewOverlay(
  const ViewId published_view_id) const -> std::shared_ptr<const ViewOverlay>
{
  std::shared_lock state_lock(view_state_mutex_);
  for (const auto& [_, state] : published_runtime_views_by_intent_) {
    if (state.published_view_id == published_view_id) {
      return state.overlay;
    }
  }
  return nullptr;
}

auto Renderer::TakePublishedRuntimeViewPick(const ViewId published_view_id)
  -> std::shared_ptr<ViewPickRequest>
{
  std::unique_lock state_lock(view_state_mutex_);
  for (auto& [_, state] : published_runtime_views_by_intent_) {
    if (state.published_view_id == published_view_id) {
      return std::exchange(state.pending_pick, nullptr);
    }
  }
  return nullptr;
}

auto Renderer::ResolvePublishedRuntimeFraming(const ViewId intent_view_id) const
  -> std::optional<std::pair<ViewPort, ViewPort>>
{
  std::shared_lock state_lock(view_state_mutex_);
  const auto it = published_runtime_views_by_intent_.find(intent_view_id);
  if (it == published_runtime_views_by_intent_.end()
    || !it->second.framing_target.IsValid()
    || IsSameRect(it->second.framing_target, it->second.framing_content)) {
    return std::nullopt;
  }
  return std::pair { it->second.framing_target, it->second.framing_content };
}

auto Renderer::ResolvePublishedExposureRootLocked(ViewId published_view_id,
  const ViewId forbidden) const -> const PublishedRuntimeViewState*
{
  for (std::size_t remaining = published_runtime_views_by_intent_.size();
    remaining > 0U; --remaining) {
    if (published_view_id == forbidden) {
      return nullptr;
    }
    const auto found = std::ranges::find_if(published_runtime_views_by_intent_,
      [published_view_id](const auto& item) -> auto {
        return item.second.published_view_id == published_view_id;
      });
    if (found == published_runtime_views_by_intent_.end()) {
      return nullptr;
    }
    const auto& state = found->second;
    if (state.exposure_source_view_id == kInvalidViewId) {
      return &state;
    }
    published_view_id = state.exposure_source_view_id;
  }
  return nullptr;
}

auto Renderer::ResolveOffscreenExposureSource(const CompositionView& view) const
  -> std::optional<std::pair<ViewId, CompositionView::ViewStateHandle>>
{
  std::shared_lock lock(view_state_mutex_);
  if (view.view_state_handle != CompositionView::kInvalidViewStateHandle
    && std::ranges::any_of(
      published_runtime_views_by_intent_, [&view](const auto& item) -> auto {
        return item.first != view.id
          && item.second.view_state_handle == view.view_state_handle;
      })) {
    return std::nullopt;
  }
  if (view.exposure_source_view_id == kInvalidViewId
    || view.exposure_source_view_id == view.id) {
    return std::pair { view.id, view.view_state_handle };
  }
  if (view.view_state_handle == CompositionView::kInvalidViewStateHandle) {
    return std::nullopt;
  }
  const auto source
    = published_runtime_views_by_intent_.find(view.exposure_source_view_id);
  if (source == published_runtime_views_by_intent_.end()) {
    return std::nullopt;
  }
  const auto* root
    = ResolvePublishedExposureRootLocked(source->second.published_view_id);
  if (!root
    || root->view_state_handle == CompositionView::kInvalidViewStateHandle
    || root->view_state_handle == view.view_state_handle) {
    return std::nullopt;
  }
  return std::pair { root->published_view_id, root->view_state_handle };
}

auto Renderer::GetExposureSourceIntent(const ViewId source_view_id) const
  -> std::optional<ExposureSourceIntent>
{
  const auto default_mode = GetRenderMode();
  const auto default_debug_mode = GetShaderDebugMode();
  std::shared_lock registration_lock(view_registration_mutex_);
  std::shared_lock state_lock(view_state_mutex_);
  const auto* root = ResolvePublishedExposureRootLocked(source_view_id);
  if (!root || root->published_view_id != source_view_id) {
    return std::nullopt;
  }
  const auto view = resolved_views_.find(source_view_id);
  return ExposureSourceIntent {
    .view_id = root->published_view_id,
    .handle = root->view_state_handle,
    .owner = root->view_state_handle,
    .settings = root->exposure_override,
    .camera_ev = view != resolved_views_.end() ? view->second.CameraEv()
                                               : std::optional<float> {},
    .diagnostic
    = ResolveViewExposureUse(
        root->shader_debug_mode_override.value_or(default_debug_mode),
        root->render_mode_override.value_or(default_mode))
        == ViewExposureUse::kUnit
      || root->feature_profile
        == CompositionView::ViewFeatureProfile::kDiagnosticsOnly,
    .source_loss = root->pending_source_loss,
  };
}

auto Renderer::GetRegisteredExposureIntents() const
  -> std::vector<ExposureSourceIntent>
{
  const auto default_mode = GetRenderMode();
  const auto default_debug_mode = GetShaderDebugMode();
  std::shared_lock registration_lock(view_registration_mutex_);
  std::shared_lock state_lock(view_state_mutex_);
  auto intents = std::vector<ExposureSourceIntent> {};
  intents.reserve(published_runtime_views_by_intent_.size());
  for (const auto& [_, state] : published_runtime_views_by_intent_) {
    if (state.view_state_handle == CompositionView::kInvalidViewStateHandle) {
      continue;
    }
    const auto* root
      = ResolvePublishedExposureRootLocked(state.published_view_id);
    CHECK_NOTNULL_F(root);
    const auto view = resolved_views_.find(state.published_view_id);
    intents.push_back({
      .view_id = state.published_view_id,
      .handle = state.view_state_handle,
      .owner = root->view_state_handle,
      .settings = state.exposure_override,
      .camera_ev = view != resolved_views_.end() ? view->second.CameraEv()
                                                 : std::optional<float> {},
      .diagnostic
      = ResolveViewExposureUse(
          state.shader_debug_mode_override.value_or(default_debug_mode),
          state.render_mode_override.value_or(default_mode))
          == ViewExposureUse::kUnit
        || state.feature_profile
          == CompositionView::ViewFeatureProfile::kDiagnosticsOnly,
      .source_loss = state.pending_source_loss,
    });
  }
  return intents;
}

auto Renderer::DetachPublishedRuntimeViewState(const ViewId intent_view_id)
  -> DetachedPublishedRuntimeViewState
{
  if (intent_view_id == kInvalidViewId) {
    return {};
  }
  std::shared_lock registration_lock(view_registration_mutex_);
  std::unique_lock state_lock(view_state_mutex_);
  const auto found = published_runtime_views_by_intent_.find(intent_view_id);
  if (found == published_runtime_views_by_intent_.end()) {
    return {};
  }
  auto detached = DetachedPublishedRuntimeViewState {
    .published_view_id = found->second.published_view_id,
    .view_state_handle = found->second.view_state_handle,
    .source_loss = nullptr,
    .pending_pick = std::move(found->second.pending_pick),
  };
  const auto* root
    = ResolvePublishedExposureRootLocked(detached.published_view_id);
  CHECK_NOTNULL_F(root);
  auto loss = std::make_shared<ExposureSourceLoss>();
  loss->source_view_id = root->published_view_id;
  loss->source_handle = root->view_state_handle;
  loss->source_lifetime
    = root->view_state_handle == CompositionView::kInvalidViewStateHandle
    ? 0U
    : EnsureExposureLifetimeLocked(root->view_state_handle);
  loss->settings = root->exposure_override.value_or(root->inherited_exposure);
  if (const auto camera = resolved_views_.find(root->published_view_id);
    camera != resolved_views_.end()) {
    loss->camera_ev = camera->second.CameraEv();
  }
  if (const auto control = exposure_transitions_.find(root->view_state_handle);
    control != exposure_transitions_.end()) {
    const auto& transition_status = control->second.status;
    if (transition_status.has_value()
      && (transition_status->phase == ExposureTransitionPhase::kQueued
        || transition_status->phase == ExposureTransitionPhase::kRejected)) {
      loss->transition = transition_status->request;
      loss->rejection = transition_status->error;
    }
  }
  // Resolve every affected chain before mutating any edge.
  auto consumers = std::vector<ViewId> {};
  for (const auto& [intent, state] : published_runtime_views_by_intent_) {
    if (intent != intent_view_id
      && !ResolvePublishedExposureRootLocked(
        state.published_view_id, detached.published_view_id)) {
      consumers.push_back(intent);
      loss->consumers.push_back({
        .handle = state.view_state_handle,
        .lifetime = EnsureExposureLifetimeLocked(state.view_state_handle),
      });
    }
  }
  for (const auto consumer : consumers) {
    auto& state = published_runtime_views_by_intent_.at(consumer);
    state.exposure_source_view_id = kInvalidViewId;
    state.pending_exposure_detach = false;
    state.pending_source_loss = loss;
    LOG_F(WARNING,
      "Exposure source for intent view {} was removed; detaching with gain "
      "continuity",
      consumer);
  }
  if (!consumers.empty()) {
    detached.source_loss = std::move(loss);
  }
  published_runtime_views_by_intent_.erase(found);
  return detached;
}

auto Renderer::RemovePublishedRuntimeView(const ViewId intent_view_id) -> void
{
  const auto detached = DetachPublishedRuntimeViewState(intent_view_id);
  if (detached.published_view_id == kInvalidViewId) {
    return;
  }

  if (scene_renderer_ && detached.source_loss) {
    scene_renderer_->PreserveRemovedExposureSource(detached.source_loss);
  }
  RetireExposureTransitions(detached.view_state_handle);
  if (scene_renderer_) {
    scene_renderer_->RemoveViewState(
      detached.published_view_id, detached.view_state_handle);
  }
  UnregisterViewRenderGraph(detached.published_view_id);
}

auto Renderer::RemovePublishedRuntimeView(
  engine::FrameContext& frame_context, const ViewId intent_view_id) -> void
{
  const auto detached = DetachPublishedRuntimeViewState(intent_view_id);

  if (detached.published_view_id == kInvalidViewId) {
    return;
  }

  frame_context.RemoveView(detached.published_view_id);
  if (scene_renderer_ && detached.source_loss) {
    scene_renderer_->PreserveRemovedExposureSource(detached.source_loss);
  }
  RetireExposureTransitions(detached.view_state_handle);
  if (scene_renderer_) {
    scene_renderer_->RemoveViewState(
      detached.published_view_id, detached.view_state_handle);
  }
  UnregisterViewRenderGraph(detached.published_view_id);
}

auto Renderer::ReleaseOffscreenViewState(const ViewId view_id,
  const CompositionView::ViewStateHandle view_state_handle) -> bool
{
  if (view_id == kInvalidViewId
    || view_state_handle == CompositionView::kInvalidViewStateHandle) {
    return false;
  }
  {
    std::shared_lock lock(view_state_mutex_);
    if (std::ranges::any_of(
          published_runtime_views_by_intent_, [&](const auto& entry) -> auto {
            return entry.second.published_view_id == view_id
              || entry.second.view_state_handle == view_state_handle;
          })) {
      LOG_F(ERROR,
        "Registered views must be removed through their publication owner");
      return false;
    }
  }
  RetireExposureTransitions(view_state_handle);
  if (scene_renderer_) {
    scene_renderer_->RemoveViewState(view_id, view_state_handle);
  }
  UnregisterViewRenderGraph(view_id);
  return true;
}

auto Renderer::PruneStalePublishedRuntimeViews(
  engine::FrameContext& frame_context) -> std::vector<ViewId>
{
  const auto current_frame = frame_context.GetFrameSequenceNumber();
  auto stale_intent_ids = std::vector<ViewId> {};
  auto stale_published_states
    = std::vector<DetachedPublishedRuntimeViewState> {};

  {
    std::unique_lock state_lock(view_state_mutex_);
    auto retained_sources = std::unordered_set<ViewId> {};
    for (const auto& [_, state] : published_runtime_views_by_intent_) {
      if (current_frame - state.last_seen_frame
        > kPublishedRuntimeViewMaxIdleFrames) {
        continue;
      }
      auto source = state.exposure_source_view_id;
      while (
        source != kInvalidViewId && retained_sources.insert(source).second) {
        const auto found
          = std::ranges::find_if(published_runtime_views_by_intent_,
            [source](const auto& item) -> auto {
              return item.second.published_view_id == source;
            });
        CHECK_F(found != published_runtime_views_by_intent_.end(),
          "Registered exposure source must remain resolvable");
        source = found->second.exposure_source_view_id;
      }
    }
    for (auto it = published_runtime_views_by_intent_.begin();
      it != published_runtime_views_by_intent_.end();) {
      if (current_frame - it->second.last_seen_frame
          > kPublishedRuntimeViewMaxIdleFrames
        && !retained_sources.contains(it->second.published_view_id)) {
        stale_intent_ids.push_back(it->first);
        stale_published_states.push_back(DetachedPublishedRuntimeViewState {
          .published_view_id = it->second.published_view_id,
          .view_state_handle = it->second.view_state_handle,
          .source_loss = nullptr,
          .pending_pick = nullptr,
        });
        it = published_runtime_views_by_intent_.erase(it);
      } else {
        ++it;
      }
    }
  }

  for (const auto& stale : stale_published_states) {
    frame_context.RemoveView(stale.published_view_id);
    RetireExposureTransitions(stale.view_state_handle);
    if (scene_renderer_) {
      scene_renderer_->RemoveViewState(
        stale.published_view_id, stale.view_state_handle);
    }
    UnregisterViewRenderGraph(stale.published_view_id);
  }

  return stale_intent_ids;
}

auto Renderer::UnregisterViewRenderGraph(ViewId view_id) -> void
{
  std::unique_lock lock(view_registration_mutex_);
  render_graphs_.erase(view_id);
  resolved_views_.erase(view_id);
}

auto Renderer::RegisterRuntimeComposition(const RuntimeCompositionInput& input)
  -> void
{
  if (input.composite_target == nullptr || input.target_surface == nullptr) {
    return;
  }

  auto submission = CompositionSubmission {};
  submission.composite_target = input.composite_target;
  submission.tasks.reserve(
    input.layers.size() + input.texture_layers.size() + 1U);

  // What no layer covers would show an older frame.
  const auto extent = ResolveFramebufferExtent(*input.composite_target);
  if (extent.has_value() && !IsCovered(*extent, input.layers)) {
    submission.tasks.push_back(CompositingTask::MakeFill(
      ViewPort {
        .top_left_x = 0.0F,
        .top_left_y = 0.0F,
        .width = static_cast<float>(extent->x),
        .height = static_cast<float>(extent->y),
        .min_depth = 0.0F,
        .max_depth = 1.0F,
      },
      graphics::Color { 0.0F, 0.0F, 0.0F, 1.0F }, "Composite Clear"));
  }

  for (const auto& layer : input.layers) {
    if (layer.intent_view_id == kInvalidViewId || layer.opacity <= 0.0F) {
      continue;
    }

    const auto published_view_id
      = ResolvePublishedRuntimeViewId(layer.intent_view_id);
    CHECK_F(published_view_id != kInvalidViewId,
      "Renderer::RegisterRuntimeComposition requires published runtime view "
      "state for intent id {}",
      layer.intent_view_id.get());

    auto viewport = layer.viewport;
    if (const auto framing
      = ResolvePublishedRuntimeFraming(layer.intent_view_id);
      framing.has_value()) {
      // Bars first, then the camera image over its centred content rectangle.
      submission.tasks.push_back(CompositingTask::MakeFill(layer.viewport,
        graphics::Color { 0.0F, 0.0F, 0.0F, std::min(layer.opacity, 1.0F) },
        "Composite Framing Bars"));
      viewport = PlaceContentRect(layer.viewport, *framing);
    }
    if (layer.opacity >= 1.0F) {
      submission.tasks.push_back(
        CompositingTask::MakeCopy(published_view_id, viewport));
    } else {
      submission.tasks.push_back(
        CompositingTask::MakeBlend(published_view_id, viewport, layer.opacity));
    }
  }

  for (const auto& layer : input.texture_layers) {
    if (!layer.source_texture || layer.opacity <= 0.0F) {
      continue;
    }

    submission.tasks.push_back(CompositingTask::MakeTextureBlend(
      layer.source_texture, layer.viewport, layer.opacity, layer.debug_name));
  }

  if (submission.tasks.empty()) {
    return;
  }
  RegisterComposition(std::move(submission), input.target_surface);
}

auto Renderer::RegisterComposition(CompositionSubmission submission,
  std::shared_ptr<graphics::Surface> target_surface) -> void
{
  std::scoped_lock lock(composition_mutex_);
  pending_compositions_.push_back(PendingComposition {
    .submission = std::move(submission),
    .target_surface = std::move(target_surface),
    .sequence_in_frame = next_composition_sequence_in_frame_++,
  });
}

auto Renderer::RegisterViewExtension(ViewExtensionPtr extension) -> void
{
  CHECK_NOTNULL_F(extension.get(), "RegisterViewExtension requires extension");
  std::scoped_lock lock(view_extension_mutex_);
  view_extensions_.push_back(std::move(extension));
}

auto Renderer::RegisterSurfaceLayerSource(
  const CompositionView::SurfaceRouteId surface,
  const observer_ptr<SurfaceLayerSource> source) -> SurfaceLayerToken
{
  return surface_layers_->Register(surface, source);
}

auto Renderer::UnregisterSurfaceLayerSource(const SurfaceLayerToken token)
  -> void
{
  surface_layers_->Unregister(token);
}

auto Renderer::ComposeSurfaceLayers() -> void
{
  // A layer lands on the first composition of its surface this frame; its
  // submission comes after every view layer, so it blends on top.
  auto targets = std::vector<internal::SurfaceLayers::Target> {};
  {
    std::scoped_lock lock(composition_mutex_);
    for (const auto& pending : pending_compositions_) {
      const auto surface_id = pending.submission.surface_id;
      if (std::ranges::any_of(targets,
            [surface_id](const internal::SurfaceLayers::Target& target)
              -> bool { return target.surface_id == surface_id; })) {
        continue;
      }
      targets.push_back(internal::SurfaceLayers::Target {
        .surface_id = surface_id,
        .composite_target = pending.submission.composite_target,
        .target_surface = pending.target_surface,
      });
    }
  }
  if (targets.empty()) {
    return;
  }

  for (auto& layer : surface_layers_->Record(*this, targets)) {
    RegisterComposition(
      std::move(layer.submission), std::move(layer.target_surface));
  }
}

auto Renderer::ForSinglePassHarness() -> SinglePassHarnessFacade
{
  return SinglePassHarnessFacade(*this);
}

auto Renderer::ForRenderGraphHarness() -> RenderGraphHarnessFacade
{
  return RenderGraphHarnessFacade(*this);
}

auto Renderer::ForOffscreenScene() -> OffscreenSceneFacade
{
  return OffscreenSceneFacade(*this);
}

auto Renderer::GetStats() const noexcept -> Stats { return {}; }

auto Renderer::ResetStats() noexcept -> void { }

auto Renderer::IsViewReady(const ViewId view_id) const -> bool
{
  std::shared_lock lock(view_state_mutex_);
  const auto it = view_ready_states_.find(view_id);
  return it != view_ready_states_.end() && it->second;
}

auto Renderer::GetGraphics() -> std::shared_ptr<Graphics>
{
  return gfx_weak_.lock();
}

auto Renderer::GetLocalFogEnabled() const noexcept -> bool
{
  if (console_ != nullptr) {
    auto value = true;
    if (console_->TryGetCVarValue<bool>(kCVarVortexLocalFogEnabled, value)) {
      return value;
    }
  }
  return true;
}

auto Renderer::GetLocalFogGlobalStartDistanceMeters() const noexcept -> float
{
  if (console_ != nullptr) {
    double value = kLocalFogStartDistanceRange.fallback;
    if (console_->TryGetCVarValue<double>(
          kCVarVortexLocalFogGlobalStartDistance, value)) {
      return static_cast<float>(
        std::max(kLocalFogStartDistanceRange.min, value));
    }
  }
  return static_cast<float>(kLocalFogStartDistanceRange.fallback);
}

auto Renderer::GetLocalFogRenderIntoVolumetricFog() const noexcept -> bool
{
  if (console_ != nullptr) {
    auto value = true;
    if (console_->TryGetCVarValue<bool>(
          kCVarVortexLocalFogRenderIntoVolumetricFog, value)) {
      return value;
    }
  }
  return true;
}

auto Renderer::GetLocalFogMaxDensityIntoVolumetricFog() const noexcept -> float
{
  if (console_ != nullptr) {
    double value = kLocalFogMaxDensityRange.fallback;
    if (console_->TryGetCVarValue<double>(
          kCVarVortexLocalFogMaxDensityIntoVolumetricFog, value)) {
      return static_cast<float>(std::max(kLocalFogMaxDensityRange.min, value));
    }
  }
  return static_cast<float>(kLocalFogMaxDensityRange.fallback);
}

auto Renderer::GetVolumetricFogDirectionalShadowsEnabled() const noexcept
  -> bool
{
  if (console_ != nullptr) {
    auto value = true;
    if (console_->TryGetCVarValue<bool>(
          kCVarVortexVolumetricFogDirectionalShadows, value)) {
      return value;
    }
  }
  return true;
}

auto Renderer::GetVolumetricFogTemporalReprojectionEnabled() const noexcept
  -> bool
{
  if (console_ != nullptr) {
    auto value = true;
    if (console_->TryGetCVarValue<bool>(
          kCVarVortexVolumetricFogTemporalReprojection, value)) {
      return value;
    }
  }
  return true;
}

auto Renderer::GetVolumetricFogJitterEnabled() const noexcept -> bool
{
  if (console_ != nullptr) {
    auto value = true;
    if (console_->TryGetCVarValue<bool>(
          kCVarVortexVolumetricFogJitter, value)) {
      return value;
    }
  }
  return true;
}

auto Renderer::GetVolumetricFogHistoryMissSupersampleCount() const noexcept
  -> std::uint32_t
{
  if (console_ != nullptr) {
    auto value = std::int64_t { 4 };
    if (console_->TryGetCVarValue<int64_t>(
          kCVarVortexVolumetricFogHistoryMissSupersampleCount, value)) {
      return static_cast<std::uint32_t>(std::clamp<std::int64_t>(value, 1, 16));
    }
  }
  return 4U;
}

auto Renderer::GetLocalFogTilePixelSize() const noexcept -> std::uint32_t
{
  if (console_ != nullptr) {
    auto value = kLocalFogTilePixelSizeRange.fallback;
    if (console_->TryGetCVarValue<int64_t>(
          kCVarVortexLocalFogTilePixelSize, value)) {
      return static_cast<std::uint32_t>(std::clamp<std::int64_t>(value,
        kLocalFogTilePixelSizeRange.min, kLocalFogTilePixelSizeRange.max));
    }
  }
  return static_cast<std::uint32_t>(kLocalFogTilePixelSizeRange.fallback);
}

auto Renderer::GetLocalFogTileMaxInstanceCount() const noexcept -> std::uint32_t
{
  if (console_ != nullptr) {
    auto value = kLocalFogTileMaxInstanceRange.fallback;
    if (console_->TryGetCVarValue<int64_t>(
          kCVarVortexLocalFogTileMaxInstanceCount, value)) {
      return static_cast<std::uint32_t>(std::clamp<std::int64_t>(value,
        kLocalFogTileMaxInstanceRange.min, kLocalFogTileMaxInstanceRange.max));
    }
  }
  return static_cast<std::uint32_t>(kLocalFogTileMaxInstanceRange.fallback);
}

auto Renderer::GetLocalFogUseHzb() const noexcept -> bool
{
  if (console_ != nullptr) {
    bool value = true;
    if (console_->TryGetCVarValue<bool>(kCVarVortexLocalFogUseHzb, value)) {
      return value;
    }
  }
  return true;
}

auto Renderer::GetAerialPerspectiveLutWidth() const noexcept -> std::uint32_t
{
  if (console_ != nullptr) {
    auto value = kAerialLutWidthRange.fallback;
    if (console_->TryGetCVarValue<int64_t>(
          kCVarVortexAerialPerspectiveLutWidth, value)) {
      return static_cast<std::uint32_t>(std::clamp<std::int64_t>(
        value, kAerialLutWidthRange.min, kAerialLutWidthRange.max));
    }
  }
  return static_cast<std::uint32_t>(kAerialLutWidthRange.fallback);
}

auto Renderer::GetAerialPerspectiveLutDepthResolution() const noexcept
  -> std::uint32_t
{
  if (console_ != nullptr) {
    auto value = kAerialLutDepthResolutionRange.fallback;
    if (console_->TryGetCVarValue<int64_t>(
          kCVarVortexAerialPerspectiveLutDepthResolution, value)) {
      return static_cast<std::uint32_t>(
        std::clamp<std::int64_t>(value, kAerialLutDepthResolutionRange.min,
          kAerialLutDepthResolutionRange.max));
    }
  }
  return static_cast<std::uint32_t>(kAerialLutDepthResolutionRange.fallback);
}

auto Renderer::GetAerialPerspectiveLutDepthKm() const noexcept -> float
{
  if (console_ != nullptr) {
    double value = kAerialLutDepthKmRange.fallback;
    if (console_->TryGetCVarValue<double>(
          kCVarVortexAerialPerspectiveLutDepthKm, value)) {
      return static_cast<float>(std::clamp(
        value, kAerialLutDepthKmRange.min, kAerialLutDepthKmRange.max));
    }
  }
  return static_cast<float>(kAerialLutDepthKmRange.fallback);
}

auto Renderer::GetAerialPerspectiveLutSampleCountMaxPerSlice() const noexcept
  -> float
{
  if (console_ != nullptr) {
    double value = kAerialLutSamplesPerSliceRange.fallback;
    if (console_->TryGetCVarValue<double>(
          kCVarVortexAerialPerspectiveLutSampleCountMaxPerSlice, value)) {
      return static_cast<float>(
        std::clamp(value, kAerialLutSamplesPerSliceRange.min,
          kAerialLutSamplesPerSliceRange.max));
    }
  }
  return static_cast<float>(kAerialLutSamplesPerSliceRange.fallback);
}

auto Renderer::GetOcclusionEnabled() const noexcept -> bool
{
  if (console_ != nullptr) {
    bool value = true;
    if (console_->TryGetCVarValue<bool>(kCVarVortexOcclusionEnabled, value)) {
      return value;
    }
  }
  return true;
}

auto Renderer::GetLocalShadowSettings() const noexcept -> LocalShadowSettings
{
  auto settings = kDefaultLocalShadows;
  settings.tier = GetShadowQualityTier();
  if (console_ == nullptr) {
    return settings;
  }
  const auto read
    = [this](const std::string_view name,
        const CVarRange<std::int64_t>& range) noexcept -> std::uint32_t {
    auto value = range.fallback;
    std::ignore = console_->TryGetCVarValue<std::int64_t>(name, value);
    return static_cast<std::uint32_t>(std::clamp(value, range.min, range.max));
  };
  settings.max_resolution = std::bit_floor(
    read(kCVarVortexLocalShadowsMaxResolution, kLocalShadowResolutionRange));
  settings.refined_sides_per_frame
    = read(kCVarVortexLocalShadowsRefinedSides, kLocalShadowRefinedSidesRange);
  std::ignore = console_->TryGetCVarValue<bool>(
    kCVarVortexLocalShadowsStillMaps, settings.has_still_maps);
  return settings;
}

auto Renderer::GetLightingMemoryLimit() const noexcept -> SizeBytes
{
  const auto by_host = SizeBytes { config_.lighting_allocation_limit_bytes };
  if (console_ == nullptr) {
    return by_host;
  }
  const auto range = LightingMemoryRange(config_);
  auto value = range.fallback;
  std::ignore = console_->TryGetCVarValue<std::int64_t>(
    kCVarVortexLightingMemoryLimit, value);
  // The host can ask for a part of a MiB.
  return value == range.fallback
    ? by_host
    : SizeBytes {
        static_cast<std::uint64_t>(std::clamp(value, range.min, range.max))
          * kBytesPerMebibyte,
      };
}

auto Renderer::GetContactShadowsEnabled() const noexcept -> bool
{
  if (console_ != nullptr) {
    bool value = true;
    if (console_->TryGetCVarValue<bool>(
          kCVarVortexContactShadowsEnabled, value)) {
      return value;
    }
  }
  return true;
}

auto Renderer::GetLightingStagingProvider() -> upload::StagingProvider&
{
  CHECK_NOTNULL_F(lighting_staging_provider_.get());
  return *lighting_staging_provider_;
}

auto Renderer::GetStagingProvider() -> upload::StagingProvider&
{
  CHECK_NOTNULL_F(
    upload_staging_provider_.get(), "Renderer staging provider is unavailable");
  return *upload_staging_provider_;
}

auto Renderer::GetInlineTransfersCoordinator()
  -> upload::InlineTransfersCoordinator&
{
  CHECK_NOTNULL_F(inline_transfers_.get(),
    "Renderer inline transfers coordinator is unavailable");
  return *inline_transfers_;
}

auto Renderer::GetUploadCoordinator() -> upload::UploadCoordinator&
{
  CHECK_NOTNULL_F(
    uploader_.get(), "Renderer upload coordinator is unavailable");
  return *uploader_;
}

auto Renderer::AcquireIblCapture(const ViewId view)
  -> Result<environment::IblCaptureLease, environment::IblCaptureError>
{
  if (!scene_renderer_) {
    return Err(environment::IblCaptureError::kUnavailable);
  }
  return scene_renderer_->AcquireIblCapture(view);
}

auto Renderer::GetResidentContentRevision() const noexcept
  -> ResidentContentRevision
{
  auto revision = scene_renderer_
    ? scene_renderer_->GetResidentContentRevision()
    : ResidentContentRevision {};
  if (texture_residency_) {
    revision.textures = texture_residency_->LatestRevision();
  }
  if (geometry_residency_) {
    revision.geometry = geometry_residency_->Meshes().LatestRevision();
  }
  return revision;
}

auto Renderer::InspectViewRenderStatus(ViewId view_id) const
  -> std::optional<ViewRenderStatus>
{
  return scene_renderer_ ? scene_renderer_->InspectViewRenderStatus(view_id)
                         : std::nullopt;
}

auto Renderer::IsExposureAdapting(const ViewId view_id) const -> bool
{
  return scene_renderer_
    && scene_renderer_->IsExposureAdapting(
      ResolvePublishedRuntimeViewStateHandle(view_id));
}

auto Renderer::GetAssetLoader() const noexcept
  -> observer_ptr<content::IAssetLoader>
{
  return engine_ != nullptr ? engine_->GetAssetLoader() : nullptr;
}

auto Renderer::GetTextureResidency()
  -> observer_ptr<resources::TextureResidency>
{
  if (texture_residency_ == nullptr) {
    const auto gfx = GetGraphics();
    const auto loader = GetAssetLoader();
    if (gfx != nullptr && loader != nullptr) {
      texture_residency_ = std::make_unique<resources::TextureResidency>(
        observer_ptr { gfx.get() }, observer_ptr { &GetStagingProvider() },
        observer_ptr { &GetUploadCoordinator() }, loader);
    }
  }
  return observer_ptr { texture_residency_.get() };
}

auto Renderer::GetMaterialResidency()
  -> observer_ptr<resources::MaterialResidency>
{
  if (material_residency_ == nullptr) {
    const auto textures = GetTextureResidency();
    const auto loader = GetAssetLoader();
    if (textures != nullptr && loader != nullptr) {
      material_residency_ = std::make_unique<resources::MaterialResidency>(
        observer_ptr { GetGraphics().get() },
        observer_ptr { row_write_pass_.get() }, textures, loader);
    }
  }
  return observer_ptr { material_residency_.get() };
}

auto Renderer::GetGeometryResidency()
  -> observer_ptr<resources::GeometryResidency>
{
  if (geometry_residency_ == nullptr) {
    const auto gfx = GetGraphics();
    const auto loader = GetAssetLoader();
    if (gfx != nullptr && loader != nullptr) {
      geometry_residency_ = std::make_unique<resources::GeometryResidency>(
        observer_ptr { gfx.get() }, observer_ptr { &GetUploadCoordinator() },
        observer_ptr { &GetStagingProvider() }, loader);
    }
  }
  return observer_ptr { geometry_residency_.get() };
}

auto Renderer::BeginResidencyFrame() -> void
{
  const auto tag = internal::RendererTagFactory::Get();
  if (texture_residency_) {
    texture_residency_->OnFrameStart();
  }
  if (material_residency_) {
    material_residency_->OnFrameStart(tag, frame_slot_);
  }
  if (geometry_residency_) {
    geometry_residency_->OnFrameStart(tag, frame_slot_);
  }
}

auto Renderer::PopulateRenderContextViewState(RenderContext& render_context,
  engine::FrameContext& context, const bool prefer_composite_source) const
  -> void
{
  // Renderer Core owns the canonical published-view set. SceneRenderer enters
  // PerViewScope for each scene-view entry before touching the current cursor.
  render_context.frame_views.clear();
  render_context.pass_target.reset(nullptr);

  auto held_views = std::unordered_set<ViewId> {};
  {
    std::shared_lock state_lock(view_state_mutex_);
    held_views = held_published_views_;
  }

  for (const auto& view_ref : context.GetViews()) {
    const auto& view = view_ref.get();
    if (held_views.contains(view.id)) {
      continue;
    }
    if (view.render_target != nullptr) {
      render_context.view_outputs.insert_or_assign(view.id, view.render_target);
    } else if (view.composite_source != nullptr) {
      render_context.view_outputs.insert_or_assign(view.id,
        observer_ptr<graphics::Framebuffer> { view.composite_source.get() });
    }

    auto primary_target = observer_ptr<graphics::Framebuffer> {};
    const auto should_use_composite_source = view.composite_source != nullptr
      && (prefer_composite_source || view.render_target == nullptr);
    if (should_use_composite_source) {
      primary_target.reset(view.composite_source.get());
    } else if (view.render_target != nullptr) {
      primary_target = view.render_target;
    }

    if (primary_target == nullptr) {
      continue;
    }

    auto entry = RenderContext::ViewExecutionEntry {
      .view_id = view.id,
      .exposure_view_id = view.metadata.exposure_view_id != kInvalidViewId
        ? view.metadata.exposure_view_id
        : view.id,
      .view_state_handle = ResolvePublishedRuntimeViewStateHandle(view.id),
      .exposure_view_state_handle = {},
      .is_scene_view = view.metadata.is_scene_view,
      .is_reflection_capture = view.metadata.purpose.contains("reflection")
        || view.metadata.purpose.contains("capture"),
      .with_atmosphere = view.metadata.with_atmosphere,
      .with_height_fog = view.metadata.with_height_fog,
      .with_local_fog = view.metadata.with_local_fog,
      .debug_name = view.metadata.name,
      .view_kind = view.metadata.is_scene_view
        ? CompositionView::ViewKind::kPrimary
        : CompositionView::ViewKind::kCompositionOnly,
      .feature_profile = CompositionView::ViewFeatureProfile::kDefault,
      .feature_mask = {},
      .produced_aux_outputs = {},
      .consumed_aux_outputs = {},
      .resolved_aux_inputs = {},
      .composition_view = {},
      .shading_mode_override = ResolvePublishedRuntimeShadingMode(view.id),
      .render_mode_override = ResolvePublishedRuntimeRenderMode(view.id),
      .shader_debug_mode_override = {},
      .resolved_view = {},
      .render_target = view.render_target,
      .composite_source = view.composite_source,
      .primary_target = primary_target,
      .exposure_override = {},
    };
    if (const auto it = resolved_views_.find(view.id);
      it != resolved_views_.end()) {
      entry.resolved_view = observer_ptr<const ResolvedView> { &it->second };
    }
    {
      std::shared_lock state_lock(view_state_mutex_);
      for (const auto& [_, state] : published_runtime_views_by_intent_) {
        if (state.published_view_id != view.id) {
          continue;
        }
        entry.debug_name
          = state.debug_name.empty() ? entry.debug_name : state.debug_name;
        entry.view_kind = state.view_kind;
        entry.feature_profile = state.feature_profile;
        entry.feature_mask = state.feature_mask;
        entry.produced_aux_outputs = state.produced_aux_outputs;
        entry.consumed_aux_outputs = state.consumed_aux_outputs;
        entry.exposure_override = state.exposure_override;
        entry.shader_debug_mode_override = state.shader_debug_mode_override;
        const auto* root = ResolvePublishedExposureRootLocked(view.id);
        CHECK_NOTNULL_F(root, "Registered exposure ownership must be acyclic");
        entry.exposure_view_id = root->published_view_id;
        break;
      }
    }
    entry.exposure_view_state_handle
      = ResolvePublishedRuntimeViewStateHandle(entry.exposure_view_id);
    if (entry.exposure_view_state_handle
      == CompositionView::kInvalidViewStateHandle) {
      entry.exposure_view_state_handle = entry.view_state_handle;
    }

    render_context.frame_views.push_back(entry);
    if (render_context.pass_target == nullptr) {
      render_context.pass_target = primary_target;
    }
  }

  ResolveRuntimeAuxiliaryDependencies(
    render_context.frame_views, context.GetFrameSequenceNumber());
  if (!render_context.frame_views.empty()) {
    render_context.pass_target
      = render_context.frame_views.front().primary_target;
  }
}

auto Renderer::ResolvePublishedRuntimeShadingMode(
  const ViewId published_view_id) const noexcept -> std::optional<ShadingMode>
{
  if (published_view_id == kInvalidViewId) {
    return std::nullopt;
  }

  std::shared_lock state_lock(view_state_mutex_);
  for (const auto& [_, state] : published_runtime_views_by_intent_) {
    if (state.published_view_id == published_view_id) {
      return state.shading_mode_override;
    }
  }
  return std::nullopt;
}

auto Renderer::ResolvePublishedRuntimeRenderMode(
  const ViewId published_view_id) const noexcept -> std::optional<RenderMode>
{
  if (published_view_id == kInvalidViewId) {
    return std::nullopt;
  }

  std::shared_lock state_lock(view_state_mutex_);
  for (const auto& [_, state] : published_runtime_views_by_intent_) {
    if (state.published_view_id == published_view_id) {
      return state.render_mode_override;
    }
  }
  return std::nullopt;
}

auto Renderer::ResolvePublishedRuntimeFeatureProfile(
  const ViewId published_view_id) const noexcept
  -> CompositionView::ViewFeatureProfile
{
  if (published_view_id == kInvalidViewId) {
    return CompositionView::ViewFeatureProfile::kDefault;
  }

  std::shared_lock state_lock(view_state_mutex_);
  for (const auto& [_, state] : published_runtime_views_by_intent_) {
    if (state.published_view_id == published_view_id) {
      return state.feature_profile;
    }
  }
  return CompositionView::ViewFeatureProfile::kDefault;
}

auto Renderer::ResolvePublishedRuntimeViewStateHandle(
  const ViewId published_view_id) const noexcept
  -> CompositionView::ViewStateHandle
{
  if (published_view_id == kInvalidViewId) {
    return CompositionView::kInvalidViewStateHandle;
  }

  std::shared_lock state_lock(view_state_mutex_);
  for (const auto& [_, state] : published_runtime_views_by_intent_) {
    if (state.published_view_id == published_view_id) {
      return state.view_state_handle;
    }
  }
  return CompositionView::kInvalidViewStateHandle;
}

auto Renderer::EnsureSceneRenderer(const CompositionView* composition_view)
  -> SceneRenderer&
{
  if (scene_renderer_ == nullptr) {
    auto gfx = GetGraphics();
    CHECK_F(gfx != nullptr, "Renderer requires a live Graphics backend");
    scene_renderer_ = SceneRenderBuilder::Build(*this, *gfx,
      capability_families_, ResolveBootstrapExtent(composition_view));
  }

  return *scene_renderer_;
}

auto Renderer::EnsureSceneRendererFrameStarted(engine::FrameContext& context)
  -> void
{
  if (scene_renderer_ == nullptr
    || scene_renderer_started_frame_ == context.GetFrameSequenceNumber()) {
    return;
  }

  scene_renderer_->OnFrameStart(context);
  scene_renderer_started_frame_ = context.GetFrameSequenceNumber();
}

auto Renderer::ReleasePooledRenderContext(const frame::Slot slot) noexcept
  -> void
{
  try {
    if (render_context_pool_ != nullptr && slot != frame::kInvalidSlot
      && render_context_pool_->IsInUse(slot)) {
      render_context_pool_->Release(slot);
    }
  } catch (const std::exception& ex) {
    LOG_F(
      ERROR, "Renderer failed to release pooled render context: {}", ex.what());
  }
}

auto Renderer::UpdateViewConstantsFromView(const ResolvedView& view) -> void
{
  view_const_cpu_.SetViewMatrix(view.ViewMatrix())
    .SetProjectionMatrix(view.ProjectionMatrix())
    .SetStableProjectionMatrix(view.StableProjectionMatrix())
    .SetCameraPosition(view.CameraPosition())
    .SetReverseZ(view.ReverseZ(), ViewConstants::kRenderer)
    .SetOrthographic(!IsPerspectiveProjection(view), ViewConstants::kRenderer);
}

auto Renderer::BuildViewHistoryFrameBindings(
  const CompositionView::ViewStateHandle view_state_handle,
  const ResolvedView& view, const observer_ptr<const scene::Scene> scene)
  -> ViewHistoryFrameBindings
{
  std::ignore = scene;
  const auto current = internal::PreviousViewHistoryCache::CurrentState {
    .view_matrix = view.ViewMatrix(),
    .projection_matrix = view.ProjectionMatrix(),
    .stable_projection_matrix = view.StableProjectionMatrix(),
    .inverse_view_projection_matrix = view.InverseViewProjection(),
    .pixel_jitter = view.PixelJitter(),
    .viewport = view.Viewport(),
  };
  const auto snapshot
    = view_state_handle == CompositionView::kInvalidViewStateHandle
    ? previous_view_history_cache_->TouchStateless(current)
    : previous_view_history_cache_->TouchCurrent(view_state_handle, current);

  auto history = ViewHistoryFrameBindings {
    .current_stable_projection_matrix
    = snapshot.current.stable_projection_matrix,
    .previous_view_matrix = snapshot.previous.view_matrix,
    .previous_projection_matrix = snapshot.previous.projection_matrix,
    .previous_stable_projection_matrix
    = snapshot.previous.stable_projection_matrix,
    .previous_inverse_view_projection_matrix
    = snapshot.previous.inverse_view_projection_matrix,
    .current_pixel_jitter = snapshot.current.pixel_jitter,
    .previous_pixel_jitter = snapshot.previous.pixel_jitter,
    .current_view_rect_min_and_size = {
      snapshot.current.viewport.top_left_x,
      snapshot.current.viewport.top_left_y,
      snapshot.current.viewport.width,
      snapshot.current.viewport.height,
    },
    .previous_view_rect_min_and_size = {
      snapshot.previous.viewport.top_left_x,
      snapshot.previous.viewport.top_left_y,
      snapshot.previous.viewport.width,
      snapshot.previous.viewport.height,
    },
  };
  if (snapshot.previous_valid) {
    history.validity_flags |= static_cast<std::uint32_t>(
      ViewHistoryValidityFlagBits::kPreviousViewValid);
  }
  return history;
}

auto Renderer::WireContext(RenderContext& context) -> void
{
  auto gfx = gfx_weak_.lock();
  CHECK_F(gfx != nullptr, "Renderer requires a live Graphics backend");
  context.SetRenderer(this, gfx.get());
  context.frame_slot = frame_slot_;
  context.frame_sequence = frame_seq_num_;
  context.delta_time = last_frame_dt_seconds_;
  context.view_constants = {};
  context.shader_debug_mode = GetShaderDebugMode();
  context.render_mode = GetRenderMode();
  context.wireframe_color = GetWireframeColor();
}

auto Renderer::CheckFrameSession(const FrameSessionInput& session) const
  -> std::optional<ValidationIssue>
{
  if (session.frame_slot == frame::kInvalidSlot
    || !(session.frame_slot < frame::kMaxSlot)) {
    return ValidationIssue {
      .code = "frame_session.invalid_slot",
      .message = "The frame session needs a slot inside the frames-in-flight "
                 "range",
    };
  }
  if (frame_slot_ == frame::kInvalidSlot) {
    return std::nullopt;
  }
  if (session.frame_sequence < frame_seq_num_) {
    return ValidationIssue {
      .code = "frame_session.stale_sequence",
      .message
      = fmt::format("Frame session {} precedes the renderer's frame {}",
        session.frame_sequence.get(), frame_seq_num_.get()),
    };
  }
  if (session.frame_sequence == frame_seq_num_
    && session.frame_slot != frame_slot_) {
    return ValidationIssue {
      .code = "frame_session.slot_mismatch",
      .message = fmt::format(
        "Frame session {} uses slot {}, but the renderer's frame uses slot {}",
        session.frame_sequence.get(), session.frame_slot.get(),
        frame_slot_.get()),
    };
  }
  return std::nullopt;
}

auto Renderer::BeginStandaloneFrameExecution(const FrameSessionInput& session)
  -> bool
{
  CHECK_F(std::isfinite(session.delta_time_seconds)
      && session.delta_time_seconds >= 0.0F,
    "Delta time must be finite and nonnegative");
  if (const auto issue = CheckFrameSession(session)) {
    LOG_F(ERROR, "Standalone execution rejected: {}", issue->message);
    return false;
  }
  const bool frame_already_started = frame_slot_ == session.frame_slot
    && frame_seq_num_ == session.frame_sequence;
  frame_slot_ = session.frame_slot;
  frame_seq_num_ = session.frame_sequence;
  last_frame_dt_seconds_ = session.delta_time_seconds;
  previous_view_history_cache_->BeginFrame(
    frame_seq_num_, observer_ptr<const scene::Scene> { session.scene.get() });

  const auto tag = internal::RendererTagFactory::Get();
  // Offscreen work can run inside the current frame. Recycling its upload
  // slot twice erases tickets submitted by frame-start resource binders.
  if (uploader_ && !frame_already_started) {
    uploader_->OnFrameStart(tag, session.frame_sequence, frame_slot_);
  }
  if (!frame_already_started) {
    BeginResidencyFrame();
  }
  // Re-entering the same frame repeats its sequence, so transient buffers on
  // the inline providers keep every view published earlier in the frame.
  if (inline_transfers_) {
    inline_transfers_->OnFrameStart(tag, session.frame_sequence, frame_slot_);
  }
  return true;
}

auto Renderer::InitializeStandaloneCurrentView(RenderContext& render_context,
  std::optional<ResolvedView>& current_resolved_view,
  std::optional<PreparedSceneFrame>& current_prepared_frame,
  const ViewId view_id, const ResolvedView& resolved_view,
  const PreparedSceneFrame& prepared_frame,
  const std::optional<ViewConstants>& view_constants_override) -> void
{
  current_resolved_view = resolved_view;
  current_prepared_frame = prepared_frame;
  render_context.current_view.view_id = view_id;
  render_context.current_view.exposure_view_id = view_id;
  render_context.current_view.resolved_view.reset(&*current_resolved_view);
  render_context.current_view.prepared_frame.reset(&*current_prepared_frame);

  auto gfx = gfx_weak_.lock();
  if (!gfx) {
    return;
  }

  view_const_cpu_ = view_constants_override.value_or(ViewConstants {});
  if (!view_constants_override.has_value()) {
    UpdateViewConstantsFromView(resolved_view);
  }
  view_const_cpu_
    .SetTimeSeconds(last_frame_dt_seconds_, ViewConstants::kRenderer)
    .SetFrameSlot(frame_slot_, ViewConstants::kRenderer)
    .SetFrameSequenceNumber(frame_seq_num_, ViewConstants::kRenderer);

  // A failed write is logged and leaves no b1 record, so every camera pass
  // rejects the view.
  std::ignore = PublishViewConstantsRecord(render_context, *gfx);
}

auto Renderer::EndOffscreenFrame() noexcept -> void
{
  previous_view_history_cache_->EndFrame();
}

auto Renderer::SnapshotViewExtensions() const -> std::vector<ViewExtensionPtr>
{
  std::scoped_lock lock(view_extension_mutex_);
  return view_extensions_;
}

auto Renderer::DispatchViewExtensionsOnFamilyAssembled(
  engine::FrameContext& frame_context, RenderContext& render_context) -> void
{
  const auto extensions = SnapshotViewExtensions();
  const auto hook_context = ViewFamilyAssembledContext {
    .frame_context = frame_context,
    .render_context = render_context,
  };
  for (const auto& extension : extensions) {
    extension->OnFamilyAssembled(hook_context);
  }
}

auto Renderer::DispatchViewExtensionsOnViewSetup(RenderContext& render_context)
  -> void
{
  const auto extensions = SnapshotViewExtensions();
  const auto hook_context
    = ViewSetupContext { .render_context = render_context };
  for (const auto& extension : extensions) {
    extension->OnViewSetup(hook_context);
  }
}

auto Renderer::DispatchViewExtensionsOnPreRenderViewGpu(
  RenderContext& render_context, graphics::CommandRecorder& recorder) -> void
{
  const auto extensions = SnapshotViewExtensions();
  const auto hook_context = ViewRenderGpuContext {
    .render_context = render_context,
    .recorder = recorder,
  };
  for (const auto& extension : extensions) {
    extension->OnPreRenderViewGpu(hook_context);
  }
}

auto Renderer::DispatchViewExtensionsOnPostRenderViewGpu(
  RenderContext& render_context, graphics::CommandRecorder& recorder) -> void
{
  const auto extensions = SnapshotViewExtensions();
  const auto hook_context = ViewRenderGpuContext {
    .render_context = render_context,
    .recorder = recorder,
  };
  for (const auto& extension : extensions) {
    extension->OnPostRenderViewGpu(hook_context);
  }
}

auto Renderer::DispatchViewExtensionsOnPostComposition(
  engine::FrameContext& frame_context,
  const CompositionView::SurfaceRouteId surface_id,
  graphics::Framebuffer& target, graphics::CommandRecorder& recorder) -> void
{
  const auto extensions = SnapshotViewExtensions();
  const auto hook_context = PostCompositionContext {
    .frame_context = frame_context,
    .surface_id = surface_id,
    .target = target,
    .recorder = recorder,
  };
  for (const auto& extension : extensions) {
    extension->OnPostComposition(hook_context);
  }
}

auto Renderer::DispatchSceneRendererPreRender(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  CHECK_NOTNULL_F(context.get());
  auto& scene_renderer = EnsureSceneRenderer();
  EnsureSceneRendererFrameStarted(*context);
  scene_renderer.OnPreRender(*context);
  co_return;
}

auto Renderer::DispatchSceneRendererRender(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  profiling::CpuProfileScope render_scope(
    "Vortex.DispatchSceneRendererRender", profiling::ProfileCategory::kPass);

  CHECK_NOTNULL_F(context.get());
  auto& scene_renderer = EnsureSceneRenderer();
  EnsureSceneRendererFrameStarted(*context);

  auto& render_context = render_context_pool_->Acquire(context->GetFrameSlot());
  const auto release_guard = oxygen::ScopeGuard {
    [this, slot = context->GetFrameSlot()] noexcept -> void {
      ReleasePooledRenderContext(slot);
    }
  };

  WireContext(render_context);
  render_context.scene = context->GetScene();
  PopulateRenderContextViewState(render_context, *context, false);
  DispatchViewExtensionsOnFamilyAssembled(*context, render_context);

  const auto has_scene_view = std::ranges::any_of(render_context.frame_views,
    [](const RenderContext::ViewExecutionEntry& entry) -> bool {
      return entry.is_scene_view;
    });
  if (!has_scene_view) {
    scene_renderer.InvalidatePublishedViewFrameBindings();
    view_const_cpu_.SetBindlessViewFrameBindingsSlot(
      BindlessViewFrameBindingsSlot {}, ViewConstants::kRenderer);
    co_return;
  }

  scene_renderer.OnRender(render_context);

  co_return;
}

auto Renderer::DispatchSceneRendererCompositing(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  profiling::CpuProfileScope compositing_scope(
    "Vortex.DispatchSceneRendererCompositing",
    profiling::ProfileCategory::kPass);

  CHECK_NOTNULL_F(context.get());
  auto& scene_renderer = EnsureSceneRenderer();
  EnsureSceneRendererFrameStarted(*context);

  auto& render_context = render_context_pool_->Acquire(context->GetFrameSlot());
  const auto release_guard = oxygen::ScopeGuard {
    [this, slot = context->GetFrameSlot()] noexcept -> void {
      ReleasePooledRenderContext(slot);
    }
  };

  WireContext(render_context);
  render_context.scene = context->GetScene();
  PopulateRenderContextViewState(render_context, *context, true);
  scene_renderer.OnCompositing(render_context);
  co_return;
}

Renderer::ValidatedSinglePassHarnessContext::ValidatedSinglePassHarnessContext(
  Renderer& renderer, FrameSessionInput session, const ViewId view_id,
  const observer_ptr<const graphics::Framebuffer> pass_target,
  const ResolvedView& resolved_view, const PreparedSceneFrame& prepared_frame,
  std::optional<ViewConstants> core_shader_inputs)
  : renderer_(observer_ptr { &renderer })
  , active_(true)
{
  if (!renderer.BeginStandaloneFrameExecution(session)) {
    active_ = false;
    throw std::invalid_argument(
      "single-pass harness frame session does not fit the renderer's frame");
  }
  try {
    renderer.EnsureSceneRenderer();
    renderer.WireContext(*render_context_);
    render_context_->scene = session.scene;
    render_context_->pass_target = pass_target;
    renderer.InitializeStandaloneCurrentView(*render_context_,
      current_resolved_view_, current_prepared_frame_, view_id, resolved_view,
      prepared_frame, core_shader_inputs);
  } catch (const std::exception&) {
    Release();
    throw;
  }
}

Renderer::ValidatedSinglePassHarnessContext::
  ~ValidatedSinglePassHarnessContext()
{
  Release();
}

Renderer::ValidatedSinglePassHarnessContext::ValidatedSinglePassHarnessContext(
  ValidatedSinglePassHarnessContext&& other) noexcept
  : renderer_(std::exchange(other.renderer_, nullptr))
  , render_context_(std::move(other.render_context_))
  , current_resolved_view_(other.current_resolved_view_)
  , current_prepared_frame_(other.current_prepared_frame_)
  , active_(std::exchange(other.active_, false))
{
  RebindCurrentViewPointers();
}

auto Renderer::ValidatedSinglePassHarnessContext::operator=(
  ValidatedSinglePassHarnessContext&& other) noexcept
  -> ValidatedSinglePassHarnessContext&
{
  if (this == &other) {
    return *this;
  }

  Release();
  renderer_ = std::exchange(other.renderer_, nullptr);
  render_context_ = std::move(other.render_context_);
  current_resolved_view_ = other.current_resolved_view_;
  current_prepared_frame_ = other.current_prepared_frame_;
  active_ = std::exchange(other.active_, false);
  RebindCurrentViewPointers();
  return *this;
}

auto Renderer::ValidatedSinglePassHarnessContext::
  RebindCurrentViewPointers() noexcept -> void
{
  render_context_->current_view.resolved_view
    = current_resolved_view_.has_value()
    ? observer_ptr<const ResolvedView> { &*current_resolved_view_ }
    : observer_ptr<const ResolvedView> {};
  render_context_->current_view.prepared_frame
    = current_prepared_frame_.has_value()
    ? observer_ptr<const PreparedSceneFrame> { &*current_prepared_frame_ }
    : observer_ptr<const PreparedSceneFrame> {};
}

auto Renderer::ValidatedSinglePassHarnessContext::Release() noexcept -> void
{
  if (!active_) {
    return;
  }
  if (renderer_ != nullptr) {
    renderer_->EndOffscreenFrame();
  }
  render_context_->Reset();
  current_resolved_view_.reset();
  current_prepared_frame_.reset();
  renderer_.reset();
  active_ = false;
}

Renderer::SinglePassHarnessFacade::SinglePassHarnessFacade(
  Renderer& renderer) noexcept
  : renderer_(observer_ptr { &renderer })
{
}

auto Renderer::SinglePassHarnessFacade::SetFrameSession(
  FrameSessionInput session) -> SinglePassHarnessFacade&
{
  frame_session_.emplace(session);
  return *this;
}

auto Renderer::SinglePassHarnessFacade::SetOutputTarget(
  OutputTargetInput target) -> SinglePassHarnessFacade&
{
  output_target_.emplace(target);
  return *this;
}

auto Renderer::SinglePassHarnessFacade::SetResolvedView(ResolvedViewInput view)
  -> SinglePassHarnessFacade&
{
  resolved_view_.emplace(view);
  return *this;
}

auto Renderer::SinglePassHarnessFacade::SetPreparedFrame(
  PreparedFrameInput frame) -> SinglePassHarnessFacade&
{
  prepared_frame_.emplace(frame);
  return *this;
}

auto Renderer::SinglePassHarnessFacade::SetCoreShaderInputs(
  CoreShaderInputsInput inputs) -> SinglePassHarnessFacade&
{
  core_shader_inputs_.emplace(inputs);
  return *this;
}

auto Renderer::SinglePassHarnessFacade::CanFinalize() const -> bool
{
  return frame_session_.has_value() && output_target_.has_value()
    && (resolved_view_.has_value() || core_shader_inputs_.has_value());
}

auto Renderer::SinglePassHarnessFacade::Validate() const -> ValidationReport
{
  auto materializer = internal::RenderContextMaterializer(*renderer_);
  return materializer.ValidateSinglePass(
    internal::RenderContextMaterializer::SinglePassHarnessStaging {
      .frame_session = frame_session_,
      .output_target = output_target_,
      .resolved_view = resolved_view_,
      .prepared_frame = prepared_frame_,
      .core_shader_inputs = core_shader_inputs_,
    });
}

auto Renderer::SinglePassHarnessFacade::Finalize()
  -> oxygen::Result<ValidatedSinglePassHarnessContext, ValidationReport>
{
  auto materializer = internal::RenderContextMaterializer(*renderer_);
  auto materialized = materializer.MaterializeSinglePass(
    internal::RenderContextMaterializer::SinglePassHarnessStaging {
      .frame_session = frame_session_,
      .output_target = output_target_,
      .resolved_view = resolved_view_,
      .prepared_frame = prepared_frame_,
      .core_shader_inputs = core_shader_inputs_,
    });
  if (!materialized.has_value()) {
    return oxygen::Err(std::move(materialized).error());
  }
  return oxygen::Ok(std::move(materialized).value());
}

Renderer::RenderGraphHarnessFacade::RenderGraphHarnessFacade(
  Renderer& renderer) noexcept
  : renderer_(observer_ptr { &renderer })
{
}

auto Renderer::RenderGraphHarnessFacade::SetFrameSession(
  FrameSessionInput session) -> RenderGraphHarnessFacade&
{
  frame_session_.emplace(session);
  return *this;
}

auto Renderer::RenderGraphHarnessFacade::SetOutputTarget(
  OutputTargetInput target) -> RenderGraphHarnessFacade&
{
  output_target_.emplace(target);
  return *this;
}

auto Renderer::RenderGraphHarnessFacade::SetResolvedView(ResolvedViewInput view)
  -> RenderGraphHarnessFacade&
{
  resolved_view_.emplace(view);
  return *this;
}

auto Renderer::RenderGraphHarnessFacade::SetPreparedFrame(
  PreparedFrameInput frame) -> RenderGraphHarnessFacade&
{
  prepared_frame_.emplace(frame);
  return *this;
}

auto Renderer::RenderGraphHarnessFacade::SetCoreShaderInputs(
  CoreShaderInputsInput inputs) -> RenderGraphHarnessFacade&
{
  core_shader_inputs_.emplace(inputs);
  return *this;
}

auto Renderer::RenderGraphHarnessFacade::SetRenderGraph(
  RenderGraphHarnessInput graph) -> RenderGraphHarnessFacade&
{
  render_graph_ = std::move(graph);
  return *this;
}

auto Renderer::RenderGraphHarnessFacade::CanFinalize() const -> bool
{
  return frame_session_.has_value() && output_target_.has_value()
    && (resolved_view_.has_value() || core_shader_inputs_.has_value())
    && render_graph_.has_value();
}

auto Renderer::RenderGraphHarnessFacade::Validate() const -> ValidationReport
{
  auto materializer = internal::RenderContextMaterializer(*renderer_);
  auto report = materializer.ValidateSinglePass(
    internal::RenderContextMaterializer::SinglePassHarnessStaging {
      .frame_session = frame_session_,
      .output_target = output_target_,
      .resolved_view = resolved_view_,
      .prepared_frame = prepared_frame_,
      .core_shader_inputs = core_shader_inputs_,
    });

  if (!render_graph_.has_value()) {
    report.issues.push_back(ValidationIssue {
      .code = "render_graph.missing",
      .message = "Render-graph harness requires a caller-authored render graph",
    });
  }

  return report;
}

auto Renderer::RenderGraphHarnessFacade::Finalize()
  -> oxygen::Result<ValidatedRenderGraphHarness, ValidationReport>
{
  auto report = Validate();
  if (!report.Ok()) {
    return oxygen::Err(std::move(report));
  }

  auto materializer = internal::RenderContextMaterializer(*renderer_);
  auto materialized = materializer.MaterializeSinglePass(
    internal::RenderContextMaterializer::SinglePassHarnessStaging {
      .frame_session = frame_session_,
      .output_target = output_target_,
      .resolved_view = resolved_view_,
      .prepared_frame = prepared_frame_,
      .core_shader_inputs = core_shader_inputs_,
    });
  if (!materialized.has_value()) {
    return oxygen::Err(std::move(materialized).error());
  }

  CHECK_F(resolved_view_.has_value() || core_shader_inputs_.has_value(),
    "Render-graph harness requires either a resolved view or core shader "
    "inputs");
  CHECK_F(render_graph_.has_value(),
    "Render-graph harness validation admitted a missing render graph");
  const auto view_id = resolved_view_.has_value()
    ? resolved_view_->view_id
    : core_shader_inputs_.value().view_id;
  return oxygen::Ok(ValidatedRenderGraphHarness(
    std::move(materialized).value(), *render_graph_, view_id));
}

Renderer::OffscreenSceneViewInput::OffscreenSceneViewInput()
{
  composition_view_
    = CompositionView::ForScene(kInvalidViewId, View {}, scene::SceneNode {});
  SyncName();
}

Renderer::OffscreenSceneViewInput::OffscreenSceneViewInput(
  const OffscreenSceneViewInput& other)
  : name_storage_(other.name_storage_)
  , composition_view_(other.composition_view_)
{
  SyncName();
}

Renderer::OffscreenSceneViewInput::OffscreenSceneViewInput(
  OffscreenSceneViewInput&& other) noexcept
  : name_storage_(std::move(other.name_storage_))
  , composition_view_(std::move(other.composition_view_))
{
  SyncName();
  other.SyncName();
}

auto Renderer::OffscreenSceneViewInput::operator=(
  const OffscreenSceneViewInput& other) -> OffscreenSceneViewInput&
{
  if (this != &other) {
    auto copy = OffscreenSceneViewInput(other);
    *this = std::move(copy);
  }
  return *this;
}

auto Renderer::OffscreenSceneViewInput::operator=(
  OffscreenSceneViewInput&& other) noexcept -> OffscreenSceneViewInput&
{
  if (this != &other) {
    name_storage_ = std::move(other.name_storage_);
    composition_view_ = std::move(other.composition_view_);
    SyncName();
    other.SyncName();
  }
  return *this;
}

auto Renderer::OffscreenSceneViewInput::FromCamera(std::string name,
  const ViewId view_id, const View& view, const scene::SceneNode& camera)
  -> OffscreenSceneViewInput
{
  auto input = OffscreenSceneViewInput {};
  input.name_storage_ = std::move(name);
  input.composition_view_ = CompositionView::ForScene(view_id, view, camera);
  input.SyncName();
  return input;
}

auto Renderer::OffscreenSceneViewInput::SetWithAtmosphere(const bool enabled)
  -> OffscreenSceneViewInput&
{
  composition_view_.with_atmosphere = enabled;
  return *this;
}

auto Renderer::OffscreenSceneViewInput::SetWithHeightFog(const bool enabled)
  -> OffscreenSceneViewInput&
{
  composition_view_.with_height_fog = enabled;
  return *this;
}

auto Renderer::OffscreenSceneViewInput::SetClearColor(
  const graphics::Color& clear_color) -> OffscreenSceneViewInput&
{
  composition_view_.clear_color = clear_color;
  return *this;
}

auto Renderer::OffscreenSceneViewInput::SetForceWireframe(const bool enabled)
  -> OffscreenSceneViewInput&
{
  composition_view_.force_wireframe = enabled;
  return *this;
}

auto Renderer::OffscreenSceneViewInput::SetExposureSourceViewId(
  const ViewId view_id) -> OffscreenSceneViewInput&
{
  composition_view_.exposure_source_view_id = view_id;
  return *this;
}

auto Renderer::OffscreenSceneViewInput::SyncName() noexcept -> void
{
  composition_view_.name = name_storage_;
}

auto Renderer::OffscreenSceneViewInput::SetExposureOverride(
  std::optional<scene::ExposureSettings> exposure) -> OffscreenSceneViewInput&
{
  composition_view_.render_settings.exposure = std::move(exposure);
  return *this;
}

auto Renderer::OffscreenSceneViewInput::SetViewStateHandle(
  const CompositionView::ViewStateHandle handle) -> OffscreenSceneViewInput&
{
  composition_view_.view_state_handle = handle;
  return *this;
}

Renderer::ValidatedOffscreenSceneSession::ValidatedOffscreenSceneSession(
  Renderer& renderer, FrameSessionInput frame_session,
  SceneSourceInput scene_source, OffscreenSceneViewInput view_intent,
  OutputTargetInput output_target, OffscreenPipelineInput pipeline)
  : renderer_(observer_ptr { &renderer })
  , frame_session_(frame_session)
  , scene_source_(scene_source)
  , view_intent_(std::move(view_intent))
  , output_target_(output_target)
  , pipeline_(pipeline)
{
}

auto Renderer::ValidatedOffscreenSceneSession::ExecuteNow() -> bool
{
  executed_sequence_.reset();
  CHECK_NOTNULL_F(
    renderer_.get(), "ValidatedOffscreenSceneSession requires a live renderer");
  CHECK_NOTNULL_F(scene_source_.scene.get(),
    "ValidatedOffscreenSceneSession requires a live scene");
  CHECK_NOTNULL_F(output_target_.framebuffer.get(),
    "ValidatedOffscreenSceneSession requires an output target");

  auto effective_view_intent = view_intent_.ViewIntent();
  effective_view_intent.shading_mode = pipeline_.shading_mode;
  effective_view_intent.feature_profile = pipeline_.feature_profile;
  effective_view_intent.feature_mask
    = ResolveViewFeatureProfileSpec(pipeline_.feature_profile).feature_mask;
  const auto& view_intent = effective_view_intent;
  CHECK_F(view_intent.id != kInvalidViewId,
    "ValidatedOffscreenSceneSession requires a valid offscreen view id");
  CHECK_F(view_intent.camera.has_value(),
    "ValidatedOffscreenSceneSession requires a camera-backed view intent");

  const auto exposure_source
    = renderer_->ResolveOffscreenExposureSource(view_intent);
  if (!exposure_source) {
    LOG_F(ERROR,
      "Offscreen exposure source is no longer available; execution rejected");
    return false;
  }

  auto frame_session = frame_session_;
  frame_session.scene = scene_source_.scene;
  if (!renderer_->BeginStandaloneFrameExecution(frame_session)) {
    return false;
  }
  const auto frame_guard
    = ScopeGuard([renderer = renderer_.get()] noexcept -> void {
        renderer->EndOffscreenFrame();
      });

  auto& scene = *scene_source_.scene;
  PrepareSceneForDrawing(scene);

  auto camera_node = view_intent.camera.value();
  auto resolver = SceneCameraViewResolver {
    [camera_node](const ViewId& /*view_id*/) -> oxygen::scene::SceneNode {
      return camera_node;
    },
    view_intent.view.viewport,
    view_intent.view.scissor,
  };
  auto resolved_view = resolver(view_intent.id);

  auto& scene_renderer = renderer_->EnsureSceneRenderer(&view_intent);
  scene_renderer.OnStandaloneFrameStart(frame_session.frame_sequence,
    frame_session.frame_slot,
    ResolveFramebufferExtent(*output_target_.framebuffer));

  auto render_context = RenderContext {};
  renderer_->WireContext(render_context);
  render_context.scene = scene_source_.scene;
  render_context.pass_target = output_target_.framebuffer;
  render_context.view_outputs.insert_or_assign(
    view_intent.id, output_target_.framebuffer);

  render_context.frame_views.push_back(RenderContext::ViewExecutionEntry {
    .view_id = view_intent.id,
    .exposure_view_id = exposure_source->first,
    .view_state_handle = view_intent.view_state_handle,
    .exposure_view_state_handle = exposure_source->second,
    .is_scene_view = true,
    .is_reflection_capture = false,
    .with_atmosphere = view_intent.with_atmosphere,
    .with_height_fog = view_intent.with_height_fog,
    .with_local_fog = view_intent.with_local_fog,
    .debug_name = std::string(view_intent.name),
    .view_kind = view_intent.view_kind,
    .feature_profile = view_intent.feature_profile,
    .feature_mask = view_intent.feature_mask,
    .produced_aux_outputs = {},
    .consumed_aux_outputs = {},
    .resolved_aux_inputs = {},
    .composition_view = observer_ptr<const CompositionView> { &view_intent },
    .shading_mode_override = view_intent.shading_mode,
    .render_mode_override = view_intent.force_wireframe
      ? std::optional<RenderMode> { RenderMode::kWireframe }
      : view_intent.render_settings.render_mode,
    .shader_debug_mode_override = view_intent.render_settings.shader_debug_mode,
    .resolved_view = observer_ptr<const ResolvedView> { &resolved_view },
    .render_target = output_target_.framebuffer,
    .composite_source = output_target_.framebuffer,
    .primary_target = output_target_.framebuffer,
    .exposure_override = view_intent.render_settings.exposure,
  });

  if (!scene_renderer.OnRender(render_context)) {
    return false;
  }
  FinalizeOffscreenOutputProduct(*renderer_, *output_target_.framebuffer);
  executed_sequence_ = frame_session.frame_sequence;
  return true;
}

auto Renderer::ValidatedOffscreenSceneSession::ExecuteInsideFrame(
  engine::FrameContext& frame_context) -> bool
{
  executed_sequence_.reset();
  CHECK_NOTNULL_F(
    renderer_.get(), "ValidatedOffscreenSceneSession requires a live renderer");
  CHECK_NOTNULL_F(scene_source_.scene.get(),
    "ValidatedOffscreenSceneSession requires a live scene");
  CHECK_NOTNULL_F(output_target_.framebuffer.get(),
    "ValidatedOffscreenSceneSession requires an output target");

  auto effective_view_intent = view_intent_.ViewIntent();
  effective_view_intent.shading_mode = pipeline_.shading_mode;
  effective_view_intent.feature_profile = pipeline_.feature_profile;
  effective_view_intent.feature_mask
    = ResolveViewFeatureProfileSpec(pipeline_.feature_profile).feature_mask;
  const auto& view_intent = effective_view_intent;
  CHECK_F(view_intent.id != kInvalidViewId,
    "ValidatedOffscreenSceneSession requires a valid offscreen view id");
  CHECK_F(view_intent.camera.has_value(),
    "ValidatedOffscreenSceneSession requires a camera-backed view intent");

  const auto exposure_source
    = renderer_->ResolveOffscreenExposureSource(view_intent);
  if (!exposure_source) {
    LOG_F(ERROR,
      "Offscreen exposure source is no longer available; execution rejected");
    return false;
  }

  auto& scene = *scene_source_.scene;
  PrepareSceneForDrawing(scene);

  auto camera_node = view_intent.camera.value();
  auto resolver = SceneCameraViewResolver {
    [camera_node](const ViewId& /*view_id*/) -> oxygen::scene::SceneNode {
      return camera_node;
    },
    view_intent.view.viewport,
    view_intent.view.scissor,
  };
  auto resolved_view = resolver(view_intent.id);

  if (const auto issue = renderer_->CheckFrameSession(FrameSessionInput {
        .frame_slot = frame_context.GetFrameSlot(),
        .frame_sequence = frame_context.GetFrameSequenceNumber(),
      })) {
    LOG_F(
      ERROR, "Offscreen render inside the frame rejected: {}", issue->message);
    return false;
  }
  auto& scene_renderer = renderer_->EnsureSceneRenderer(&view_intent);
  // Starts the scene renderer's frame only if the host has not; the host
  // view family resets its own products when it renders.
  scene_renderer.OnStandaloneFrameStart(frame_context.GetFrameSequenceNumber(),
    frame_context.GetFrameSlot(), std::nullopt);
  renderer_->scene_renderer_started_frame_
    = frame_context.GetFrameSequenceNumber();

  auto render_context = RenderContext {};
  renderer_->WireContext(render_context);
  render_context.frame_slot = frame_context.GetFrameSlot();
  render_context.frame_sequence = frame_context.GetFrameSequenceNumber();
  render_context.scene = scene_source_.scene;
  render_context.pass_target = output_target_.framebuffer;
  render_context.view_outputs.insert_or_assign(
    view_intent.id, output_target_.framebuffer);

  render_context.frame_views.push_back(RenderContext::ViewExecutionEntry {
    .view_id = view_intent.id,
    .exposure_view_id = exposure_source->first,
    .view_state_handle = view_intent.view_state_handle,
    .exposure_view_state_handle = exposure_source->second,
    .is_scene_view = true,
    .is_reflection_capture = false,
    .with_atmosphere = view_intent.with_atmosphere,
    .with_height_fog = view_intent.with_height_fog,
    .with_local_fog = view_intent.with_local_fog,
    .debug_name = std::string(view_intent.name),
    .view_kind = view_intent.view_kind,
    .feature_profile = view_intent.feature_profile,
    .feature_mask = view_intent.feature_mask,
    .produced_aux_outputs = {},
    .consumed_aux_outputs = {},
    .resolved_aux_inputs = {},
    .composition_view = observer_ptr<const CompositionView> { &view_intent },
    .shading_mode_override = view_intent.shading_mode,
    .render_mode_override = view_intent.force_wireframe
      ? std::optional<RenderMode> { RenderMode::kWireframe }
      : view_intent.render_settings.render_mode,
    .shader_debug_mode_override = view_intent.render_settings.shader_debug_mode,
    .resolved_view = observer_ptr<const ResolvedView> { &resolved_view },
    .render_target = output_target_.framebuffer,
    .composite_source = output_target_.framebuffer,
    .primary_target = output_target_.framebuffer,
    .exposure_override = view_intent.render_settings.exposure,
  });

  if (!scene_renderer.OnRender(render_context)) {
    return false;
  }
  FinalizeOffscreenOutputProduct(*renderer_, *output_target_.framebuffer);
  executed_sequence_ = frame_context.GetFrameSequenceNumber();
  return true;
}

auto Renderer::ValidatedOffscreenSceneSession::Execute() -> co::Co<bool>
{
  co_return ExecuteNow();
}

auto Renderer::ValidatedOffscreenSceneSession::IsOutputCaptureEligible() const
  -> bool
{
  if (!executed_sequence_ || !renderer_) {
    return false;
  }
  const auto status = renderer_->InspectViewRenderStatus(GetViewId());
  return status && status->IsCaptureEligible(*executed_sequence_);
}

Renderer::OffscreenSceneFacade::OffscreenSceneFacade(
  Renderer& renderer) noexcept
  : renderer_(observer_ptr { &renderer })
{
}

auto Renderer::OffscreenSceneFacade::SetFrameSession(FrameSessionInput session)
  -> OffscreenSceneFacade&
{
  frame_session_.emplace(session);
  return *this;
}

auto Renderer::OffscreenSceneFacade::SetSceneSource(SceneSourceInput scene)
  -> OffscreenSceneFacade&
{
  scene_source_.emplace(scene);
  return *this;
}

auto Renderer::OffscreenSceneFacade::SetViewIntent(
  const OffscreenSceneViewInput& view) -> OffscreenSceneFacade&
{
  view_intent_.emplace(view);
  return *this;
}

auto Renderer::OffscreenSceneFacade::SetOutputTarget(OutputTargetInput target)
  -> OffscreenSceneFacade&
{
  output_target_.emplace(target);
  return *this;
}

auto Renderer::OffscreenSceneFacade::SetPipeline(
  OffscreenPipelineInput pipeline) -> OffscreenSceneFacade&
{
  pipeline_.emplace(pipeline);
  return *this;
}

auto Renderer::OffscreenSceneFacade::CanFinalize() const -> bool
{
  return frame_session_.has_value() && scene_source_.has_value()
    && view_intent_.has_value() && output_target_.has_value();
}

auto Renderer::OffscreenSceneFacade::Validate() const -> ValidationReport
{
  auto report = ValidationReport {};

  if (!frame_session_.has_value()) {
    report.issues.push_back(ValidationIssue {
      .code = "frame_session.missing",
      .message = "Offscreen scene requires a frame session",
    });
  } else if (auto issue = renderer_->CheckFrameSession(*frame_session_)) {
    report.issues.push_back(std::move(*issue));
  } else if (!std::isfinite(frame_session_->delta_time_seconds)
    || frame_session_->delta_time_seconds < 0.0F) {
    report.issues.push_back(ValidationIssue {
      .code = "frame_session.invalid_delta_time",
      .message = "Offscreen scene requires a finite nonnegative delta time",
    });
  }

  if (!scene_source_.has_value() || scene_source_->scene == nullptr) {
    report.issues.push_back(ValidationIssue {
      .code = "scene_source.missing",
      .message = "Offscreen scene requires a live scene source",
    });
  }

  if (!view_intent_.has_value()) {
    report.issues.push_back(ValidationIssue {
      .code = "view_intent.missing",
      .message = "Offscreen scene requires a view intent",
    });
  } else {
    const auto& view_intent = view_intent_->ViewIntent();
    if (view_intent.id == kInvalidViewId) {
      report.issues.push_back(ValidationIssue {
        .code = "view_intent.invalid_id",
        .message = "Offscreen scene requires a valid view id",
      });
    }
    if (!renderer_->ResolveOffscreenExposureSource(view_intent)) {
      report.issues.push_back(ValidationIssue {
        .code = "view_intent.invalid_exposure_source",
        .message = "Offscreen exposure requires unique state ownership; "
                   "sharing requires distinct persistent participants",
      });
    }
    auto camera = view_intent.camera.value_or(scene::SceneNode {});
    if (!camera.IsAlive() || !camera.HasCamera()) {
      report.issues.push_back(ValidationIssue {
        .code = "view_intent.invalid_camera",
        .message = "Offscreen scene requires a live camera node",
      });
    }
  }

  if (!output_target_.has_value() || output_target_->framebuffer == nullptr) {
    report.issues.push_back(ValidationIssue {
      .code = "output_target.missing",
      .message = "Offscreen scene requires an output target framebuffer",
    });
  } else if (ResolveFramebufferColorTexture(*output_target_->framebuffer)
    == nullptr) {
    report.issues.push_back(ValidationIssue {
      .code = "output_target.invalid_framebuffer",
      .message
      = "Offscreen scene requires an output framebuffer with a color target",
    });
  }

  const auto pipeline_input
    = pipeline_.has_value() ? *pipeline_ : OffscreenPipelineInput {};
  const auto profile_spec
    = ResolveViewFeatureProfileSpec(pipeline_input.feature_profile);
  const auto capability_validation = renderer_->ValidateCapabilityRequirements(
    profile_spec.capability_requirements);
  if (!capability_validation.Ok()) {
    report.issues.push_back(ValidationIssue {
      .code = "pipeline.missing_required_capabilities",
      .message = fmt::format(
        "Offscreen scene profile '{}' is missing required capabilities: {}",
        ToString(pipeline_input.feature_profile),
        to_string(capability_validation.missing_required)),
    });
  }

  return report;
}

auto Renderer::OffscreenSceneFacade::Finalize()
  -> oxygen::Result<ValidatedOffscreenSceneSession, ValidationReport>
{
  auto report = Validate();
  if (!report.Ok()) {
    return oxygen::Err(std::move(report));
  }

  CHECK_F(frame_session_.has_value() && scene_source_.has_value()
      && view_intent_.has_value() && output_target_.has_value(),
    "Offscreen scene validation admitted an incomplete session");
  const auto pipeline_input = pipeline_.value_or(OffscreenPipelineInput {});
  return oxygen::Ok(ValidatedOffscreenSceneSession(*renderer_, *frame_session_,
    *scene_source_, *view_intent_, *output_target_, pipeline_input));
}

} // namespace oxygen::vortex
