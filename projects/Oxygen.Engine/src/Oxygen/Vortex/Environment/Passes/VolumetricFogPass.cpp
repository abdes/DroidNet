//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint3.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Core/Bindless/Generated.BindlessAbi.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/DescriptorAllocator.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Shaders.h>
#include <Oxygen/Graphics/Common/SubmissionCallback.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/DescriptorVisibility.h>
#include <Oxygen/Graphics/Common/Types/ResourceAccessMode.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Graphics/Common/Types/ResourceViewType.h>
#include <Oxygen/Profiling/GpuEventScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Vortex/Diagnostics/Internal/GpuWorkStageTable.h>
#include <Oxygen/Vortex/Environment/Internal/AtmosphereGpuPacking.h>
#include <Oxygen/Vortex/Environment/Internal/AtmosphereState.h>
#include <Oxygen/Vortex/Environment/Internal/LocalFogVolumeState.h>
#include <Oxygen/Vortex/Environment/Passes/VolumetricFogPass.h>
#include <Oxygen/Vortex/Environment/Types/AtmosphereLightModel.h>
#include <Oxygen/Vortex/Internal/BindlessRootBindings.h>
#include <Oxygen/Vortex/Internal/RetainedTexturePool.h>
#include <Oxygen/Vortex/PostProcess/Passes/ExposurePass.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>

namespace oxygen::vortex::environment {

namespace {

  namespace bindless_d3d12 = oxygen::bindless::generated::d3d12;

  constexpr std::uint32_t kThreadGroupSizeX = 4U;
  constexpr std::uint32_t kThreadGroupSizeY = 4U;
  constexpr std::uint32_t kThreadGroupSizeZ = 4U;
  constexpr std::uint32_t kIntegrationGroupSizeXY = 8U;
  constexpr std::uint32_t kTileSizePixels = 8U;
  // UE default r.VolumetricFog.GridSizeZ: 64 slices keep shafts and the
  // ground boundary resolved over kilometre fog distances.
  constexpr std::uint32_t kDepthResolution = 64U;
  constexpr float kDefaultVolumetricDistanceMeters = 100000.0F;
  constexpr float kUeVolumetricFogDepthDistributionScale = 32.0F;
  // UE's CalculateGridZParams (RenderUtils.h) spaces the first slice
  // `NearOffset = .095 * 100` past the near plane. That is in UE units,
  // centimetres: 9.5 cm, not 9.5 m. Vortex works in metres; a 9.5 m offset
  // removes every froxel nearer than ~10 m.
  constexpr float kUeFroxelNearOffsetMeters = 0.095F;
  constexpr float kUeVolumetricFogHistoryWeight = 0.9F;
  constexpr std::uint32_t kUeVolumetricFogMaxHistoryMissSamples = 16U;
  constexpr std::uint32_t kHaltonBaseX = 2U;
  constexpr std::uint32_t kHaltonBaseY = 3U;
  constexpr std::uint32_t kHaltonBaseZ = 5U;
  constexpr float kGridParamTolerance = 1.0e-4F;
  // Henyey-Greenstein g stays inside (-1, 1).
  constexpr float kMaxScatteringDistribution = 0.99F;

  auto Halton(std::uint32_t index, const std::uint32_t base) noexcept -> float
  {
    auto result = 0.0F;
    auto fraction = 1.0F / static_cast<float>(base);
    while (index > 0U) {
      result += fraction * static_cast<float>(index % base);
      index /= base;
      fraction /= static_cast<float>(base);
    }
    return result;
  }

  auto VolumetricFogTemporalRandom(const frame::SequenceNumber frame_number,
    const bool jitter_enabled) noexcept -> glm::vec4
  {
    if (!jitter_enabled) {
      return { 0.5F, 0.5F, 0.5F, 0.0F };
    }

    const auto halton_index
      = static_cast<std::uint32_t>(frame_number.get() & 1023U);
    return { Halton(halton_index, kHaltonBaseX),
      Halton(halton_index, kHaltonBaseY), Halton(halton_index, kHaltonBaseZ),
      0.0F };
  }

  auto BuildPipelineDesc(const char* entry_point, const char* debug_name)
    -> graphics::ComputePipelineDesc
  {
    auto root_bindings = vortex::internal::BuildVortexRootBindings();
    return graphics::ComputePipelineDesc::Builder {}
      .SetComputeShader(graphics::ShaderRequest {
        .stage = ShaderType::kCompute,
        .source_path = "Vortex/Services/Environment/VolumetricFog.hlsl",
        .entry_point = entry_point,
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName(debug_name)
      .Build();
  }

  auto MakeTextureViewDesc(const graphics::ResourceViewType view_type,
    const Format format) -> graphics::TextureViewDescription
  {
    return graphics::TextureViewDescription {
      .view_type = view_type,
      .visibility = graphics::DescriptorVisibility::kShaderVisible,
      .format = format,
      .dimension = TextureType::kTexture3D,
      .sub_resources = graphics::TextureSubResourceSet::EntireTexture(),
      .is_read_only_dsv = false,
    };
  }

  auto TrackTextureFromKnownOrInitial(graphics::CommandRecorder& recorder,
    const graphics::Texture& texture) -> void
  {
    if (recorder.IsResourceTracked(texture)
      || recorder.AdoptKnownResourceState(texture)) {
      return;
    }

    auto initial = texture.GetDescriptor().initial_state;
    if (initial == graphics::ResourceStates::kUnknown
      || initial == graphics::ResourceStates::kUndefined) {
      initial = graphics::ResourceStates::kCommon;
    }
    recorder.BeginTrackingResourceState(texture, initial, true);
  }

  auto ResolveGridWidth(const ResolvedView& view) -> std::uint32_t
  {
    return std::max(1U,
      (static_cast<std::uint32_t>(std::ceil(view.Viewport().width))
        + (kTileSizePixels - 1U))
        / kTileSizePixels);
  }

  auto ResolveGridHeight(const ResolvedView& view) -> std::uint32_t
  {
    return std::max(1U,
      (static_cast<std::uint32_t>(std::ceil(view.Viewport().height))
        + (kTileSizePixels - 1U))
        / kTileSizePixels);
  }

  auto CalculateUeGridZParams(const float start_distance_m,
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters) - UE's order
    const float near_plane_m, const float far_plane_m,
    const std::uint32_t grid_size_z) -> glm::vec3
  {
    const auto near_plane
      = static_cast<double>(std::max(near_plane_m, start_distance_m));
    const auto slice_count = static_cast<double>(std::max(grid_size_z, 1U));
    const auto depth_distribution
      = static_cast<double>(kUeVolumetricFogDepthDistributionScale);
    const auto near_with_offset
      = near_plane + static_cast<double>(kUeFroxelNearOffsetMeters);
    const auto far_plane = static_cast<double>(
      std::max(far_plane_m, static_cast<float>(near_with_offset + 1.0)));
    const auto far_minus_near = std::max(far_plane - near_with_offset, 1.0e-6);
    const auto depth_exp = std::exp2(slice_count / depth_distribution);
    const auto offset
      = (far_plane - (near_with_offset * depth_exp)) / far_minus_near;
    const auto scale = (1.0 - offset) / near_with_offset;

    return glm::vec3 { static_cast<float>(scale), static_cast<float>(offset),
      kUeVolumetricFogDepthDistributionScale };
  }

  auto NearlyEqual(const float left, const float right) -> bool
  {
    return std::abs(left - right) <= kGridParamTolerance;
  }

} // namespace

VolumetricFogPass::VolumetricFogPass(Renderer& renderer)
  : renderer_(renderer)
  , pass_constants_buffer_(observer_ptr { renderer.GetGraphics().get() },
      renderer.GetStagingProvider(),
      static_cast<std::uint32_t>(sizeof(PassConstants)),
      observer_ptr { &renderer.GetInlineTransfersCoordinator() },
      "Environment.VolumetricFog.PassConstants")
{
}

VolumetricFogPass::~VolumetricFogPass()
{
  live_textures_.clear();
  while (!history_by_view_.empty()) {
    ClearHistory(history_by_view_.begin()->first);
  }
  if (output_pool_) {
    output_pool_->Clear();
  }
  if (scattering_pool_) {
    scattering_pool_->Clear();
  }
}

auto VolumetricFogPass::RemoveViewState(const ViewId view_id) -> void
{
  if (output_pool_) {
    output_pool_->RemoveView(view_id);
  }
  if (scattering_pool_) {
    scattering_pool_->RemoveView(view_id);
  }
  ClearHistory(view_id);
}

auto VolumetricFogPass::ClearHistory(const ViewId view_id) -> void
{
  const auto found = history_by_view_.find(view_id);
  if (found == history_by_view_.end()) {
    return;
  }
  if (auto gfx = renderer_.GetGraphics()) {
    gfx->RegisterDeferredRelease(std::move(found->second.frame_exposure));
  }
  history_by_view_.erase(found);
}

auto VolumetricFogPass::OnFrameStart(
  const frame::SequenceNumber sequence, const frame::Slot slot) -> void
{
  if (exposure_frame_ != sequence) {
    exposure_readers_.at(slot.get()).clear();
    exposure_frame_ = sequence;
  }
  live_textures_.clear();
  if (output_pool_) {
    output_pool_->OnFrameStart(sequence);
  }
  if (scattering_pool_) {
    scattering_pool_->OnFrameStart(sequence);
  }
  pass_constants_buffer_.OnFrameStart(sequence, slot);
}

auto VolumetricFogPass::GridExtent(const ResolvedView& view) -> glm::uvec3
{
  return { ResolveGridWidth(view), ResolveGridHeight(view), kDepthResolution };
}

auto VolumetricFogPass::Record(RenderContext& ctx,
  graphics::CommandRecorder& recorder,
  const internal::StableAtmosphereState& stable_state,
  const ShaderVisibleIndex distant_sky_light_lut_srv,
  const internal::LocalFogVolumeState::ViewProducts* local_fog_products)
  -> RecordState
{
  const auto& volumetric = stable_state.view_products.volumetric_fog;
  auto state = RecordState {};
  state.requested = ctx.current_view.view_id != kInvalidViewId
    && ctx.current_view.with_height_fog && volumetric.enabled
    && ctx.current_view.resolved_view != nullptr;
  if (!state.requested
    || !renderer_.HasCapability(
      RendererCapabilityFamily::kEnvironmentLighting)) {
    RemoveViewState(ctx.current_view.view_id);
    return state;
  }

  auto gfx = renderer_.GetGraphics();
  if (gfx == nullptr) {
    RemoveViewState(ctx.current_view.view_id);
    return state;
  }
  if (!ctx.view_constants.IsValid()) {
    RemoveViewState(ctx.current_view.view_id);
    return state;
  }

  if (!output_pool_) {
    output_pool_
      = std::make_unique<::oxygen::vortex::internal::RetainedTexturePool>(gfx);
    output_pool_->OnFrameStart(ctx.frame_sequence);
  }
  if (!scattering_pool_) {
    scattering_pool_
      = std::make_unique<::oxygen::vortex::internal::RetainedTexturePool>(gfx);
    scattering_pool_->OnFrameStart(ctx.frame_sequence);
  }
  const auto recyclable = ctx.current_view.view_id != kInvalidViewId
    && ctx.current_view.view_state_handle
      != CompositionView::kInvalidViewStateHandle;
  const auto& resolved_view = *ctx.current_view.resolved_view;
  const auto extent = GridExtent(resolved_view);
  const auto width = extent.x;
  const auto height = extent.y;
  const auto depth = extent.z;
  const auto texture_desc = graphics::TextureDesc {
    .width = width,
    .height = height,
    .depth = depth,
    .array_size = 1U,
    .mip_levels = 1U,
    .sample_count = 1U,
    .sample_quality = 0U,
    .format = ctx.current_view.hdr_color_format.value_or(Format::kRGBA16Float),
    .texture_type = TextureType::kTexture3D,
    .debug_name = "Vortex.Environment.IntegratedLightScattering",
    .is_shader_resource = true,
    .is_render_target = false,
    .is_uav = true,
    .is_typeless = false,
    .is_shading_rate_surface = false,
    .clear_value = {},
    .use_clear_value = false,
    .initial_state = graphics::ResourceStates::kCommon,
    .cpu_access = graphics::ResourceAccessMode::kImmutable,
  };
  auto texture
    = output_pool_->Acquire(ctx.current_view.view_id, texture_desc, recyclable);
  // Light scattering is kept in FP32 so its reprojection as history carries
  // no storage error; only the integrated product may narrow to FP16.
  auto scattering_desc = texture_desc;
  scattering_desc.format = Format::kRGBA32Float;
  scattering_desc.debug_name
    = "Vortex.Environment.VolumetricFogLightScattering";
  auto scattering_texture = scattering_pool_->Acquire(
    ctx.current_view.view_id, scattering_desc, recyclable);
  if (texture == nullptr || scattering_texture == nullptr) {
    RemoveViewState(ctx.current_view.view_id);
    return state;
  }
  auto& registry = gfx->GetResourceRegistry();
  bool texture_committed = false;
  auto retire_unpublished = ScopeGuard([&] noexcept -> void {
    if (!texture_committed) {
      output_pool_->RemoveView(ctx.current_view.view_id);
      scattering_pool_->RemoveView(ctx.current_view.view_id);
      texture.reset();
      scattering_texture.reset();
    }
  });

  auto& allocator = gfx->GetDescriptorAllocator();
  auto srv_handle
    = allocator.AllocateBindless(bindless::generated::kTexturesDomain,
      graphics::ResourceViewType::kTexture_SRV);
  if (!srv_handle.IsValid()) {
    throw std::runtime_error(
      "VolumetricFogPass: failed to allocate SRV descriptor");
  }
  const auto integrated_srv = allocator.GetShaderVisibleIndex(srv_handle);
  registry.RegisterView(*texture, std::move(srv_handle),
    MakeTextureViewDesc(graphics::ResourceViewType::kTexture_SRV,
      texture->GetDescriptor().format));

  auto uav_handle
    = allocator.AllocateBindless(bindless::generated::kTexturesDomain,
      graphics::ResourceViewType::kTexture_UAV);
  if (!uav_handle.IsValid()) {
    throw std::runtime_error(
      "VolumetricFogPass: failed to allocate UAV descriptor");
  }
  const auto integrated_uav = allocator.GetShaderVisibleIndex(uav_handle);
  registry.RegisterView(*texture, std::move(uav_handle),
    MakeTextureViewDesc(graphics::ResourceViewType::kTexture_UAV,
      texture->GetDescriptor().format));

  auto scattering_srv_handle
    = allocator.AllocateBindless(bindless::generated::kTexturesDomain,
      graphics::ResourceViewType::kTexture_SRV);
  auto scattering_uav_handle
    = allocator.AllocateBindless(bindless::generated::kTexturesDomain,
      graphics::ResourceViewType::kTexture_UAV);
  if (!scattering_srv_handle.IsValid() || !scattering_uav_handle.IsValid()) {
    throw std::runtime_error(
      "VolumetricFogPass: failed to allocate light-scattering descriptors");
  }
  const auto scattering_srv
    = allocator.GetShaderVisibleIndex(scattering_srv_handle);
  const auto scattering_uav
    = allocator.GetShaderVisibleIndex(scattering_uav_handle);
  registry.RegisterView(*scattering_texture, std::move(scattering_srv_handle),
    MakeTextureViewDesc(
      graphics::ResourceViewType::kTexture_SRV, Format::kRGBA32Float));
  registry.RegisterView(*scattering_texture, std::move(scattering_uav_handle),
    MakeTextureViewDesc(
      graphics::ResourceViewType::kTexture_UAV, Format::kRGBA32Float));

  const auto& height_fog = stable_state.view_products.height_fog;
  const auto& sky_light = stable_state.view_products.sky_light;
  const auto start_distance = std::max(volumetric.start_distance, 0.0F);
  const auto fallback_distance = ctx.current_view.resolved_view != nullptr
    ? std::max(
        ctx.current_view.resolved_view->FarPlane(), start_distance + 1.0F)
    : kDefaultVolumetricDistanceMeters;
  const auto end_distance
    = std::max(volumetric.distance > start_distance ? volumetric.distance
                                                    : fallback_distance,
      start_distance + 1.0F);
  const auto height_fog_media_requested = height_fog.enabled
    && height_fog.enable_height_fog
    && (height_fog.fog_density > 0.0F || height_fog.second_fog_density > 0.0F);
  const auto sky_light_injection_requested = sky_light.enabled
    && sky_light.volumetric_scattering_intensity > 0.0F
    && sky_light.diffuse_intensity > 0.0F;
  const auto sky_light_injection_ready
    = sky_light_injection_requested && distant_sky_light_lut_srv.IsValid();

  // Byte offsets mirror the HLSL VolumetricFogPassConstants layout.
  static_assert(offsetof(PassConstants, light_scattering_srv) == 532U);
  static_assert(offsetof(PassConstants, exposure_fp16_store) == 536U);
  static_assert(offsetof(PassConstants, previous_error_bounds_srv) == 540U);
  auto constants = PassConstants {};
  constants.exposure_fp16_store
    = texture->GetDescriptor().format == Format::kRGBA16Float ? 1U : 0U;
  constants.output_header.output_texture_uav = scattering_uav.get();
  constants.output_header.output_width = width;
  constants.output_header.output_height = height;
  constants.output_header.output_depth = depth;
  constants.grid.start_distance_m = start_distance;
  constants.grid.end_distance_m = end_distance;
  constants.grid.near_fade_in_distance_m
    = std::max(volumetric.near_fade_in_distance, 0.0F);
  constants.grid.global_extinction_scale
    = std::max(volumetric.extinction_scale, 0.0F);
  const auto grid_z_params = CalculateUeGridZParams(
    start_distance, resolved_view.NearPlane(), end_distance, depth);
  const auto temporal_reprojection_enabled
    = renderer_.GetVolumetricFogTemporalReprojectionEnabled()
    && ctx.current_view.view_state_handle
      != CompositionView::kInvalidViewStateHandle;
  const auto temporal_jitter_enabled = temporal_reprojection_enabled
    && renderer_.GetVolumetricFogJitterEnabled();
  const auto history_miss_supersample_count
    = std::min(renderer_.GetVolumetricFogHistoryMissSupersampleCount(),
      kUeVolumetricFogMaxHistoryMissSamples);
  for (std::uint32_t sample_index = 0U;
    sample_index < kUeVolumetricFogMaxHistoryMissSamples; ++sample_index) {
    // The samples are those of the last frames, or of none before the first.
    constexpr auto kNoFrame = frame::SequenceNumber { 0U };
    const auto frames_ago = frame::Count { sample_index };
    const auto sample_frame = ctx.frame_sequence - kNoFrame > frames_ago
      ? ctx.frame_sequence - frames_ago
      : kNoFrame;
    const auto jitter
      = VolumetricFogTemporalRandom(sample_frame, temporal_jitter_enabled);
    constants.temporal_history1.frame_jitter_offsets.at(sample_index)
      = { jitter.x, jitter.y, jitter.z, jitter.w };
  }
  HistoryEntry transient_history;
  if (!temporal_reprojection_enabled) {
    ClearHistory(ctx.current_view.view_id);
  }
  auto& history_entry = temporal_reprojection_enabled
    ? history_by_view_[ctx.current_view.view_id]
    : transient_history;
  // A repeated producer call in the same logical frame must not read the
  // current writable status allocation as its previous error certificate.
  const auto history_matches = temporal_reprojection_enabled
    && (!ctx.current_view.frame_exposure
      || history_entry.frame_exposure != ctx.current_view.frame_exposure)
    && !ctx.current_view.history_discontinuity && history_entry.valid
    && history_entry.texture != nullptr && history_entry.srv.IsValid()
    && history_entry.width == width && history_entry.height == height
    && history_entry.depth == depth
    && NearlyEqual(history_entry.start_distance_m, start_distance)
    && NearlyEqual(history_entry.end_distance_m, end_distance)
    && NearlyEqual(std::get<0>(history_entry.grid_z_params), grid_z_params.x)
    && NearlyEqual(std::get<1>(history_entry.grid_z_params), grid_z_params.y)
    && NearlyEqual(std::get<2>(history_entry.grid_z_params), grid_z_params.z);
  if (history_matches) {
    if (history_entry.frame_exposure) {
      constants.previous_frame_exposure_srv
        = history_entry.frame_exposure->srv_index.get();
      constants.previous_error_bounds_srv
        = history_entry.frame_exposure->current_state->status_srv_index.get();
      exposure_readers_.at(ctx.frame_slot.get())
        .push_back(history_entry.frame_exposure);
    }
    constants.temporal_history0.previous_light_scattering_srv
      = history_entry.srv.get();
    constants.temporal_history0.enabled = 1U;
    constants.temporal_history0.history_weight = kUeVolumetricFogHistoryWeight;
  }
  constants.temporal_history0.history_miss_supersample_count
    = temporal_reprojection_enabled ? history_miss_supersample_count : 1U;
  constants.grid_z.grid_z_params
    = { grid_z_params.x, grid_z_params.y, grid_z_params.z };
  constants.grid_z.directional_shadows_enabled
    = renderer_.GetVolumetricFogDirectionalShadowsEnabled() ? 1U : 0U;
  constants.media0.albedo_rgb
    = { volumetric.albedo.x, volumetric.albedo.y, volumetric.albedo.z };
  constants.media0.scattering_distribution
    = std::clamp(volumetric.scattering_distribution,
      -kMaxScatteringDistribution, kMaxScatteringDistribution);
  constants.media1.emissive_rgb
    = { volumetric.emissive.x, volumetric.emissive.y, volumetric.emissive.z };
  constants.media1.static_lighting_scattering_intensity
    = std::max(volumetric.static_lighting_scattering_intensity, 0.0F);
  if (height_fog_media_requested) {
    constants.height_fog0.primary_density
      = std::max(height_fog.fog_density, 0.0F);
    constants.height_fog0.primary_height_falloff
      = std::max(height_fog.fog_height_falloff, 0.0F);
    constants.height_fog0.primary_height_offset_m
      = height_fog.fog_height_offset;
    constants.height_fog0.secondary_density
      = std::max(height_fog.second_fog_density, 0.0F);
    constants.height_fog1.secondary_height_falloff
      = std::max(height_fog.second_fog_height_falloff, 0.0F);
    constants.height_fog1.secondary_height_offset_m
      = height_fog.second_fog_height_offset;
    constants.height_fog1.match_height_fog_factor = 0.5F;
    constants.height_fog1.enabled = 1U;
  }
  if (sky_light_injection_ready) {
    constants.sky_light0.distant_sky_light_lut_slot
      = distant_sky_light_lut_srv.get();
    constants.sky_light0.enabled = 1U;
    constants.sky_light0.volumetric_scattering_intensity
      = std::max(sky_light.volumetric_scattering_intensity, 0.0F);
    constants.sky_light0.diffuse_intensity
      = std::max(sky_light.diffuse_intensity, 0.0F);
    constants.sky_light1.tint_rgb
      = { sky_light.tint_rgb.x, sky_light.tint_rgb.y, sky_light.tint_rgb.z };
    constants.sky_light1.intensity_mul
      = std::max(sky_light.intensity_mul, 0.0F);
  }
  const auto local_fog_ready = renderer_.GetLocalFogRenderIntoVolumetricFog()
    && local_fog_products != nullptr && local_fog_products->prepared
    && local_fog_products->buffer_ready && local_fog_products->tile_data_ready
    && local_fog_products->instance_buffer_slot.IsValid()
    && local_fog_products->tile_data_texture_slot.IsValid()
    && local_fog_products->instance_count > 0U
    && local_fog_products->tile_resolution_x > 0U
    && local_fog_products->tile_resolution_y > 0U
    && local_fog_products->max_instances_per_tile > 0U;
  if (local_fog_ready) {
    constants.local_fog0.instance_buffer_slot
      = local_fog_products->instance_buffer_slot.get();
    constants.local_fog0.tile_data_texture_slot
      = local_fog_products->tile_data_texture_slot.get();
    constants.local_fog0.instance_count = local_fog_products->instance_count;
    constants.local_fog0.enabled = 1U;
    constants.local_fog1.tile_resolution_x
      = local_fog_products->tile_resolution_x;
    constants.local_fog1.tile_resolution_y
      = local_fog_products->tile_resolution_y;
    constants.local_fog1.max_instances_per_tile
      = local_fog_products->max_instances_per_tile;
    constants.local_fog1.global_start_distance_m
      = renderer_.GetLocalFogGlobalStartDistanceMeters();
    constants.local_fog2.max_density_into_volumetric_fog
      = renderer_.GetLocalFogMaxDensityIntoVolumetricFog();
    // Tiles are culled over view pixels, so a froxel finds its tile from its
    // pixel position, as UE does; the tile grid may overhang the view.
    constants.local_fog2.tile_pixel_size = renderer_.GetLocalFogTilePixelSize();
    constants.local_fog2.view_width = resolved_view.Viewport().width;
    constants.local_fog2.view_height = resolved_view.Viewport().height;
  }
  const auto light0 = internal::PackAtmosphereLight(
    stable_state.view_products.atmosphere_lights.at(0));
  constants.light0_direction_enabled = light0.direction_enabled;
  constants.light0_illuminance_rgb = light0.illuminance_rgb;
  const auto light1 = internal::PackAtmosphereLight(
    stable_state.view_products.atmosphere_lights.at(1));
  constants.light1_direction_enabled = light1.direction_enabled;
  constants.light1_illuminance_rgb = light1.illuminance_rgb;

  // The integration pass reads the light scattering and writes the product.
  auto integration_constants = constants;
  integration_constants.output_header.output_texture_uav = integrated_uav.get();
  integration_constants.light_scattering_srv = scattering_srv.get();

  auto constants_alloc = pass_constants_buffer_.Allocate(1U);
  auto integration_constants_alloc = pass_constants_buffer_.Allocate(1U);
  if (!constants_alloc.has_value()
    || !constants_alloc->TryWriteObject(constants)
    || !integration_constants_alloc.has_value()
    || !integration_constants_alloc->TryWriteObject(integration_constants)) {
    return state;
  }

  if (ctx.current_view.frame_exposure) {
    const auto& status
      = *ctx.current_view.frame_exposure->current_state->status_buffer;
    if (!recorder.IsResourceTracked(status)
      && !recorder.AdoptKnownResourceState(status)) {
      recorder.BeginTrackingResourceState(
        status, graphics::ResourceStates::kCommon, false);
    }
    recorder.RequireResourceState(
      status, graphics::ResourceStates::kUnorderedAccess);
  }
  TrackTextureFromKnownOrInitial(recorder, *texture);
  TrackTextureFromKnownOrInitial(recorder, *scattering_texture);
  recorder.RequireResourceState(
    *scattering_texture, graphics::ResourceStates::kUnorderedAccess);
  if (history_matches && history_entry.frame_exposure) {
    const auto& previous_p = *history_entry.frame_exposure->buffer;
    if (!recorder.IsResourceTracked(previous_p)
      && !recorder.AdoptKnownResourceState(previous_p)) {
      recorder.BeginTrackingResourceState(
        previous_p, graphics::ResourceStates::kShaderResource, false);
    }
    recorder.RequireResourceState(
      previous_p, graphics::ResourceStates::kShaderResource);
    const auto& previous_errors
      = *history_entry.frame_exposure->current_state->status_buffer;
    if (!recorder.IsResourceTracked(previous_errors)
      && !recorder.AdoptKnownResourceState(previous_errors)) {
      recorder.BeginTrackingResourceState(
        previous_errors, graphics::ResourceStates::kCommon, false);
    }
    recorder.RequireResourceState(
      previous_errors, graphics::ResourceStates::kShaderResource);
  }
  recorder.FlushBarriers();

  const auto bind_pass = [&](const ShaderVisibleIndex constants_srv) -> void {
    recorder.SetComputeRootConstantBufferView(
      static_cast<std::uint32_t>(bindless_d3d12::RootParam::kViewConstants),
      ctx.view_constants.GpuAddress());
    recorder.SetComputeRoot32BitConstant(
      static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants), 0U,
      0U);
    recorder.SetComputeRoot32BitConstant(
      static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants),
      constants_srv.get(), 1U);
  };

  const auto dispatch_x
    = (width + (kThreadGroupSizeX - 1U)) / kThreadGroupSizeX;
  const auto dispatch_y
    = (height + (kThreadGroupSizeY - 1U)) / kThreadGroupSizeY;
  const auto dispatch_z
    = (depth + (kThreadGroupSizeZ - 1U)) / kThreadGroupSizeZ;
  {
    graphics::GpuEventScope pass_scope(recorder, gpu_work::kVolumetricFogLabel,
      profiling::ProfileGranularity::kTelemetry,
      profiling::ProfileCategory::kPass);
    recorder.SetPipelineState(BuildPipelineDesc(
      "VortexVolumetricFogCS", "Vortex.Environment.VolumetricFog"));
    bind_pass(constants_alloc->srv);
    recorder.Dispatch(dispatch_x, dispatch_y, dispatch_z);

    // Each column accumulates every slice of the light scattering.
    recorder.RequireResourceState(
      *scattering_texture, graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(
      *texture, graphics::ResourceStates::kUnorderedAccess);
    recorder.FlushBarriers();
    recorder.SetPipelineState(
      BuildPipelineDesc("VortexVolumetricFogIntegrateCS",
        "Vortex.Environment.VolumetricFogIntegration"));
    bind_pass(integration_constants_alloc->srv);
    recorder.Dispatch(
      (width + (kIntegrationGroupSizeXY - 1U)) / kIntegrationGroupSizeXY,
      (height + (kIntegrationGroupSizeXY - 1U)) / kIntegrationGroupSizeXY, 1U);
    recorder.RequireResourceState(
      *texture, graphics::ResourceStates::kShaderResource);
  }

  state.executed = true;
  state.texture = texture;
  state.integrated_light_scattering_srv = integrated_srv;
  state.integrated_light_scattering_uav = integrated_uav;
  state.width = width;
  state.height = height;
  state.depth = depth;
  state.dispatch_count_x = dispatch_x;
  state.dispatch_count_y = dispatch_y;
  state.dispatch_count_z = dispatch_z;
  state.start_distance_m = start_distance;
  state.end_distance_m = end_distance;
  state.view_constants_bound = true;
  state.ue_log_depth_distribution = true;
  state.directional_shadowed_light_injection_requested
    = constants.grid_z.directional_shadows_enabled != 0U;
  state.height_fog_media_requested = height_fog_media_requested;
  state.height_fog_media_executed = constants.height_fog1.enabled != 0U;
  state.sky_light_injection_requested = sky_light_injection_requested;
  state.sky_light_injection_executed = constants.sky_light0.enabled != 0U;
  state.temporal_history_requested = temporal_reprojection_enabled;
  state.temporal_history_reprojection_executed
    = constants.temporal_history0.enabled != 0U;
  state.temporal_history_reset = temporal_reprojection_enabled
    && !state.temporal_history_reprojection_executed;
  state.local_fog_injection_requested
    = renderer_.GetLocalFogRenderIntoVolumetricFog()
    && local_fog_products != nullptr && local_fog_products->prepared;
  state.local_fog_injection_executed = local_fog_ready;
  state.local_fog_instance_count
    = local_fog_products != nullptr ? local_fog_products->instance_count : 0U;
  state.grid_z_params = { grid_z_params.x, grid_z_params.y, grid_z_params.z };
  if (temporal_reprojection_enabled) {
    const auto next_history = HistoryEntry {
      .texture = scattering_texture,
      .frame_exposure = ctx.current_view.frame_exposure,
      .srv = scattering_srv,
      .width = width,
      .height = height,
      .depth = depth,
      .start_distance_m = start_distance,
      .end_distance_m = end_distance,
      .grid_z_params = { grid_z_params.x, grid_z_params.y, grid_z_params.z },
      .valid = true,
    };
    recorder.OnSubmission(
      [this, view_id = ctx.current_view.view_id, next_history](
        const graphics::SubmissionOutcome outcome) -> void {
        if (outcome != graphics::SubmissionOutcome::kSubmitted) {
          return;
        }
        const auto found = history_by_view_.find(view_id);
        if (found == history_by_view_.end()) {
          return;
        }
        if (found->second.texture) {
          live_textures_.push_back(found->second.texture);
        }
        found->second = next_history;
      });
    live_textures_.push_back(texture);
  } else {
    live_textures_.push_back(texture);
    live_textures_.push_back(scattering_texture);
  }
  texture_committed = true;
  if (ctx.current_view.frame_exposure) {
    exposure_readers_.at(ctx.frame_slot.get())
      .push_back(ctx.current_view.frame_exposure);
  }
  return state;
}

} // namespace oxygen::vortex::environment
