//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/ext/vector_float4.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Bindless/Generated.BindlessAbi.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/DescriptorAllocator.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Shaders.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/ClearFlags.h>
#include <Oxygen/Graphics/Common/Types/Color.h>
#include <Oxygen/Graphics/Common/Types/DescriptorVisibility.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Graphics/Common/Types/ResourceViewType.h>
#include <Oxygen/Profiling/GpuEventScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Vortex/Diagnostics/Internal/GpuWorkStageTable.h>
#include <Oxygen/Vortex/Internal/Highlights.h>
#include <Oxygen/Vortex/Internal/PerViewStructuredPublisher.h>
#include <Oxygen/Vortex/Internal/ViewportClamp.h>
#include <Oxygen/Vortex/Passes/HighlightPass.h>
#include <Oxygen/Vortex/Passes/RenderPass.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Upload/TransientStructuredBuffer.h>

namespace oxygen::vortex {

namespace {

  namespace bindless_d3d12 = oxygen::bindless::generated::d3d12;

  using internal::HighlightedNode;
  using internal::Highlights;
  using internal::HighlightStyle;

  constexpr auto kMaskFormat = Format::kRGBA8UNorm;
  constexpr auto kDepthFormat = Format::kDepth32;
  constexpr auto kMinRadius = 0.5F;
  constexpr auto kMaxRadius = 3.0F;

  //! The channels of the mask that a pass writes.
  enum class MaskPart : std::uint8_t { kOutline, kSilhouette };

  struct alignas(16) HighlightMaskConstants {
    std::uint32_t scene_depth_srv { kInvalidShaderVisibleIndex.get() };
    std::uint32_t style { 0U }; //!< From 1 on.
    std::uint32_t test_occlusion { 0U };
    std::uint32_t _pad0 { 0U };
  };
  static_assert(sizeof(HighlightMaskConstants) == 16U);

  struct alignas(16) HighlightCompositeConstants {
    std::uint32_t mask_srv { kInvalidShaderVisibleIndex.get() };
    std::uint32_t styles_srv { kInvalidShaderVisibleIndex.get() };
    std::uint32_t reach { 0U };
    std::uint32_t _pad0 { 0U };
  };
  static_assert(sizeof(HighlightCompositeConstants) == 16U);

  struct alignas(16) HighlightStyleRow {
    glm::vec4 color { 0.0F };
    float radius { 0.0F };
    float hidden_alpha { 0.0F };
    std::uint32_t _pad0 { 0U };
    std::uint32_t _pad1 { 0U };
  };
  static_assert(sizeof(HighlightStyleRow) == 2U * sizeof(glm::vec4));

  auto RadiusOf(const HighlightStyle& style) -> float
  {
    return std::clamp(style.radius, kMinRadius, kMaxRadius);
  }

  auto MakeRows(const std::vector<HighlightStyle>& styles)
    -> std::vector<HighlightStyleRow>
  {
    return styles
      | std::views::transform(
        [](const HighlightStyle& style) -> HighlightStyleRow {
          return {
            .color = style.color,
            .radius = RadiusOf(style),
            .hidden_alpha = std::clamp(style.hidden_alpha, 0.0F, 1.0F),
          };
        })
      | std::ranges::to<std::vector>();
  }

  struct HighlightedDraw {
    DrawIndex draw;
    std::uint32_t style { 0U };
  };

  auto DrawsOf(const sceneprep::PreparedScene& scene,
    const sceneprep::SceneView& view, const std::vector<HighlightedNode>& nodes)
    -> std::vector<HighlightedDraw>
  {
    auto draws = std::vector<HighlightedDraw> {};
    for (const auto& [node, style] : nodes) {
      for (const auto draw : scene.DrawsOf(view, node)) {
        draws.push_back({ .draw = draw, .style = style });
      }
    }
    return draws;
  }

  auto TrackTexture(graphics::CommandRecorder& recorder,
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
    recorder.BeginTrackingResourceState(texture, initial, false);
  }

  auto FarthestDepth(const bool reverse_z) -> float
  {
    return reverse_z ? 0.0F : 1.0F;
  }

  auto BuildMaskPipelineDesc(const MaskPart part, const bool alpha_test,
    const bool reverse_z) -> graphics::GraphicsPipelineDesc
  {
    auto root_bindings = RenderPass::BuildRootBindings();
    auto defines = std::vector<graphics::ShaderDefine> {};
    if (alpha_test) {
      defines.push_back({ .name = "ALPHA_TEST", .value = "1" });
    }
    const auto is_outline = part == MaskPart::kOutline;
    const auto channels = graphics::BlendTargetDesc {
      .blend_enable = false,
      .write_mask = is_outline
        ? graphics::ColorWriteMask::kR | graphics::ColorWriteMask::kG
        : graphics::ColorWriteMask::kB,
    };
    return graphics::GraphicsPipelineDesc::Builder {}
      .SetVertexShader(graphics::ShaderRequest {
        .stage = ShaderType::kVertex,
        .source_path = "Vortex/Stages/DepthPrepass/DepthPrepass.hlsl",
        .entry_point = "DepthPrepassVS",
        .defines = defines,
      })
      .SetPixelShader(graphics::ShaderRequest {
        .stage = ShaderType::kPixel,
        .source_path = "Vortex/Services/Editor/HighlightMask.hlsl",
        .entry_point = "VortexHighlightMaskPS",
        .defines = defines,
      })
      .SetPrimitiveTopology(graphics::PrimitiveType::kTriangleList)
      .SetRasterizerState(graphics::RasterizerStateDesc::NoCulling())
      .SetDepthStencilState(graphics::DepthStencilStateDesc {
        .depth_test_enable = true,
        .depth_write_enable = true,
        .depth_func = reverse_z ? graphics::CompareOp::kGreater
                                : graphics::CompareOp::kLess,
        .stencil_enable = false,
      })
      .SetBlendState({ channels })
      .SetFramebufferLayout(graphics::FramebufferLayoutDesc {
        .color_target_formats = { kMaskFormat },
        .depth_stencil_format = kDepthFormat,
        .sample_count = 1U,
        .sample_quality = 0U,
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName(std::string { "Vortex.Stage20.HighlightMask" }
        + (is_outline ? ".Outline" : ".Silhouette")
        + (alpha_test ? ".Masked" : ""))
      .Build();
  }

  auto BuildCompositePipelineDesc(const graphics::Texture& target)
    -> graphics::GraphicsPipelineDesc
  {
    auto root_bindings = RenderPass::BuildRootBindings();
    const auto alpha_blend = graphics::BlendTargetDesc {
      .blend_enable = true,
      .src_blend = graphics::BlendFactor::kSrcAlpha,
      .dest_blend = graphics::BlendFactor::kInvSrcAlpha,
      .blend_op = graphics::BlendOp::kAdd,
      .src_blend_alpha = graphics::BlendFactor::kZero,
      .dest_blend_alpha = graphics::BlendFactor::kOne,
      .blend_op_alpha = graphics::BlendOp::kAdd,
      .write_mask = graphics::ColorWriteMask::kAll,
    };
    const auto& desc = target.GetDescriptor();
    return graphics::GraphicsPipelineDesc::Builder {}
      .SetVertexShader(graphics::ShaderRequest {
        .stage = ShaderType::kVertex,
        .source_path = "Vortex/Services/Editor/HighlightComposite.hlsl",
        .entry_point = "VortexHighlightCompositeVS",
      })
      .SetPixelShader(graphics::ShaderRequest {
        .stage = ShaderType::kPixel,
        .source_path = "Vortex/Services/Editor/HighlightComposite.hlsl",
        .entry_point = "VortexHighlightCompositePS",
      })
      .SetPrimitiveTopology(graphics::PrimitiveType::kTriangleList)
      .SetRasterizerState(graphics::RasterizerStateDesc::NoCulling())
      .SetDepthStencilState(graphics::DepthStencilStateDesc {
        .depth_test_enable = false,
        .depth_write_enable = false,
        .depth_func = graphics::CompareOp::kAlways,
        .stencil_enable = false,
      })
      .SetBlendState({ alpha_blend })
      .SetFramebufferLayout(graphics::FramebufferLayoutDesc {
        .color_target_formats = { desc.format },
        .depth_stencil_format = std::nullopt,
        .sample_count = desc.sample_count,
        .sample_quality = desc.sample_quality,
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName("Vortex.Stage20.HighlightComposite")
      .Build();
  }

  auto SetViewportAndScissor(graphics::CommandRecorder& recorder,
    const RenderContext& ctx, const std::uint32_t width,
    const std::uint32_t height) -> void
  {
    const auto& view = *ctx.current_view.resolved_view;
    const auto clamped = internal::ResolveClampedViewportState(
      view.Viewport(), view.Scissor(), width, height);
    recorder.SetViewport(clamped.viewport);
    recorder.SetScissors(clamped.scissors);
  }

} // namespace

struct HighlightPass::MaskConstants : HighlightMaskConstants { };
struct HighlightPass::CompositeConstants : HighlightCompositeConstants { };

HighlightPass::HighlightPass(Renderer& renderer)
  : renderer_(renderer)
{
}

HighlightPass::~HighlightPass()
{
  for (auto& [_, mask] : masks_) {
    RetireMask(mask);
  }
}

auto HighlightPass::Record(RenderContext& ctx,
  graphics::CommandRecorder& recorder, const Highlights& highlights,
  const Inputs& inputs) -> std::uint32_t
{
  const auto view_id = ctx.current_view.view_id;
  if (highlights.IsEmpty() || inputs.target == nullptr
    || view_id == kInvalidViewId || ctx.current_view.resolved_view == nullptr
    || ctx.current_view.prepared_frame == nullptr
    || ctx.current_view.prepared_frame->scene == nullptr
    || !ctx.view_constants.IsValid()
    || inputs.target->GetDescriptor().color_attachments.empty()) {
    return 0U;
  }
  if (highlights.left_out > 0U && !std::exchange(said_too_many_, true)) {
    LOG_F(WARNING,
      "A picture can have {} different outlines and silhouettes; {} nodes are "
      "left out",
      Highlights::kMaxStyles, highlights.left_out);
  }
  const auto& scene = *ctx.current_view.prepared_frame->scene;
  const auto& view = *ctx.current_view.prepared_frame->view;
  const auto outlined = DrawsOf(scene, view, highlights.outlined);
  const auto silhouetted = DrawsOf(scene, view, highlights.silhouetted);
  if (outlined.empty() && silhouetted.empty()) {
    return 0U;
  }

  auto gfx = renderer_.GetGraphics();
  if (gfx == nullptr) {
    return 0U;
  }
  const auto target_color
    = inputs.target->GetDescriptor().color_attachments.front().texture;
  if (target_color == nullptr) {
    return 0U;
  }
  const auto width = target_color->GetDescriptor().width;
  const auto height = target_color->GetDescriptor().height;
  const auto reverse_z = ctx.current_view.resolved_view->ReverseZ();
  auto* mask = EnsureMask(view_id, width, height, reverse_z);
  if (mask == nullptr) {
    return 0U;
  }

  BeginConstantsFrame(ctx);
  const auto rows = MakeRows(highlights.styles);
  auto styles = styles_->Allocate(static_cast<std::uint32_t>(rows.size()));
  if (!styles || !styles->srv.IsValid()
    || !styles->TryWriteRange(std::span { rows })) {
    LOG_F(WARNING, "HighlightPass: no upload space for {} styles", rows.size());
    return 0U;
  }
  const auto test_occlusion
    = inputs.scene_depth != nullptr && inputs.scene_depth_srv.IsValid();
  auto mask_constants = std::vector<ShaderVisibleIndex> {};
  for (auto i = 0U; i < rows.size(); ++i) {
    auto constants = MaskConstants {};
    constants.scene_depth_srv = inputs.scene_depth_srv.get();
    constants.style = i + 1U;
    constants.test_occlusion = test_occlusion ? 1U : 0U;
    mask_constants.push_back(
      internal::SlotOrInvalid(mask_constants_->Publish(view_id, constants),
        view_id, "highlight mask constants"));
  }
  auto composite = CompositeConstants {};
  composite.mask_srv = mask->srv.get();
  composite.styles_srv = styles->srv.get();
  composite.reach = static_cast<std::uint32_t>(
    std::ceil(RadiusOf(std::ranges::max(highlights.styles, {}, RadiusOf))));
  const auto composite_constants
    = internal::SlotOrInvalid(composite_constants_->Publish(view_id, composite),
      view_id, "highlight composite constants");
  if (!composite_constants.IsValid()
    || !std::ranges::all_of(mask_constants, &ShaderVisibleIndex::IsValid)) {
    return 0U;
  }

  graphics::GpuEventScope pass_scope(recorder, gpu_work::kHighlightLabel,
    profiling::ProfileGranularity::kTelemetry,
    profiling::ProfileCategory::kPass);
  const auto root_constants
    = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants);
  const auto view_constants
    = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kViewConstants);

  TrackTexture(recorder, *mask->texture);
  TrackTexture(recorder, *mask->depth);
  recorder.RequireResourceState(
    *mask->texture, graphics::ResourceStates::kRenderTarget);
  recorder.RequireResourceState(
    *mask->depth, graphics::ResourceStates::kDepthWrite);
  if (test_occlusion) {
    TrackTexture(recorder, *inputs.scene_depth);
    recorder.RequireResourceState(
      *inputs.scene_depth, graphics::ResourceStates::kShaderResource);
  }
  recorder.FlushBarriers();
  recorder.BindFrameBuffer(*mask->framebuffer);
  recorder.ClearFramebuffer(*mask->framebuffer,
    std::vector<std::optional<graphics::Color>> {
      graphics::Color { 0.0F, 0.0F, 0.0F, 0.0F },
    });

  // Each part finds the nearest shape for itself: a giant is seen through a
  // tower with an outline.
  const auto draw_part = [&](const MaskPart part,
                           const std::vector<HighlightedDraw>& draws) -> void {
    if (draws.empty()) {
      return;
    }
    // Not with `ClearFramebuffer`, which would take the first part away.
    recorder.ClearDepthStencilView(*mask->depth,
      mask->framebuffer->GetDepthStencilView(), graphics::ClearFlags::kDepth,
      FarthestDepth(reverse_z), 0U);
    SetViewportAndScissor(recorder, ctx, width, height);
    auto current_alpha_test = std::optional<bool> {};
    for (const auto& [draw, style] : draws) {
      const auto& row = scene.Draws().At(draw);
      const auto alpha_test = row.passes.IsSet(PassMaskBit::kMasked);
      if (current_alpha_test != alpha_test) {
        recorder.SetPipelineState(
          BuildMaskPipelineDesc(part, alpha_test, reverse_z));
        recorder.SetGraphicsRootConstantBufferView(
          view_constants, ctx.view_constants.GpuAddress());
        current_alpha_test = alpha_test;
      }
      recorder.SetGraphicsRoot32BitConstant(
        root_constants, mask_constants.at(style).get(), 1U);
      recorder.Draw(row.vertex_count, 1U, 0U, draw.get());
    }
  };
  draw_part(MaskPart::kOutline, outlined);
  draw_part(MaskPart::kSilhouette, silhouetted);

  // Composite: over the view output.
  auto output
    = gfx->CreateFramebuffer(graphics::FramebufferDesc {}.AddColorAttachment(
      inputs.target->GetDescriptor().color_attachments.front()));
  if (!output) {
    return 0U;
  }
  TrackTexture(recorder, *target_color);
  recorder.RequireResourceState(
    *mask->texture, graphics::ResourceStates::kShaderResource);
  recorder.RequireResourceState(
    *target_color, graphics::ResourceStates::kRenderTarget);
  recorder.FlushBarriers();
  recorder.BindFrameBuffer(*output);
  SetViewportAndScissor(recorder, ctx, width, height);
  recorder.SetPipelineState(BuildCompositePipelineDesc(*target_color));
  recorder.SetGraphicsRoot32BitConstant(root_constants, 0U, 0U);
  recorder.SetGraphicsRoot32BitConstant(
    root_constants, composite_constants.get(), 1U);
  recorder.Draw(3U, 1U, 0U, 0U);
  recorder.RequireResourceState(
    *target_color, graphics::ResourceStates::kRenderTarget);
  if (test_occlusion) {
    recorder.RequireResourceState(
      *inputs.scene_depth, graphics::ResourceStates::kDepthRead);
  }
  gfx->RegisterDeferredRelease(std::move(output));
  return static_cast<std::uint32_t>(outlined.size() + silhouetted.size());
}

auto HighlightPass::RemoveView(const ViewId view_id) -> void
{
  if (const auto it = masks_.find(view_id); it != masks_.end()) {
    RetireMask(it->second);
    masks_.erase(it);
  }
}

auto HighlightPass::EnsureMask(const ViewId view_id, const std::uint32_t width,
  const std::uint32_t height, const bool reverse_z) -> ViewMask*
{
  auto& mask = masks_[view_id];
  if (mask.texture != nullptr && mask.texture->GetDescriptor().width == width
    && mask.texture->GetDescriptor().height == height
    && mask.reverse_z == reverse_z) {
    return &mask;
  }
  RetireMask(mask);

  auto gfx = renderer_.GetGraphics();
  if (gfx == nullptr || width == 0U || height == 0U) {
    return nullptr;
  }
  auto desc = graphics::TextureDesc {};
  desc.width = width;
  desc.height = height;
  desc.format = kMaskFormat;
  desc.texture_type = TextureType::kTexture2D;
  desc.is_render_target = true;
  desc.is_shader_resource = true;
  desc.use_clear_value = true;
  desc.clear_value = graphics::Color { 0.0F, 0.0F, 0.0F, 0.0F };
  desc.initial_state = graphics::ResourceStates::kCommon;
  desc.debug_name = "Vortex.HighlightMask";
  mask.texture = gfx->CreateTexture(desc);

  desc.format = kDepthFormat;
  desc.is_shader_resource = false;
  desc.clear_value
    = graphics::Color { FarthestDepth(reverse_z), 0.0F, 0.0F, 0.0F };
  desc.initial_state = graphics::ResourceStates::kDepthWrite;
  desc.debug_name = "Vortex.HighlightMask.Depth";
  mask.depth = gfx->CreateTexture(desc);
  mask.reverse_z = reverse_z;
  if (mask.texture == nullptr || mask.depth == nullptr) {
    RetireMask(mask);
    return nullptr;
  }

  auto& registry = gfx->GetResourceRegistry();
  registry.Register(mask.texture);
  registry.Register(mask.depth);
  auto& allocator = gfx->GetDescriptorAllocator();
  auto handle = allocator.AllocateBindless(bindless::generated::kTexturesDomain,
    graphics::ResourceViewType::kTexture_SRV);
  if (!handle.IsValid()) {
    LOG_F(ERROR, "HighlightPass: no descriptor for the mask");
    RetireMask(mask);
    return nullptr;
  }
  mask.srv = allocator.GetShaderVisibleIndex(handle);
  registry.RegisterView(*mask.texture, std::move(handle),
    graphics::TextureViewDescription {
      .view_type = graphics::ResourceViewType::kTexture_SRV,
      .visibility = graphics::DescriptorVisibility::kShaderVisible,
      .format = kMaskFormat,
      .dimension = TextureType::kTexture2D,
      .sub_resources = graphics::TextureSubResourceSet::EntireTexture(),
      .is_read_only_dsv = false,
    });
  mask.framebuffer = gfx->CreateFramebuffer(graphics::FramebufferDesc {}
      .AddColorAttachment(mask.texture)
      .SetDepthAttachment(mask.depth));
  return &mask;
}

auto HighlightPass::RetireMask(ViewMask& mask) -> void
{
  auto gfx = renderer_.GetGraphics();
  if (gfx != nullptr) {
    if (mask.framebuffer) {
      gfx->RegisterDeferredRelease(std::move(mask.framebuffer));
    }
    gfx->RetireResource(mask.texture);
    gfx->RetireResource(mask.depth);
  }
  mask = {};
}

auto HighlightPass::BeginConstantsFrame(const RenderContext& ctx) -> void
{
  if (!mask_constants_) {
    auto gfx = renderer_.GetGraphics();
    CHECK_NOTNULL_F(gfx.get());
    mask_constants_
      = std::make_unique<internal::PerViewStructuredPublisher<MaskConstants>>(
        observer_ptr { gfx.get() }, renderer_.GetStagingProvider(),
        observer_ptr { &renderer_.GetInlineTransfersCoordinator() },
        "Vortex.Stage20.Highlight.MaskConstants");
    composite_constants_ = std::make_unique<
      internal::PerViewStructuredPublisher<CompositeConstants>>(
      observer_ptr { gfx.get() }, renderer_.GetStagingProvider(),
      observer_ptr { &renderer_.GetInlineTransfersCoordinator() },
      "Vortex.Stage20.Highlight.CompositeConstants");
    styles_ = std::make_unique<upload::TransientStructuredBuffer>(
      observer_ptr { gfx.get() }, renderer_.GetStagingProvider(),
      static_cast<std::uint32_t>(sizeof(HighlightStyleRow)),
      observer_ptr { &renderer_.GetInlineTransfersCoordinator() },
      "Vortex.Stage20.Highlight.Styles");
  }
  if (constants_frame_ != ctx.frame_sequence) {
    mask_constants_->OnFrameStart(ctx.frame_sequence, ctx.frame_slot);
    composite_constants_->OnFrameStart(ctx.frame_sequence, ctx.frame_slot);
    styles_->OnFrameStart(ctx.frame_sequence, ctx.frame_slot);
    constants_frame_ = ctx.frame_sequence;
  }
}

} // namespace oxygen::vortex
