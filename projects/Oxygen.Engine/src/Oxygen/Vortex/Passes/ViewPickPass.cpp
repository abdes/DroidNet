//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include <glm/ext/vector_float3.hpp>
#include <glm/matrix.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Scissors.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/ReadbackErrors.h>
#include <Oxygen/Graphics/Common/ReadbackManager.h>
#include <Oxygen/Graphics/Common/Shaders.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/Color.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Profiling/GpuEventScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Diagnostics/Internal/GpuWorkStageTable.h>
#include <Oxygen/Vortex/Internal/MeshRasterState.h>
#include <Oxygen/Vortex/Passes/RenderPass.h>
#include <Oxygen/Vortex/Passes/ViewPickPass.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/IndirectListBuilder.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Types/DrawVisibility.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/Types/ViewPick.h>

namespace oxygen::vortex {

namespace {

  namespace bindless_d3d12 = oxygen::bindless::generated::d3d12;

  constexpr auto kPickFormat = Format::kRG32UInt;
  constexpr auto kPickDepthFormat = Format::kDepth32;

  auto BuildPickPipelineDesc(const bool alpha_test, const bool reverse_z)
    -> graphics::GraphicsPipelineDesc
  {
    auto root_bindings = RenderPass::BuildRootBindings();
    auto defines = std::vector<graphics::ShaderDefine> {};
    if (alpha_test) {
      defines.push_back({ .name = "ALPHA_TEST", .value = "1" });
    }
    return graphics::GraphicsPipelineDesc::Builder {}
      .SetVertexShader(graphics::ShaderRequest {
        .stage = ShaderType::kVertex,
        .source_path = "Vortex/Stages/DepthPrepass/DepthPrepass.hlsl",
        .entry_point = "DepthPrepassVS",
        .defines = defines,
      })
      .SetPixelShader(graphics::ShaderRequest {
        .stage = ShaderType::kPixel,
        .source_path = "Vortex/Services/Editor/ViewPick.hlsl",
        .entry_point = "VortexViewPickPS",
        .defines = defines,
      })
      .SetPrimitiveTopology(graphics::PrimitiveType::kTriangleList)
      // Both faces: a thin or open surface is pickable from behind.
      .SetRasterizerState(graphics::RasterizerStateDesc::NoCulling())
      .SetDepthStencilState(graphics::DepthStencilStateDesc {
        .depth_test_enable = true,
        .depth_write_enable = true,
        .depth_func = reverse_z ? graphics::CompareOp::kGreater
                                : graphics::CompareOp::kLess,
        .stencil_enable = false,
      })
      .SetBlendState({ graphics::BlendTargetDesc {} })
      .SetFramebufferLayout(graphics::FramebufferLayoutDesc {
        .color_target_formats = { kPickFormat },
        .depth_stencil_format = kPickDepthFormat,
        .sample_count = 1U,
        .sample_quality = 0U,
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName(alpha_test ? "Vortex.ViewPick.Masked" : "Vortex.ViewPick")
      .Build();
  }

  //! Creates a pick target whose optimized clear value matches the clear the
  //! pass records, so the clear takes the fast path.
  auto CreatePickTexture(Graphics& gfx, const ViewPickRect& rect,
    const Format format, const bool depth, const graphics::Color clear_value)
    -> std::shared_ptr<graphics::Texture>
  {
    auto desc = graphics::TextureDesc {};
    desc.width = rect.width;
    desc.height = rect.height;
    desc.format = format;
    desc.texture_type = TextureType::kTexture2D;
    desc.is_render_target = true;
    desc.is_shader_resource = false;
    desc.use_clear_value = true;
    desc.clear_value = clear_value;
    desc.initial_state = depth ? graphics::ResourceStates::kDepthWrite
                               : graphics::ResourceStates::kRenderTarget;
    desc.debug_name = depth ? "Vortex.ViewPick.Depth" : "Vortex.ViewPick.Ids";
    return gfx.CreateTexture(desc);
  }

  //! What each draw draws, at its index. When the picture is there, another
  //! draw can have the index.
  auto SourcesOf(const sceneprep::PreparedScene& scene)
    -> std::vector<PreparedSceneFrame::DrawSource>
  {
    const auto& rows = scene.Draws().Rows();
    auto sources = std::vector<PreparedSceneFrame::DrawSource>(rows.RowCount());
    for (auto i = 0U; i < sources.size(); ++i) {
      const auto& part = rows.At(DrawIndex { i }).part;
      if (part.shape != kInvalidShapeIndex) {
        sources.at(i) = {
          .node = scene.Shapes().At(part.shape).node,
          .lod_index = part.lod,
          .submesh_index = part.submesh,
          .mesh_view_index = part.view,
        };
      }
    }
    return sources;
  }

  auto IsNearer(const float depth, const float than, const bool reverse_z)
    -> bool
  {
    return reverse_z ? depth > than : depth < than;
  }

} // namespace

ViewPickPass::ViewPickPass(Renderer& renderer)
  : renderer_(renderer)
  , list_builder_(std::make_unique<occlusion::internal::IndirectListBuilder>(
      renderer, "Vortex.ViewPick.Lists"))
{
}

ViewPickPass::~ViewPickPass() = default;

auto ViewPickPass::Record(RenderContext& ctx,
  graphics::CommandRecorder& recorder, std::shared_ptr<ViewPickRequest> request)
  -> void
{
  if (request == nullptr) {
    return;
  }
  const auto fail = [&request] -> void {
    request->Complete(ViewPickResult {
      .status = ViewPickResult::Status::kFailed,
      .hits = {},
      .world_position = std::nullopt,
    });
  };

  auto gfx = renderer_.GetGraphics();
  const auto readbacks = gfx ? gfx->GetReadbackManager() : nullptr;
  const auto* resolved_view = ctx.current_view.resolved_view.get();
  if (gfx == nullptr || readbacks == nullptr || resolved_view == nullptr
    || !ctx.view_constants.IsValid()) {
    fail();
    return;
  }

  const auto& rect = request->Rect();
  const auto reverse_z = resolved_view->ReverseZ();
  const auto clear_ids = graphics::Color { 0.0F, 0.0F, 0.0F, 0.0F };
  const auto clear_depth = reverse_z ? 0.0F : 1.0F;
  auto ids = CreatePickTexture(*gfx, rect, kPickFormat, false, clear_ids);
  auto depth = CreatePickTexture(*gfx, rect, kPickDepthFormat, true,
    graphics::Color { clear_depth, 0.0F, 0.0F, 0.0F });
  if (ids == nullptr || depth == nullptr) {
    fail();
    return;
  }
  auto framebuffer = gfx->CreateFramebuffer(
    graphics::FramebufferDesc {}.AddColorAttachment(ids).SetDepthAttachment(
      depth));
  if (framebuffer == nullptr) {
    fail();
    return;
  }

  const auto* prepared_frame = ctx.current_view.prepared_frame.get();
  const auto has_scene
    = prepared_frame != nullptr && prepared_frame->scene != nullptr;
  auto sources = std::vector<PreparedSceneFrame::DrawSource> {};
  {
    graphics::GpuEventScope pass_scope(recorder, gpu_work::kViewPickLabel,
      profiling::ProfileGranularity::kTelemetry,
      profiling::ProfileCategory::kPass);
    // All in the frustum, since the pass has a depth test of its own.
    const auto draw_list = has_scene
      ? list_builder_->Build(recorder, ctx.frame_sequence, ctx.frame_slot,
          {
            .runs = prepared_frame->draw_runs,
            .draw_rows = prepared_frame->bindless_draw_rows_slot,
          },
          ctx.current_view.draw_visibility,
          DrawVisibilityPredicate { DrawVisibilityBit::kInFrustum })
      : occlusion::internal::IndirectDrawList {};
    recorder.BeginTrackingResourceState(
      *ids, graphics::ResourceStates::kRenderTarget, false);
    recorder.BeginTrackingResourceState(
      *depth, graphics::ResourceStates::kDepthWrite, false);
    recorder.BindFrameBuffer(*framebuffer);
    recorder.ClearFramebuffer(*framebuffer,
      std::vector<std::optional<graphics::Color>> { clear_ids }, clear_depth);

    // The view's projection, with the pick rectangle moved to the origin.
    auto viewport = resolved_view->Viewport();
    viewport.top_left_x -= static_cast<float>(rect.x);
    viewport.top_left_y -= static_cast<float>(rect.y);
    recorder.SetViewport(viewport);
    recorder.SetScissors(Scissors {
      .left = 0,
      .top = 0,
      .right = static_cast<std::int32_t>(rect.width),
      .bottom = static_cast<std::int32_t>(rect.height),
    });

    if (has_scene) {
      sources = SourcesOf(*prepared_frame->scene);
    }
    const auto root_constants
      = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants);
    const auto view_constants
      = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kViewConstants);
    occlusion::internal::IndirectListBuilder::Draw(recorder, draw_list,
      [&](const internal::MeshRasterState& raster_state) -> void {
        recorder.SetPipelineState(
          BuildPickPipelineDesc(raster_state.alpha_test, reverse_z));
        recorder.SetGraphicsRootConstantBufferView(
          view_constants, ctx.view_constants.GpuAddress());
        recorder.SetGraphicsRoot32BitConstant(
          root_constants, kInvalidShaderVisibleIndex.get(), 1U);
      });
  }

  auto readback = readbacks->CreateTextureReadback("Vortex.ViewPick");
  const auto queued
    = readback != nullptr && readback->EnqueueCopy(recorder, *ids).has_value();
  gfx->RegisterDeferredRelease(std::move(framebuffer));
  gfx->RegisterDeferredRelease(std::move(ids));
  gfx->RegisterDeferredRelease(std::move(depth));
  if (!queued) {
    LOG_F(WARNING, "ViewPickPass: pick readback could not be queued");
    fail();
    return;
  }

  const auto projection = resolved_view->ProjectionMatrix();
  const auto view = resolved_view->ViewMatrix();
  pending_.push_back(PendingPick {
    .request = std::move(request),
    .readback = std::move(readback),
    .sources = std::move(sources),
    .geometry = PickGeometry {
      .rect = rect,
      .viewport = resolved_view->Viewport(),
      .inv_view_proj = glm::inverse(projection * view),
      .reverse_z = reverse_z,
    },
  });
}

auto ViewPickPass::Poll() -> void
{
  auto completed = std::vector<
    std::pair<std::shared_ptr<ViewPickRequest>, ViewPickResult>> {};
  std::erase_if(pending_, [&completed](PendingPick& pick) -> bool {
    auto mapped = pick.readback->TryMap();
    if (!mapped.has_value()) {
      if (mapped.error() == graphics::ReadbackError::kNotReady) {
        return false;
      }
      completed.emplace_back(std::move(pick.request),
        ViewPickResult {
          .status = ViewPickResult::Status::kFailed,
          .hits = {},
          .world_position = std::nullopt,
        });
      return true;
    }
    const auto& layout = mapped->Layout();
    const auto row_stride = layout.row_pitch.get() / sizeof(std::uint32_t);
    // Copy out of the mapping: it may not be aligned for typed access.
    auto texels = std::vector<std::uint32_t>(
      row_stride * static_cast<std::size_t>(layout.height));
    std::memcpy(
      texels.data(), mapped->Data(), texels.size() * sizeof(std::uint32_t));
    completed.emplace_back(std::move(pick.request),
      ResolveHits(
        PickImage {
          .texels = texels,
          .width = layout.width,
          .height = layout.height,
          .row_stride = row_stride,
        },
        pick.sources, pick.geometry));
    return true;
  });
  // Completions run after the bookkeeping, outside any mapping.
  for (auto& [request, result] : completed) {
    request->Complete(std::move(result));
  }
}

auto ViewPickPass::ResolveHits(const PickImage& image,
  const std::span<const PreparedSceneFrame::DrawSource> sources,
  const PickGeometry& geometry) -> ViewPickResult
{
  struct NodeHit {
    ViewPickHit hit {};
    std::uint32_t x { 0U };
    std::uint32_t y { 0U };
  };
  auto by_node = std::unordered_map<scene::NodeHandle, NodeHit> {};
  const auto center_x = (static_cast<float>(image.width) - 1.0F) * 0.5F;
  const auto center_y = (static_cast<float>(image.height) - 1.0F) * 0.5F;
  for (std::uint32_t y = 0U; y < image.height; ++y) {
    for (std::uint32_t x = 0U; x < image.width; ++x) {
      const auto offset = (static_cast<std::size_t>(y) * image.row_stride)
        + (static_cast<std::size_t>(x) * 2U);
      if (offset + 1U >= image.texels.size()) {
        continue;
      }
      // Each texel is an (id, depth) word pair.
      const auto texel = image.texels.subspan(offset, 2U);
      const auto id = texel.front();
      if (id == 0U || id > sources.size()) {
        continue;
      }
      const auto& source = sources.subspan(id - 1U, 1U).front();
      const auto depth = std::bit_cast<float>(texel.back());
      const auto distance = std::hypot(
        static_cast<float>(x) - center_x, static_cast<float>(y) - center_y);
      auto [it, inserted] = by_node.try_emplace(source.node);
      auto& entry = it->second;
      if (inserted) {
        entry.hit = ViewPickHit {
          .node = source.node,
          .depth = depth,
          .submesh_index = source.submesh_index,
          .center_distance = distance,
        };
        entry.x = x;
        entry.y = y;
        continue;
      }
      if (IsNearer(depth, entry.hit.depth, geometry.reverse_z)) {
        entry.hit.depth = depth;
      }
      if (distance < entry.hit.center_distance) {
        entry.hit.center_distance = distance;
        entry.hit.submesh_index = source.submesh_index;
        entry.x = x;
        entry.y = y;
      }
    }
  }

  auto ordered = std::vector<NodeHit> {};
  ordered.reserve(by_node.size());
  for (auto& [_, entry] : by_node) {
    ordered.push_back(entry);
  }
  std::ranges::sort(
    ordered, [&geometry](const NodeHit& a, const NodeHit& b) -> bool {
      if (a.hit.center_distance != b.hit.center_distance) {
        return a.hit.center_distance < b.hit.center_distance;
      }
      return IsNearer(a.hit.depth, b.hit.depth, geometry.reverse_z);
    });

  auto result = ViewPickResult {
    .status = ViewPickResult::Status::kCompleted,
    .hits = {},
    .world_position = std::nullopt,
  };
  result.hits.reserve(ordered.size());
  for (const auto& entry : ordered) {
    result.hits.push_back(entry.hit);
  }
  if (!ordered.empty() && geometry.viewport.width > 0.0F
    && geometry.viewport.height > 0.0F) {
    // Depth of the first hit's chosen pixel, not its nearest one.
    const auto& first = ordered.front();
    const auto offset = (static_cast<std::size_t>(first.y) * image.row_stride)
      + (static_cast<std::size_t>(first.x) * 2U);
    const auto depth
      = std::bit_cast<float>(image.texels.subspan(offset, 2U).back());
    const auto pixel_x = static_cast<float>(geometry.rect.x + first.x) + 0.5F;
    const auto pixel_y = static_cast<float>(geometry.rect.y + first.y) + 0.5F;
    const auto ndc_x = ((pixel_x - geometry.viewport.top_left_x)
                         / geometry.viewport.width * 2.0F)
      - 1.0F;
    const auto ndc_y = 1.0F
      - ((pixel_y - geometry.viewport.top_left_y) / geometry.viewport.height
        * 2.0F);
    const auto world
      = geometry.inv_view_proj * glm::vec4(ndc_x, ndc_y, depth, 1.0F);
    // A clip-space w this small has no finite world position.
    constexpr float kMinClipW = 1.0e-12F;
    if (std::isfinite(world.w) && std::abs(world.w) > kMinClipW) {
      result.world_position = glm::vec3(world) / world.w;
    }
  }
  return result;
}

} // namespace oxygen::vortex
