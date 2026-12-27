//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/Scissors.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/CommandQueue.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/DescriptorAllocator.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/ClearFlags.h>
#include <Oxygen/Graphics/Common/Types/DescriptorVisibility.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Graphics/Common/Types/ResourceViewType.h>
#include <Oxygen/Profiling/GpuEventScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Diagnostics/Internal/GpuWorkStageTable.h>
#include <Oxygen/Vortex/Internal/MeshRasterState.h>
#include <Oxygen/Vortex/Internal/TextureViews.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Hzb/HzbPyramidBuilder.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Hzb/HzbPyramidTexture.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/CullingViewHistory.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/DrawCullPass.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/IndirectListBuilder.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/OcclusionConfig.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Types/DrawVisibility.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowDepthDraws.h>
#include <Oxygen/Vortex/Shadows/Passes/Generated.ShadowPassContracts.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowDepthPass.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Types/DrawRun.h>

namespace oxygen::vortex::shadows {

struct ShadowDepthPass::SurfaceViews {
  std::weak_ptr<graphics::Texture> surface;
  std::vector<graphics::NativeView> dsvs;
};

//! Two-phase culling state of the shadow slices.
/*!
 Each slice is a culling view keyed by its surface, target slice and light.
 Pyramids are transient: one per extent, reused by the slices in recording
 order.
*/
struct ShadowDepthPass::Culling {
  struct Key {
    const graphics::Texture* surface { nullptr };
    std::uint32_t target_slice { 0U };
    scene::NodeHandle light;

    auto operator==(const Key&) const -> bool = default;
  };

  struct KeyHash {
    auto operator()(const Key& key) const noexcept -> std::size_t
    {
      auto seed = std::hash<const void*> {}(key.surface);
      HashCombine(seed, key.target_slice);
      HashCombine(seed, std::hash<scene::NodeHandle> {}(key.light));
      return seed;
    }
  };

  //! Built in place in the map and never moved.
  struct HistoryEntry {
    HistoryEntry(const frame::SequenceNumber used,
      std::weak_ptr<const graphics::Texture> owner)
      : last_used(used)
      , surface(std::move(owner))
    {
    }
    ~HistoryEntry() = default;

    OXYGEN_MAKE_NON_COPYABLE(HistoryEntry)
    OXYGEN_MAKE_NON_MOVABLE(HistoryEntry)

    occlusion::internal::CullingViewHistory history {
      "Vortex.Stage8.ShadowDepths.Occlusion"
    };
    frame::SequenceNumber last_used { 0U };
    //! The surface the history was written for; the key's address alone could
    //! name a recreated surface.
    std::weak_ptr<const graphics::Texture> surface;
  };

  //! Frames a slice's history outlives its last use.
  static constexpr std::uint64_t kHistoryLifetime = 240U;

  explicit Culling(Renderer& renderer)
    : cull(renderer, "Vortex.Stage8.ShadowDepths.Occlusion")
    , lists(renderer, "Vortex.Stage8.ShadowDepths.Lists")
    , pyramids(renderer, "Vortex.Stage8.ShadowDepths.Pyramid")
    , slot_words(observer_ptr { renderer.GetGraphics().get() },
        renderer.GetLightingStagingProvider(),
        static_cast<std::uint32_t>(sizeof(std::uint32_t)),
        observer_ptr { &renderer.GetInlineTransfersCoordinator() },
        "Vortex.Stage8.ShadowDepths.HistorySlots")
  {
  }

  occlusion::internal::DrawCullPass cull;
  occlusion::internal::IndirectListBuilder lists;
  HzbPyramidBuilder pyramids;
  upload::TransientStructuredBuffer slot_words;
  std::unordered_map<Key, HistoryEntry, KeyHash> histories;
  std::map<std::pair<std::uint32_t, std::uint32_t>,
    std::unique_ptr<HzbPyramidTexture>>
    pyramid_textures;
  frame::SequenceNumber sequence { 0U };

  auto OnFrameStart(const frame::SequenceNumber frame_sequence,
    const frame::Slot frame_slot) -> void
  {
    sequence = frame_sequence;
    slot_words.OnFrameStart(frame_sequence, frame_slot);
    std::erase_if(histories, [&](const auto& entry) -> bool {
      return entry.second.last_used.get() + kHistoryLifetime
        < frame_sequence.get();
    });
  }

  auto History(
    const graphics::Texture& surface, const ShadowDepthPass::DepthSlice& slice)
    -> occlusion::internal::CullingViewHistory&
  {
    const auto key = Key {
      .surface = &surface,
      .target_slice = slice.target_slice,
      .light = slice.light_source,
    };
    const auto owner = surface.shared_from_this();
    if (const auto found = histories.find(key);
      found != histories.end() && found->second.surface.lock() != owner) {
      // A recreated surface at a reused address starts without history.
      histories.erase(found);
    }
    auto& entry = histories.try_emplace(key, sequence, owner).first->second;
    entry.last_used = sequence;
    return entry.history;
  }

  auto Pyramid(const std::uint32_t width, const std::uint32_t height)
    -> HzbPyramidTexture&
  {
    auto& pyramid = pyramid_textures[{ width, height }];
    if (pyramid == nullptr) {
      pyramid = std::make_unique<HzbPyramidTexture>(
        "Vortex.Stage8.ShadowDepths.Pyramid");
    }
    return *pyramid;
  }
};

namespace {

  namespace bindless_d3d12 = oxygen::bindless::generated::d3d12;

  constexpr float kUeCsmShadowSlopeScaleDepthBias = 3.0F;
  constexpr float kUeDefaultUserShadowSlopeBias = 0.5F;
  constexpr float kUeShadowMaxSlopeScaleDepthBias = 1.0F;

  constexpr std::uint32_t kShadowPassConstantsStride
    = sizeof(ShadowPassConstants);

  auto AdoptOrBeginPersistentState(graphics::CommandRecorder& recorder,
    const graphics::Texture& texture) -> void
  {
    if (!recorder.AdoptKnownResourceState(texture)) {
      auto initial = texture.GetDescriptor().initial_state;
      if (initial == graphics::ResourceStates::kUnknown
        || initial == graphics::ResourceStates::kUndefined) {
        initial = graphics::ResourceStates::kDepthWrite;
      }
      recorder.BeginTrackingResourceState(texture, initial);
    }
  }

  auto EnsureDepthStencilViewForCascade(Graphics& gfx,
    std::vector<graphics::NativeView>& dsvs, graphics::Texture& shadow_surface,
    const std::uint32_t cascade_index) -> graphics::NativeView
  {
    if (dsvs.size() <= cascade_index) {
      dsvs.resize(cascade_index + 1U);
    }
    if (dsvs.at(cascade_index)->IsValid()) {
      return dsvs.at(cascade_index);
    }

    auto& registry = gfx.GetResourceRegistry();
    CHECK_F(registry.Contains(shadow_surface),
      "ShadowDepthPass: shadow surface '{}' must be registered before DSV "
      "lookup",
      shadow_surface.GetName());

    const auto dsv_desc = graphics::TextureViewDescription {
  .view_type = graphics::ResourceViewType::kTexture_DSV,
  .visibility = graphics::DescriptorVisibility::kCpuOnly,
  .format = shadow_surface.GetDescriptor().format,
  .dimension = TextureType::kTexture2DArray,
  .sub_resources = graphics::TextureSubResourceSet {
    .base_mip_level = 0U,
    .num_mip_levels = 1U,
    .base_array_slice = cascade_index,
    .num_array_slices = 1U,
  },
  .is_read_only_dsv = false,
};

    if (const auto existing = registry.Find(shadow_surface, dsv_desc);
      existing->IsValid()) {
      dsvs.at(cascade_index) = existing;
      return existing;
    }

    auto& allocator = gfx.GetDescriptorAllocator();
    auto handle
      = allocator.AllocateRaw(graphics::ResourceViewType::kTexture_DSV,
        graphics::DescriptorVisibility::kCpuOnly);
    CHECK_F(handle.IsValid(),
      "ShadowDepthPass: failed to allocate a DSV for shadow cascade {}",
      cascade_index);
    const auto dsv
      = registry.RegisterView(shadow_surface, std::move(handle), dsv_desc);
    CHECK_F(dsv->IsValid(),
      "ShadowDepthPass: failed to register a DSV for shadow cascade {}",
      cascade_index);
    dsvs.at(cascade_index) = dsv;
    return dsv;
  }

} // namespace

ShadowDepthPass::ShadowDepthPass(Renderer& renderer)
  : renderer_(renderer)
  , pass_constants_buffer_(observer_ptr { renderer.GetGraphics().get() },
      renderer.GetLightingStagingProvider(), kShadowPassConstantsStride,
      observer_ptr { &renderer.GetInlineTransfersCoordinator() },
      "ShadowService.ShadowPassConstants")
  , culling_(std::make_unique<Culling>(renderer))
{
}

ShadowDepthPass::~ShadowDepthPass() = default;

auto ShadowDepthPass::OnFrameStart(
  const frame::SequenceNumber sequence, const frame::Slot slot) -> void
{
  current_sequence_ = sequence;
  current_slot_ = slot;
  last_render_state_ = {};
  pass_constants_buffer_.OnFrameStart(sequence, slot);
  culling_->OnFrameStart(sequence, slot);
  std::erase_if(surface_views_,
    [](const auto& item) -> auto { return item.second->surface.expired(); });
}

auto ShadowDepthPass::Record(const PreparedViewShadowInput& view_input,
  const std::shared_ptr<graphics::Texture>& shadow_surface,
  const ShadowFrameData& frame_data, const glm::vec3& light_direction,
  const scene::NodeHandle light_source,
  const std::optional<FittedCascadeSource>& fitted,
  const observer_ptr<graphics::CommandRecorder> view_recorder) -> RenderState
{
  auto depth_slices = std::vector<DepthSlice> {};
  depth_slices.reserve(frame_data.cascades.size());
  for (const auto& [index, cascade] :
    std::views::enumerate(frame_data.cascades)) {
    depth_slices.push_back(DepthSlice {
      .light_view_projection = cascade.light_view_projection,
      .shadow_bias_parameters = glm::vec4(cascade.depth_bias,
        cascade.depth_bias * kUeCsmShadowSlopeScaleDepthBias
          * kUeDefaultUserShadowSlopeBias,
        kUeShadowMaxSlopeScaleDepthBias, 0.0F),
      .light_direction_to_source = glm::vec4(light_direction, 0.0F),
      .target_slice = cascade.array_layer.get(),
      .light_source = light_source,
      .cascade_records_srv
      = fitted ? fitted->records_srv : kInvalidShaderVisibleIndex,
      .cascade_index
      = fitted ? fitted->first_cascade + static_cast<std::uint32_t>(index) : 0U,
      .receiver_mask_srv
      = fitted ? fitted->receiver_mask_srv : kInvalidShaderVisibleIndex,
    });
  }

  return RecordSlices(
    view_input, shadow_surface, std::span(depth_slices), view_recorder);
}

auto ShadowDepthPass::RecordSlices(const PreparedViewShadowInput& view_input,
  const std::shared_ptr<graphics::Texture>& shadow_surface,
  const std::span<const DepthSlice> depth_slices,
  const observer_ptr<graphics::CommandRecorder> view_recorder) -> RenderState
{
  last_render_state_ = {};
  if (shadow_surface == nullptr || depth_slices.empty()) {
    return last_render_state_;
  }
  auto gfx = renderer_.GetGraphics();
  if (gfx == nullptr) {
    return last_render_state_;
  }

  auto& views = surface_views_[{
    shadow_surface.get(), depth_slices.front().target_slice }];
  if (!views || views->surface.lock() != shadow_surface) {
    views = std::make_shared<SurfaceViews>();
    views->surface = shadow_surface;
  }

  const auto candidates = view_input.prepared_scene != nullptr
    ? internal::CollectShadowCasters(*view_input.prepared_scene)
    : std::vector<DrawWithState> {};
  last_render_state_.shadow_caster_draw_count
    = static_cast<std::uint32_t>(candidates.size());
  const auto has_draws = !candidates.empty();

  auto pass_constants_srvs = std::vector<ShaderVisibleIndex>(
    depth_slices.size(), kInvalidShaderVisibleIndex);
  if (has_draws && !view_input.draw_frame_slot.IsValid()) {
    LOG_F(ERROR,
      "ShadowDepthPass: view {} has casters but no published draw bindings",
      view_input.view_id.get());
    return last_render_state_;
  }
  auto runs = std::vector<DrawRun> {};
  if (has_draws) {
    runs = culling_->lists.Upload(
      current_sequence_, current_slot_, std::span(candidates));
    if (runs.empty()) {
      return last_render_state_;
    }
    for (const auto& [slice_index, slice] :
      std::views::enumerate(depth_slices)) {
      auto& srv = pass_constants_srvs.at(static_cast<std::size_t>(slice_index));
      srv = PublishPassConstants(view_input.draw_frame_slot, slice);
      if (!srv.IsValid()) {
        LOG_F(ERROR,
          "ShadowDepthPass: failed to allocate pass constants for shadow slice "
          "{}",
          slice_index);
        return last_render_state_;
      }
    }
  }

  // A view's cascades record after its earlier work, or on their own.
  auto owned_recorder = graphics::CommandRecording {};
  if (view_recorder == nullptr) {
    owned_recorder = gfx->AcquireCommandRecorder(
      gfx->QueueKeyFor(graphics::QueueRole::kGraphics),
      "ShadowService ShadowDepth", graphics::SubmissionPolicy::kExplicit);
    if (!owned_recorder) {
      return last_render_state_;
    }
    renderer_.GetDiagnosticsService().AttachGpuTimelineCollector(
      *owned_recorder);
  }
  const auto recorder = view_recorder != nullptr
    ? view_recorder
    : observer_ptr<graphics::CommandRecorder> { &*owned_recorder };

  {
    graphics::GpuEventScope stage_scope(*recorder, gpu_work::kShadowDepthsLabel,
      profiling::ProfileGranularity::kTelemetry,
      profiling::ProfileCategory::kPass);
    AdoptOrBeginPersistentState(*recorder, *shadow_surface);

    const auto occlusion = has_draws && renderer_.GetOcclusionEnabled();
    for (const auto& [slice, pass_constants] :
      std::views::zip(depth_slices, pass_constants_srvs)) {
      const auto dsv = EnsureDepthStencilViewForCascade(
        *gfx, views->dsvs, *shadow_surface, slice.target_slice);
      const auto depth_srv = occlusion
        ? vortex::internal::EnsureTextureView(*gfx, *shadow_surface,
            vortex::internal::ArraySliceSrvDesc(
              *shadow_surface, slice.target_slice))
        : kInvalidShaderVisibleIndex;
      const auto target = SliceTarget {
        .surface
        = observer_ptr<const graphics::Texture> { shadow_surface.get() },
        .dsv = dsv,
        .depth_srv = depth_srv,
        .pass_constants = pass_constants,
      };

      recorder->RequireResourceState(
        *shadow_surface, graphics::ResourceStates::kDepthWrite);
      recorder->FlushBarriers();
      recorder->SetRenderTargets({}, dsv);
      recorder->ClearDepthStencilView(
        *shadow_surface, dsv, graphics::ClearFlags::kDepth, 0.0F, 0U);
      if (has_draws) {
        last_render_state_.submitted_draw_count
          += static_cast<std::uint32_t>(candidates.size());
        RecordSliceDraws(
          *recorder, view_input, slice, target, std::span(runs), occlusion);
      }
      ++last_render_state_.rendered_cascade_count;
    }

    recorder->RequireResourceStateFinal(
      *shadow_surface, graphics::ResourceStates::kShaderResource);
  }
  // The list of the view is submitted with it.
  last_render_state_.recording_succeeded
    = view_recorder != nullptr || owned_recorder.Submit();
  return last_render_state_;
}

auto ShadowDepthPass::PublishPassConstants(
  const ShaderVisibleIndex draw_frame_slot, const DepthSlice& slice)
  -> ShaderVisibleIndex
{
  const auto constants = ShadowPassConstants {
    .light_view_projection = slice.light_view_projection,
    .shadow_bias_parameters = slice.shadow_bias_parameters,
    .light_direction_to_source = slice.light_direction_to_source,
    .draw_frame_slot = draw_frame_slot,
    .cascade_records_srv = slice.cascade_records_srv,
    .cascade_index = slice.cascade_index,
  };
  auto allocation = pass_constants_buffer_.Allocate(1U);
  if (!allocation.has_value() || !allocation->IsValid(current_sequence_)
    || !allocation->TryWriteObject(constants)) {
    return kInvalidShaderVisibleIndex;
  }
  return allocation->srv;
}

auto ShadowDepthPass::RecordSliceDraws(graphics::CommandRecorder& recorder,
  const PreparedViewShadowInput& view_input, const DepthSlice& slice,
  const SliceTarget& target, const std::span<const DrawRun> runs,
  const bool occlusion) -> void
{
  const auto& prepared_scene = *view_input.prepared_scene;
  const auto& surface = *target.surface;
  const auto& desc = surface.GetDescriptor();
  const auto viewport = ViewPort {
    .top_left_x = 0.0F,
    .top_left_y = 0.0F,
    .width = static_cast<float>(desc.width),
    .height = static_cast<float>(desc.height),
    .min_depth = 0.0F,
    .max_depth = 1.0F,
  };
  const auto scissors = Scissors {
    .left = 0,
    .top = 0,
    .right = static_cast<std::int32_t>(desc.width),
    .bottom = static_cast<std::int32_t>(desc.height),
  };

  auto inputs = occlusion::internal::DrawCullInputs {
    .frame_sequence = current_sequence_,
    .frame_slot = current_slot_,
    .prepared_frame = view_input.prepared_scene,
    .draws = occlusion::internal::DrawCullSet::kDrawMetadata,
    .view_projection = slice.light_view_projection,
    .depth = occlusion::internal::DrawCullDepth::ForProjection(
      slice.light_view_projection),
    .viewport = viewport,
    .scissors = scissors,
    .occlusion_enabled = occlusion,
    .depth_bias = kDefaultOcclusionDepthBias,
    .cascade_records_srv = slice.cascade_records_srv,
    .cascade_index = slice.cascade_index,
    .receiver_mask_srv = slice.receiver_mask_srv,
  };
  auto* history = occlusion ? &culling_->History(surface, slice) : nullptr;
  if (history != nullptr) {
    const auto binding = history->Prepare(recorder, renderer_.GetGraphics(),
      culling_->slot_words, prepared_scene.draw_sources,
      static_cast<std::uint32_t>(prepared_scene.GetDrawMetadata().size()),
      false);
    if (binding.has_value()) {
      inputs.history = *binding;
    } else {
      inputs.occlusion_enabled = false;
      history = nullptr;
    }
  }

  const auto draw = [&](const DrawVisibilityProducts& visibility,
                      const DrawVisibilityBit phase) -> void {
    const auto list
      = culling_->lists.Build(recorder, current_sequence_, current_slot_,
        {
          .runs = runs,
          .draw_metadata = prepared_scene.bindless_draw_metadata_slot,
        },
        visibility, DrawVisibilityPredicate { phase });
    recorder.RequireResourceState(
      surface, graphics::ResourceStates::kDepthWrite);
    recorder.FlushBarriers();
    recorder.SetRenderTargets({}, target.dsv);
    recorder.SetViewport(viewport);
    recorder.SetScissors(scissors);
    occlusion::internal::IndirectListBuilder::Draw(recorder, list,
      [&](const vortex::internal::MeshRasterState& raster_state) -> void {
        recorder.SetPipelineState(internal::MakeShadowDepthPipeline(
          desc, raster_state, internal::ShadowDepthSource::kCascade));
        recorder.SetGraphicsRoot32BitConstant(
          static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants),
          target.pass_constants.get(), 1U);
      });
  };

  const auto phase1 = culling_->cull.RunPhase1(recorder, inputs);
  draw(phase1, DrawVisibilityBit::kPhase1Drawn);
  if (history == nullptr || !phase1.IsValid()) {
    return;
  }

  auto& pyramid = culling_->Pyramid(desc.width, desc.height);
  auto binding = std::optional<occlusion::internal::OcclusionPyramidBinding> {};
  if (pyramid.Ensure(renderer_.GetGraphics(), desc.width, desc.height)
    && culling_->pyramids.Build(
      HzbPyramidBuilder::BuildFrame {
        .sequence = current_sequence_,
        .slot = current_slot_,
        .view_id = view_input.view_id,
      },
      recorder,
      HzbPyramidBuilder::Source {
        .depth = observer_ptr<const graphics::Texture> { &surface },
        .depth_srv = target.depth_srv,
        .array_slice = slice.target_slice,
        .origin_x = 0U,
        .origin_y = 0U,
        .width = desc.width,
        .height = desc.height,
      },
      HzbPyramidBuilder::Targets {
        .closest = nullptr,
        .furthest = observer_ptr { pyramid.GetTexture().get() },
      })) {
    binding = occlusion::internal::OcclusionPyramidBinding {
      .texture = observer_ptr<const graphics::Texture> {
        pyramid.GetTexture().get(),
      },
      .srv = pyramid.GetSrv(),
      .origin_x = 0U,
      .origin_y = 0U,
      .width = desc.width,
      .height = desc.height,
    };
  }
  const auto phase2
    = culling_->cull.RunPhase2(recorder, inputs, phase1, binding);
  history->SetWrittenOnSubmission(recorder, phase2.phase2);
  draw(phase2, DrawVisibilityBit::kPhase2Drawn);
}

} // namespace oxygen::vortex::shadows
