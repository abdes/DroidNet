//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Shaders.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Profiling/GpuEventScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Vortex/Diagnostics/Internal/GpuWorkStageTable.h>
#include <Oxygen/Vortex/Diagnostics/ShaderDebugModeRegistry.h>
#include <Oxygen/Vortex/Internal/BindlessRootBindings.h>
#include <Oxygen/Vortex/Internal/ViewportClamp.h>
#include <Oxygen/Vortex/Lighting/Internal/LightEvaluationRecords.h>
#include <Oxygen/Vortex/Lighting/Passes/DeferredLightPass.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredLightingPassConstants.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredLightingState.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredShadowInputs.h>
#include <Oxygen/Vortex/PostProcess/Passes/ExposurePass.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>

namespace oxygen::vortex::lighting {

namespace {

  namespace bindless_d3d12 = oxygen::bindless::generated::d3d12;

  //! Pixels of a group of `DeferredLightingCS`, on each side.
  constexpr auto kGroupSide = 8U;

  auto RequireKnownPersistentState(graphics::CommandRecorder& recorder,
    const graphics::Texture& texture) -> void
  {
    if (!recorder.IsResourceTracked(texture)
      && !recorder.AdoptKnownResourceState(texture)) {
      auto initial = texture.GetDescriptor().initial_state;
      if (initial == graphics::ResourceStates::kUnknown
        || initial == graphics::ResourceStates::kUndefined) {
        initial = texture.GetDescriptor().is_render_target
          ? graphics::ResourceStates::kRenderTarget
          : graphics::ResourceStates::kShaderResource;
      }
      recorder.BeginTrackingResourceState(texture, initial, false);
    }
  }

  //! The part of the scene textures that the view covers.
  auto MakeConstants(const RenderContext& ctx, const glm::uvec2 extent)
    -> DeferredLightingPassConstants
  {
    auto area = vortex::internal::ClampedViewportState {
      .viewport = vortex::internal::FullViewportForExtent(extent.x, extent.y),
    };
    area.scissors = vortex::internal::ScissorsFromViewport(area.viewport);
    if (const auto& view = ctx.current_view.resolved_view; view != nullptr) {
      area = vortex::internal::ResolveClampedViewportState(
        view->Viewport(), view->Scissor(), extent.x, extent.y);
    }
    const auto first = glm::uvec2 { area.scissors.left, area.scissors.top };
    return {
      .first_pixel = first,
      .pixel_count
      = glm::uvec2 { area.scissors.right, area.scissors.bottom } - first,
      .viewport_origin_px = { area.viewport.top_left_x,
        area.viewport.top_left_y, },
      .viewport_extent_px = { area.viewport.width, area.viewport.height },
      .inverse_texture_extent = glm::vec2 { 1.0F } / glm::vec2 { extent },
    };
  }

  auto DescribeShadows(
    const ShadowFrameData& shadows, DeferredLightingState& state) -> void
  {
    if (!shadows.cascades.empty()) {
      state.consumed_directional_shadow_product = true;
      state.directional_shadow_cascade_count
        = static_cast<std::uint32_t>(shadows.cascades.size());
      for (const auto& family : shadows.directional_records) {
        state.directional_shadow_surface_srvs.push_back(
          shadows.cascades.at(family.first_cascade.get()).surface_srv);
      }
    }
    if (!shadows.projected_local_records.empty()) {
      state.consumed_spot_shadow_product = true;
      state.spot_shadow_count
        = static_cast<std::uint32_t>(shadows.projected_local_records.size());
      state.spot_shadow_surface_srv
        = shadows.projected_local_records.front().surface_srv;
    }
    if (!shadows.cube_local_records.empty()) {
      state.consumed_point_shadow_product = true;
      state.point_shadow_count
        = static_cast<std::uint32_t>(shadows.cube_local_records.size());
      state.point_shadow_surface_srv
        = shadows.cube_local_records.front().surface_srv;
    }
  }

  auto MakePipeline(const ShaderDebugMode debug_mode)
    -> graphics::ComputePipelineDesc
  {
    static const auto root_bindings
      = vortex::internal::BuildVortexRootBindings();
    auto defines = std::vector<graphics::ShaderDefine> {};
    if (const auto term = GetShaderDebugModeInfo(debug_mode).shader_define;
      !term.empty()) {
      defines.push_back({ .name = std::string(term), .value = "1" });
    }
    return graphics::ComputePipelineDesc::Builder {}
      .SetComputeShader({
        .stage = ShaderType::kCompute,
        .source_path = "Vortex/Services/Lighting/DeferredLighting.hlsl",
        .entry_point = "DeferredLightingCS",
        .defines = std::move(defines),
      })
      .SetRootBindings(root_bindings)
      .SetDebugName("Vortex.DeferredLighting")
      .Build();
  }

} // namespace

DeferredLightPass::DeferredLightPass(Renderer& renderer)
  : renderer_(renderer)
{
}

DeferredLightPass::~DeferredLightPass() = default;

auto DeferredLightPass::OnFrameStart(
  const frame::SequenceNumber sequence, const frame::Slot slot) -> void
{
  if (constants_) {
    constants_->OnFrameStart(sequence, slot);
  }
}

auto DeferredLightPass::Record(RenderContext& ctx,
  graphics::CommandRecorder& recorder, const SceneTextures& scene_textures,
  const internal::LightEvaluationRecords& lights,
  const DeferredShadowInputs& shadows) -> std::optional<DeferredLightingState>
{
  // Cache the owning label; steady-state scope entry needs no label allocation.
  static const auto kProfile = profiling::CpuProfileScopeDesc {
    .label = "Vortex.Lighting.RecordDeferred",
    .category = profiling::ProfileCategory::kPass,
  };
  const auto profile = profiling::CpuProfileScope(kProfile);
  auto state = DeferredLightingState {};
  const auto gfx = renderer_.GetGraphics();
  if (gfx == nullptr || !ctx.view_constants.IsValid()) {
    return state;
  }
  const auto terms = GetShaderDebugModeInfo(ctx.shader_debug_mode).lighting;
  if (terms.directional) {
    state.directional_light_count
      = static_cast<std::uint32_t>(lights.directional.size());
  }
  if (terms.local) {
    state.local_light_count = static_cast<std::uint32_t>(lights.local.size());
  }
  if (state.directional_light_count == 0U && state.local_light_count == 0U) {
    return state;
  }
  if (shadows.data != nullptr) {
    DescribeShadows(*shadows.data, state);
  }

  auto constants = MakeConstants(ctx, scene_textures.GetExtent());
  constants.directional_lights = state.directional_light_count != 0U ? 1U : 0U;
  constants.local_lights = state.local_light_count != 0U ? 1U : 0U;
  if (!constants_) {
    constants_.emplace(observer_ptr { gfx.get() },
      renderer_.GetLightingStagingProvider(),
      static_cast<std::uint32_t>(sizeof(DeferredLightingPassConstants)),
      observer_ptr { &renderer_.GetInlineTransfersCoordinator() },
      "LightingService.DeferredLighting.Constants");
  }
  constants_->OnFrameStart(ctx.frame_sequence, ctx.frame_slot);
  auto allocation = constants_->Allocate(1U);
  if (!allocation) {
    LOG_F(ERROR, "Constants of the deferred lighting pass not allocated: {}",
      allocation.error().message());
    return std::nullopt;
  }
  if (!allocation->TryWriteObject(constants)) {
    LOG_F(ERROR, "Constants of the deferred lighting pass not written");
    return std::nullopt;
  }

  // The owning label is initialized once, even when GPU tracing is disabled.
  static const auto kStageProfile = profiling::GpuProfileScopeDesc {
    .label = std::string(gpu_work::kDeferredLightingLabel),
    .granularity = profiling::ProfileGranularity::kTelemetry,
    .category = profiling::ProfileCategory::kPass,
  };
  const graphics::GpuEventScope stage_scope(recorder, kStageProfile);

  if (const auto& frame = ctx.current_view.frame_exposure) {
    const auto& status = *frame->current_state->status_buffer;
    if (!recorder.IsResourceTracked(status)
      && !recorder.AdoptKnownResourceState(status)) {
      recorder.BeginTrackingResourceState(
        status, graphics::ResourceStates::kCommon, false);
    }
    recorder.RequireResourceState(
      status, graphics::ResourceStates::kUnorderedAccess);
  }
  for (const auto surfaces : {
         shadows.directional_surfaces,
         shadows.spot_surfaces,
         shadows.point_surfaces,
       }) {
    for (const auto& surface : surfaces) {
      if (!surface) {
        continue;
      }
      const auto managed
        = gfx->GetResourceRegistry().InspectManagedIdentity(*surface);
      if (managed && !recorder.RetainsRegistration(*managed)) {
        throw std::logic_error(
          "Deferred lighting requires its local-shadow read set");
      }
      RequireKnownPersistentState(recorder, *surface);
      recorder.RequireResourceState(
        *surface, graphics::ResourceStates::kShaderResource);
    }
  }
  const auto& scene_color = scene_textures.GetSceneColor();
  const auto& scene_depth = scene_textures.GetSceneDepth();
  RequireKnownPersistentState(recorder, scene_color);
  RequireKnownPersistentState(recorder, scene_depth);
  recorder.RequireResourceState(
    scene_color, graphics::ResourceStates::kUnorderedAccess);
  recorder.RequireResourceState(scene_depth,
    graphics::ResourceStates::kDepthRead
      | graphics::ResourceStates::kShaderResource);
  for (const auto* gbuffer : {
         &scene_textures.GetGBufferNormal(),
         &scene_textures.GetGBufferMaterial(),
         &scene_textures.GetGBufferBaseColor(),
         &scene_textures.GetGBufferCustomData(),
       }) {
    RequireKnownPersistentState(recorder, *gbuffer);
    recorder.RequireResourceState(
      *gbuffer, graphics::ResourceStates::kShaderResource);
  }
  recorder.FlushBarriers();

  recorder.SetPipelineState(MakePipeline(ctx.shader_debug_mode));
  recorder.SetComputeRootConstantBufferView(
    static_cast<std::uint32_t>(bindless_d3d12::RootParam::kViewConstants),
    ctx.view_constants.GpuAddress());
  recorder.SetComputeRoot32BitConstant(
    static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants),
    allocation->srv.get(), 1U);
  const auto groups
    = (constants.pixel_count + glm::uvec2 { kGroupSide - 1U }) / kGroupSide;
  recorder.Dispatch(groups.x, groups.y, 1U);
  state.accumulated_into_scene_color = true;

  recorder.RequireResourceState(
    scene_color, graphics::ResourceStates::kRenderTarget);
  recorder.RequireResourceState(
    scene_depth, graphics::ResourceStates::kDepthRead);
  return state;
}

} // namespace oxygen::vortex::lighting
