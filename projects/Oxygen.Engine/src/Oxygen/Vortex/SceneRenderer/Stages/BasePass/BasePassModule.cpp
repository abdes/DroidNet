//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/DescriptorAllocator.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Shaders.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/DescriptorVisibility.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Graphics/Common/Types/ResourceViewType.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Profiling/GpuEventScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Vortex/Diagnostics/Internal/GpuWorkStageTable.h>
#include <Oxygen/Vortex/Diagnostics/ShaderDebugModeRegistry.h>
#include <Oxygen/Vortex/Internal/BindlessRootBindings.h>
#include <Oxygen/Vortex/Internal/MeshRasterState.h>
#include <Oxygen/Vortex/Internal/PerViewStructuredPublisher.h>
#include <Oxygen/Vortex/Internal/ViewportClamp.h>
#include <Oxygen/Vortex/PostProcess/Passes/ExposurePass.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/RenderMode.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/SceneRenderer/ShadingMode.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/BasePass/BasePassMeshProcessor.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/BasePass/BasePassModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/IndirectListBuilder.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Types/DrawVisibility.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>
#include <Oxygen/Vortex/Types/VelocityPublications.h>

namespace oxygen::vortex {

namespace {
  namespace bindless_d3d12 = oxygen::bindless::generated::d3d12;
  constexpr std::uint32_t kVelocityMergeThreadGroupSize = 8U;
  //! GBuffer normal, material, base color, custom data, then scene color.
  constexpr std::uint32_t kGBufferColorTargetCount = 5U;
  //! The velocity target follows the GBuffer color targets.
  constexpr std::uint32_t kVelocityColorTargetIndex = kGBufferColorTargetCount;

  struct alignas(packing::kShaderDataFieldAlignment) WireframePassConstants {
    std::array<float, 4> wire_color { 1.0F, 1.0F, 1.0F, 1.0F };
    float write_pre_exposed { 0.0F };
    std::array<float, 3> padding { 0.0F, 0.0F, 0.0F };
  };
  static_assert(
    sizeof(WireframePassConstants) % packing::kShaderDataFieldAlignment == 0U);

  auto AddBooleanDefine(const bool enabled, std::string_view name,
    std::vector<graphics::ShaderDefine>& defines) -> void
  {
    if (enabled) {
      defines.push_back(graphics::ShaderDefine {
        .name = std::string(name),
        .value = std::string("1"),
      });
    }
  }

  auto MakeTextureSrvDesc(const graphics::Texture& texture)
    -> graphics::TextureViewDescription
  {
    return {
      .view_type = graphics::ResourceViewType::kTexture_SRV,
      .visibility = graphics::DescriptorVisibility::kShaderVisible,
      .format = texture.GetDescriptor().format,
      .dimension = texture.GetDescriptor().texture_type,
      .sub_resources = graphics::TextureSubResourceSet::EntireTexture(),
    };
  }

  auto RegisterTextureView(Graphics& gfx, graphics::Texture& texture,
    const graphics::TextureViewDescription& desc) -> std::uint32_t
  {
    auto& registry = gfx.GetResourceRegistry();
    if (const auto existing = registry.FindShaderVisibleIndex(texture, desc);
      existing.has_value()) {
      return existing->get();
    }

    auto& allocator = gfx.GetDescriptorAllocator();
    auto handle = allocator.AllocateRaw(desc.view_type, desc.visibility);
    CHECK_F(handle.IsValid(),
      "BasePassModule: failed to allocate a {} descriptor for '{}'",
      graphics::to_string(desc.view_type), texture.GetName());

    const auto view = registry.RegisterView(texture, std::move(handle), desc);
    CHECK_F(view->IsValid(),
      "BasePassModule: failed to register a {} descriptor for '{}'",
      graphics::to_string(desc.view_type), texture.GetName());

    const auto index = registry.FindShaderVisibleIndex(texture, desc);
    CHECK_F(index.has_value(),
      "BasePassModule: {} descriptor registration for '{}' did not yield a "
      "shader-visible index",
      graphics::to_string(desc.view_type), texture.GetName());
    return index->get();
  }

  auto ResetStageTexture(
    Graphics& gfx, std::shared_ptr<graphics::Texture>& texture) -> void
  {
    gfx.RetireResource(texture);
  }

  auto NeedsStageTextureRebuild(
    const std::shared_ptr<graphics::Texture>& texture,
    const graphics::Texture& prototype, const bool render_target,
    const bool shader_resource, const bool uav) -> bool
  {
    if (!texture) {
      return true;
    }

    const auto& current_desc = texture->GetDescriptor();
    const auto& prototype_desc = prototype.GetDescriptor();
    return current_desc.width != prototype_desc.width
      || current_desc.height != prototype_desc.height
      || current_desc.format != prototype_desc.format
      || current_desc.sample_count != prototype_desc.sample_count
      || current_desc.is_render_target != render_target
      || current_desc.is_shader_resource != shader_resource
      || current_desc.is_uav != uav;
  }

  auto EnsureStageTexture(Graphics& gfx,
    std::shared_ptr<graphics::Texture>& texture, std::string_view debug_name,
    const graphics::Texture& prototype, const bool render_target,
    const bool shader_resource, const bool uav) -> graphics::Texture&
  {
    if (NeedsStageTextureRebuild(
          texture, prototype, render_target, shader_resource, uav)) {
      ResetStageTexture(gfx, texture);

      auto desc = prototype.GetDescriptor();
      desc.debug_name = std::string(debug_name);
      desc.is_render_target = render_target;
      desc.is_shader_resource = shader_resource;
      desc.is_uav = uav;
      desc.use_clear_value = render_target;
      desc.clear_value = graphics::Color { 0.0F, 0.0F, 0.0F, 0.0F };
      const auto read_state = shader_resource
        ? graphics::ResourceStates::kShaderResource
        : graphics::ResourceStates::kCommon;
      const auto non_render_target_state
        = uav ? graphics::ResourceStates::kUnorderedAccess : read_state;
      desc.initial_state = render_target
        ? graphics::ResourceStates::kRenderTarget
        : non_render_target_state;
      texture = gfx.CreateTexture(desc);
    }

    CHECK_F(texture != nullptr,
      "BasePassModule failed to create stage texture '{}'", debug_name);
    auto& registry = gfx.GetResourceRegistry();
    std::ignore = registry.AcquireRegistration(texture);
    return *texture;
  }

  auto BuildBasePassFramebuffer(SceneTextures& scene_textures,
    const bool depth_read_only, const bool writes_velocity)
    -> graphics::FramebufferDesc
  {
    auto desc = graphics::FramebufferDesc {};
    desc.AddColorAttachment({
      .texture = scene_textures.GetGBufferResource(GBufferIndex::kNormal),
      .format = scene_textures.GetGBufferNormal().GetDescriptor().format,
    });
    desc.AddColorAttachment({
      .texture = scene_textures.GetGBufferResource(GBufferIndex::kMaterial),
      .format = scene_textures.GetGBufferMaterial().GetDescriptor().format,
    });
    desc.AddColorAttachment({
      .texture = scene_textures.GetGBufferResource(GBufferIndex::kBaseColor),
      .format = scene_textures.GetGBufferBaseColor().GetDescriptor().format,
    });
    desc.AddColorAttachment({
      .texture = scene_textures.GetGBufferResource(GBufferIndex::kCustomData),
      .format = scene_textures.GetGBufferCustomData().GetDescriptor().format,
    });
    desc.AddColorAttachment({
      .texture = scene_textures.GetSceneColorResource(),
      .format = scene_textures.GetSceneColor().GetDescriptor().format,
    });
    if (writes_velocity && scene_textures.GetVelocity() != nullptr) {
      desc.AddColorAttachment({
        .texture = scene_textures.GetVelocityResource(),
        .format = scene_textures.GetVelocity()->GetDescriptor().format,
      });
    }
    desc.SetDepthAttachment({
      .texture = scene_textures.GetSceneDepthResource(),
      .format = scene_textures.GetSceneDepth().GetDescriptor().format,
      .is_read_only = depth_read_only,
    });
    return desc;
  }

  auto BuildBasePassColorClearFramebuffer(SceneTextures& scene_textures,
    const bool writes_velocity) -> graphics::FramebufferDesc
  {
    auto desc = graphics::FramebufferDesc {};
    desc.AddColorAttachment({
      .texture = scene_textures.GetGBufferResource(GBufferIndex::kNormal),
      .format = scene_textures.GetGBufferNormal().GetDescriptor().format,
    });
    desc.AddColorAttachment({
      .texture = scene_textures.GetGBufferResource(GBufferIndex::kMaterial),
      .format = scene_textures.GetGBufferMaterial().GetDescriptor().format,
    });
    desc.AddColorAttachment({
      .texture = scene_textures.GetGBufferResource(GBufferIndex::kBaseColor),
      .format = scene_textures.GetGBufferBaseColor().GetDescriptor().format,
    });
    desc.AddColorAttachment({
      .texture = scene_textures.GetGBufferResource(GBufferIndex::kCustomData),
      .format = scene_textures.GetGBufferCustomData().GetDescriptor().format,
    });
    desc.AddColorAttachment({
      .texture = scene_textures.GetSceneColorResource(),
      .format = scene_textures.GetSceneColor().GetDescriptor().format,
    });
    if (writes_velocity && scene_textures.GetVelocity() != nullptr) {
      desc.AddColorAttachment({
        .texture = scene_textures.GetVelocityResource(),
        .format = scene_textures.GetVelocity()->GetDescriptor().format,
      });
    }
    return desc;
  }

  auto BuildGeometryViewFramebuffer(SceneTextures& scene_textures,
    const bool depth_read_only, std::shared_ptr<graphics::Texture> color = {})
    -> graphics::FramebufferDesc
  {
    auto desc = graphics::FramebufferDesc {};
    if (!color) {
      color = scene_textures.GetSceneColorResource();
    }
    desc.AddColorAttachment({
      .texture = color,
      .format = color->GetDescriptor().format,
    });
    desc.SetDepthAttachment({
      .texture = scene_textures.GetSceneDepthResource(),
      .format = scene_textures.GetSceneDepth().GetDescriptor().format,
      .is_read_only = depth_read_only,
    });
    return desc;
  }

  auto BuildForwardBasePassFramebuffer(SceneTextures& scene_textures,
    const bool depth_read_only) -> graphics::FramebufferDesc
  {
    auto desc = graphics::FramebufferDesc {};
    desc.AddColorAttachment({
      .texture = scene_textures.GetSceneColorResource(),
      .format = scene_textures.GetSceneColor().GetDescriptor().format,
    });
    desc.SetDepthAttachment({
      .texture = scene_textures.GetSceneDepthResource(),
      .format = scene_textures.GetSceneDepth().GetDescriptor().format,
      .is_read_only = depth_read_only,
    });
    return desc;
  }

  auto BuildForwardColorClearFramebuffer(SceneTextures& scene_textures)
    -> graphics::FramebufferDesc
  {
    auto desc = graphics::FramebufferDesc {};
    desc.AddColorAttachment({
      .texture = scene_textures.GetSceneColorResource(),
      .format = scene_textures.GetSceneColor().GetDescriptor().format,
    });
    return desc;
  }

  auto BuildVelocityAuxFramebuffer(SceneTextures& scene_textures,
    const std::shared_ptr<graphics::Texture>& aux_texture)
    -> graphics::FramebufferDesc
  {
    auto desc = graphics::FramebufferDesc {};
    desc.AddColorAttachment({
      .texture = aux_texture,
      .format = aux_texture->GetDescriptor().format,
    });
    desc.SetDepthAttachment({
      .texture = scene_textures.GetSceneDepthResource(),
      .format = scene_textures.GetSceneDepth().GetDescriptor().format,
      .is_read_only = true,
    });
    return desc;
  }

  auto BuildVelocityAuxColorClearFramebuffer(
    const std::shared_ptr<graphics::Texture>& aux_texture)
    -> graphics::FramebufferDesc
  {
    auto desc = graphics::FramebufferDesc {};
    desc.AddColorAttachment({
      .texture = aux_texture,
      .format = aux_texture->GetDescriptor().format,
    });
    return desc;
  }

  auto NeedsVelocityAuxFramebufferRebuild(
    const std::shared_ptr<graphics::Framebuffer>& framebuffer,
    const SceneTextures& scene_textures,
    const std::shared_ptr<graphics::Texture>& aux_texture) -> bool
  {
    if (!framebuffer) {
      return true;
    }

    const auto& desc = framebuffer->GetDescriptor();
    return desc.color_attachments.size() != 1U
      || desc.color_attachments.at(0).texture.get() != aux_texture.get()
      || desc.depth_attachment.texture.get()
      != scene_textures.GetSceneDepthResource().get();
  }

  auto NeedsVelocityAuxColorClearFramebufferRebuild(
    const std::shared_ptr<graphics::Framebuffer>& framebuffer,
    const std::shared_ptr<graphics::Texture>& aux_texture) -> bool
  {
    if (!framebuffer) {
      return true;
    }

    const auto& desc = framebuffer->GetDescriptor();
    return desc.color_attachments.size() != 1U
      || desc.color_attachments.at(0).texture.get() != aux_texture.get()
      || desc.depth_attachment.texture != nullptr;
  }

  auto NeedsFramebufferRebuild(
    const std::shared_ptr<graphics::Framebuffer>& framebuffer,
    const SceneTextures& scene_textures, const bool writes_velocity,
    const bool depth_read_only) -> bool
  {
    if (!framebuffer) {
      return true;
    }

    const auto& desc = framebuffer->GetDescriptor();
    const auto expected_color_attachments = kGBufferColorTargetCount
      + (writes_velocity && scene_textures.GetVelocity() != nullptr ? 1U : 0U);
    if (desc.color_attachments.size() != expected_color_attachments
      || desc.depth_attachment.is_read_only != depth_read_only
      || desc.depth_attachment.texture.get()
        != scene_textures.GetSceneDepthResource().get()) {
      return true;
    }

    const auto basic_mismatch = desc.color_attachments.at(0).texture.get()
        != scene_textures.GetGBufferResource(GBufferIndex::kNormal).get()
      || desc.color_attachments.at(1).texture.get()
        != scene_textures.GetGBufferResource(GBufferIndex::kMaterial).get()
      || desc.color_attachments.at(2).texture.get()
        != scene_textures.GetGBufferResource(GBufferIndex::kBaseColor).get()
      || desc.color_attachments.at(3).texture.get()
        != scene_textures.GetGBufferResource(GBufferIndex::kCustomData).get()
      || desc.color_attachments.at(4).texture.get()
        != scene_textures.GetSceneColorResource().get();
    if (basic_mismatch) {
      return true;
    }
    if (!writes_velocity || scene_textures.GetVelocity() == nullptr) {
      return false;
    }
    return desc.color_attachments.at(kVelocityColorTargetIndex).texture.get()
      != scene_textures.GetVelocityResource().get();
  }

  auto NeedsColorClearFramebufferRebuild(
    const std::shared_ptr<graphics::Framebuffer>& framebuffer,
    const SceneTextures& scene_textures, const bool writes_velocity) -> bool
  {
    if (!framebuffer) {
      return true;
    }

    const auto& desc = framebuffer->GetDescriptor();
    const auto expected_color_attachments = kGBufferColorTargetCount
      + (writes_velocity && scene_textures.GetVelocity() != nullptr ? 1U : 0U);
    if (desc.color_attachments.size() != expected_color_attachments
      || desc.depth_attachment.texture) {
      return true;
    }

    const auto basic_mismatch = desc.color_attachments.at(0).texture.get()
        != scene_textures.GetGBufferResource(GBufferIndex::kNormal).get()
      || desc.color_attachments.at(1).texture.get()
        != scene_textures.GetGBufferResource(GBufferIndex::kMaterial).get()
      || desc.color_attachments.at(2).texture.get()
        != scene_textures.GetGBufferResource(GBufferIndex::kBaseColor).get()
      || desc.color_attachments.at(3).texture.get()
        != scene_textures.GetGBufferResource(GBufferIndex::kCustomData).get()
      || desc.color_attachments.at(4).texture.get()
        != scene_textures.GetSceneColorResource().get();
    if (basic_mismatch) {
      return true;
    }
    if (!writes_velocity || scene_textures.GetVelocity() == nullptr) {
      return false;
    }
    return desc.color_attachments.at(kVelocityColorTargetIndex).texture.get()
      != scene_textures.GetVelocityResource().get();
  }

  auto NeedsGeometryViewFramebufferRebuild(
    const std::shared_ptr<graphics::Framebuffer>& framebuffer,
    const SceneTextures& scene_textures, const bool depth_read_only) -> bool
  {
    if (!framebuffer) {
      return true;
    }

    const auto& desc = framebuffer->GetDescriptor();
    return desc.color_attachments.size() != 1U
      || desc.color_attachments.at(0).texture.get()
      != scene_textures.GetSceneColorResource().get()
      || desc.depth_attachment.texture.get()
      != scene_textures.GetSceneDepthResource().get()
      || desc.depth_attachment.is_read_only != depth_read_only;
  }

  auto NeedsForwardFramebufferRebuild(
    const std::shared_ptr<graphics::Framebuffer>& framebuffer,
    const SceneTextures& scene_textures, const bool depth_read_only) -> bool
  {
    if (!framebuffer) {
      return true;
    }

    const auto& desc = framebuffer->GetDescriptor();
    return desc.color_attachments.size() != 1U
      || desc.color_attachments.at(0).texture.get()
      != scene_textures.GetSceneColorResource().get()
      || desc.depth_attachment.texture.get()
      != scene_textures.GetSceneDepthResource().get()
      || desc.depth_attachment.is_read_only != depth_read_only;
  }

  auto NeedsForwardColorClearFramebufferRebuild(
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

  auto MakeWireframeBlendTarget(const bool overlay) -> graphics::BlendTargetDesc
  {
    if (!overlay) {
      return {
        .blend_enable = false,
        .write_mask = graphics::ColorWriteMask::kAll,
      };
    }
    return {
      .blend_enable = true,
      .src_blend = graphics::BlendFactor::kSrcAlpha,
      .dest_blend = graphics::BlendFactor::kInvSrcAlpha,
      .blend_op = graphics::BlendOp::kAdd,
      .src_blend_alpha = graphics::BlendFactor::kZero,
      .dest_blend_alpha = graphics::BlendFactor::kOne,
      .blend_op_alpha = graphics::BlendOp::kAdd,
      .write_mask = graphics::ColorWriteMask::kAll,
    };
  }

  //! What a geometry view pipeline draws: wireframe edges, or with a geometry
  //! view debug mode, that mode's solid debug colors.
  struct GeometryViewPipeline final {
    ShaderDebugMode debug_mode { ShaderDebugMode::kDisabled };
    internal::MeshRasterState raster_state {};
    bool reverse_z { true };
    bool depth_write { true };
    bool overlay { false };
  };

  //! The geometry view: the scene's geometry drawn straight to scene color
  //! with `BasePassGeometryView.hlsl`, never through GBuffer packing.
  auto BuildGeometryViewPipelineDesc(const SceneTextures& scene_textures,
    const GeometryViewPipeline& pipeline,
    const graphics::Texture* color = nullptr) -> graphics::GraphicsPipelineDesc
  {
    if (!color) {
      color = &scene_textures.GetSceneColor();
    }
    const auto debug
      = DrawsGeometryView(pipeline.debug_mode, RenderMode::kSolid);
    auto root_bindings = vortex::internal::BuildVortexRootBindings();
    auto defines = std::vector<graphics::ShaderDefine> {};
    AddBooleanDefine(pipeline.raster_state.alpha_test, "ALPHA_TEST", defines);
    auto pixel_defines = defines;
    if (debug) {
      AddBooleanDefine(true,
        GetShaderDebugModeInfo(pipeline.debug_mode).shader_define,
        pixel_defines);
    }

    const auto depth_state = graphics::DepthStencilStateDesc {
      .depth_test_enable = true,
      .depth_write_enable = pipeline.depth_write,
      .depth_func = pipeline.reverse_z ? graphics::CompareOp::kGreaterOrEqual
                                       : graphics::CompareOp::kLessOrEqual,
      .stencil_enable = false,
    };

    auto debug_name
      = std::string { pipeline.overlay ? "Vortex.BasePass.WireframeOverlay"
                                       : "Vortex.BasePass.Wireframe" };
    if (debug) {
      debug_name = "Vortex.BasePass.GeometryView.";
      debug_name += to_string(pipeline.debug_mode);
    }

    return graphics::GraphicsPipelineDesc::Builder {}
      .SetVertexShader(graphics::ShaderRequest {
        .stage = ShaderType::kVertex,
        .source_path = "Vortex/Stages/BasePass/BasePassGeometryView.hlsl",
        .entry_point = "BasePassGBufferVS",
        .defines = defines,
      })
      .SetPixelShader(graphics::ShaderRequest {
        .stage = ShaderType::kPixel,
        .source_path = "Vortex/Stages/BasePass/BasePassGeometryView.hlsl",
        .entry_point
        = debug ? "BasePassGeometryDebugPS" : "BasePassWireframePS",
        .defines = pixel_defines,
      })
      .SetPrimitiveTopology(graphics::PrimitiveType::kTriangleList)
      .SetRasterizerState(debug
          ? pipeline.raster_state.Rasterizer()
          : graphics::RasterizerStateDesc::WireframeNoCulling())
      .SetDepthStencilState(depth_state)
      .SetBlendState({ MakeWireframeBlendTarget(pipeline.overlay) })
      .SetFramebufferLayout(graphics::FramebufferLayoutDesc {
        .color_target_formats
        = std::vector<Format> { color->GetDescriptor().format },
        .depth_stencil_format
        = scene_textures.GetSceneDepth().GetDescriptor().format,
        .sample_count = color->GetDescriptor().sample_count,
        .sample_quality = color->GetDescriptor().sample_quality,
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName(std::move(debug_name))
      .Build();
  }

  auto BuildBasePassPipelineDesc(const SceneTextures& scene_textures,
    const BasePassConfig& config, const internal::MeshRasterState raster_state,
    const bool reverse_z, const bool writes_velocity,
    const bool range_only = false) -> graphics::GraphicsPipelineDesc
  {
    auto root_bindings = vortex::internal::BuildVortexRootBindings();
    auto defines = std::vector<graphics::ShaderDefine> {};
    AddBooleanDefine(raster_state.alpha_test, "ALPHA_TEST", defines);
    AddBooleanDefine(writes_velocity, "HAS_VELOCITY", defines);
    AddBooleanDefine(
      config.early_z_pass_done, "OXYGEN_DEPTH_COMPLETE", defines);

    auto blend_targets = std::vector<graphics::BlendTargetDesc>(
      kGBufferColorTargetCount
      + (writes_velocity && scene_textures.GetVelocity() != nullptr ? 1U : 0U));
    for (auto& blend_target : blend_targets) {
      blend_target.blend_enable = false;
      blend_target.write_mask = range_only ? graphics::ColorWriteMask::kNone
                                           : graphics::ColorWriteMask::kAll;
    }

    const auto depth_state = graphics::DepthStencilStateDesc {
      .depth_test_enable = true,
      .depth_write_enable = !config.early_z_pass_done,
      .depth_func = reverse_z ? graphics::CompareOp::kGreaterOrEqual
                              : graphics::CompareOp::kLessOrEqual,
      .stencil_enable = false,
    };

    auto color_formats = std::vector<Format> {
      scene_textures.GetGBufferNormal().GetDescriptor().format,
      scene_textures.GetGBufferMaterial().GetDescriptor().format,
      scene_textures.GetGBufferBaseColor().GetDescriptor().format,
      scene_textures.GetGBufferCustomData().GetDescriptor().format,
      scene_textures.GetSceneColor().GetDescriptor().format,
    };
    if (writes_velocity && scene_textures.GetVelocity() != nullptr) {
      color_formats.push_back(
        scene_textures.GetVelocity()->GetDescriptor().format);
    }

    return graphics::GraphicsPipelineDesc::Builder {}
      .SetVertexShader(graphics::ShaderRequest {
        .stage = ShaderType::kVertex,
        .source_path = "Vortex/Stages/BasePass/BasePassGBuffer.hlsl",
        .entry_point = "BasePassGBufferVS",
        .defines = defines,
      })
      .SetPixelShader(graphics::ShaderRequest {
        .stage = ShaderType::kPixel,
        .source_path = "Vortex/Stages/BasePass/BasePassGBuffer.hlsl",
        .entry_point
        = range_only ? "BasePassValidateRadiancePS" : "BasePassGBufferPS",
        .defines = defines,
      })
      .SetPrimitiveTopology(graphics::PrimitiveType::kTriangleList)
      .SetRasterizerState(raster_state.Rasterizer())
      .SetDepthStencilState(depth_state)
      .SetBlendState(std::move(blend_targets))
      .SetFramebufferLayout(graphics::FramebufferLayoutDesc {
        .color_target_formats = std::move(color_formats),
        .depth_stencil_format
        = scene_textures.GetSceneDepth().GetDescriptor().format,
        .sample_count
        = scene_textures.GetSceneColor().GetDescriptor().sample_count,
        .sample_quality
        = scene_textures.GetSceneColor().GetDescriptor().sample_quality,
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName(raster_state.alpha_test ? "Vortex.BasePass.GBuffer.Masked"
                                            : "Vortex.BasePass.GBuffer.Opaque")
      .Build();
  }

  auto BuildForwardBasePassPipelineDesc(const SceneTextures& scene_textures,
    const BasePassConfig& config, const internal::MeshRasterState raster_state,
    const bool reverse_z, const bool range_only = false)
    -> graphics::GraphicsPipelineDesc
  {
    auto root_bindings = vortex::internal::BuildVortexRootBindings();
    auto defines = std::vector<graphics::ShaderDefine> {
      graphics::ShaderDefine {
        .name = "OXYGEN_OPAQUE_OUTPUT",
        .value = "1",
      },
      graphics::ShaderDefine {
        .name = "OXYGEN_HDR_OUTPUT",
        .value = "1",
      },
    };
    AddBooleanDefine(raster_state.alpha_test, "ALPHA_TEST", defines);
    AddBooleanDefine(
      config.early_z_pass_done, "OXYGEN_DEPTH_COMPLETE", defines);

    auto blend_target = graphics::BlendTargetDesc {};
    blend_target.blend_enable = false;
    blend_target.write_mask = range_only ? graphics::ColorWriteMask::kNone
                                         : graphics::ColorWriteMask::kAll;

    const auto depth_state = graphics::DepthStencilStateDesc {
      .depth_test_enable = true,
      .depth_write_enable = !config.early_z_pass_done,
      .depth_func = reverse_z ? graphics::CompareOp::kGreaterOrEqual
                              : graphics::CompareOp::kLessOrEqual,
      .stencil_enable = false,
    };

    return graphics::GraphicsPipelineDesc::Builder {}
      .SetVertexShader(graphics::ShaderRequest {
        .stage = ShaderType::kVertex,
        .source_path = "Vortex/Stages/Translucency/ForwardMesh_VS.hlsl",
        .entry_point = "VS",
      })
      .SetPixelShader(graphics::ShaderRequest {
        .stage = ShaderType::kPixel,
        .source_path = "Vortex/Stages/Translucency/ForwardMesh_PS.hlsl",
        .entry_point = range_only ? "ValidateRadiancePS" : "PS",
        .defines = std::move(defines),
      })
      .SetPrimitiveTopology(graphics::PrimitiveType::kTriangleList)
      .SetRasterizerState(raster_state.Rasterizer())
      .SetDepthStencilState(depth_state)
      .SetBlendState({ blend_target })
      .SetFramebufferLayout(graphics::FramebufferLayoutDesc {
        .color_target_formats = std::vector<
          Format> { scene_textures.GetSceneColor().GetDescriptor().format },
        .depth_stencil_format
        = scene_textures.GetSceneDepth().GetDescriptor().format,
        .sample_count
        = scene_textures.GetSceneColor().GetDescriptor().sample_count,
        .sample_quality
        = scene_textures.GetSceneColor().GetDescriptor().sample_quality,
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName(raster_state.alpha_test ? "Vortex.BasePass.Forward.Masked"
                                            : "Vortex.BasePass.Forward.Opaque")
      .Build();
  }

  auto BuildVelocityAuxPipelineDesc(const SceneTextures& scene_textures,
    const internal::MeshRasterState raster_state, const bool reverse_z)
    -> graphics::GraphicsPipelineDesc
  {
    auto root_bindings = vortex::internal::BuildVortexRootBindings();
    auto defines = std::vector<graphics::ShaderDefine> {};
    AddBooleanDefine(raster_state.alpha_test, "ALPHA_TEST", defines);
    AddBooleanDefine(true, "USES_MOTION_VECTOR_WORLD_OFFSET", defines);

    auto blend_targets = std::vector<graphics::BlendTargetDesc>(1U);
    blend_targets.front().blend_enable = false;
    blend_targets.front().write_mask = graphics::ColorWriteMask::kAll;

    const auto depth_state = graphics::DepthStencilStateDesc {
      .depth_test_enable = true,
      .depth_write_enable = false,
      .depth_func = reverse_z ? graphics::CompareOp::kGreaterOrEqual
                              : graphics::CompareOp::kLessOrEqual,
      .stencil_enable = false,
    };

    return graphics::GraphicsPipelineDesc::Builder {}
      .SetVertexShader(graphics::ShaderRequest {
        .stage = ShaderType::kVertex,
        .source_path = "Vortex/Stages/BasePass/BasePassVelocityAux.hlsl",
        .entry_point = "BasePassVelocityAuxVS",
        .defines = defines,
      })
      .SetPixelShader(graphics::ShaderRequest {
        .stage = ShaderType::kPixel,
        .source_path = "Vortex/Stages/BasePass/BasePassVelocityAux.hlsl",
        .entry_point = "BasePassVelocityAuxPS",
        .defines = defines,
      })
      .SetPrimitiveTopology(graphics::PrimitiveType::kTriangleList)
      .SetRasterizerState(raster_state.Rasterizer())
      .SetDepthStencilState(depth_state)
      .SetBlendState(std::move(blend_targets))
      .SetFramebufferLayout(graphics::FramebufferLayoutDesc {
        .color_target_formats = std::vector<
          Format> { scene_textures.GetVelocity()->GetDescriptor().format },
        .depth_stencil_format
        = scene_textures.GetSceneDepth().GetDescriptor().format,
        .sample_count
        = scene_textures.GetSceneColor().GetDescriptor().sample_count,
        .sample_quality
        = scene_textures.GetSceneColor().GetDescriptor().sample_quality,
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName(raster_state.alpha_test
          ? "Vortex.BasePass.VelocityAux.Masked"
          : "Vortex.BasePass.VelocityAux.Opaque")
      .Build();
  }

  auto BuildVelocityMergePipelineDesc() -> graphics::ComputePipelineDesc
  {
    auto root_bindings = vortex::internal::BuildVortexRootBindings();
    return graphics::ComputePipelineDesc::Builder {}
      .SetComputeShader(graphics::ShaderRequest {
        .stage = ShaderType::kCompute,
        .source_path = "Vortex/Stages/BasePass/BasePassVelocityMerge.hlsl",
        .entry_point = "BasePassVelocityMergeCS",
      })
      .SetRootBindings(std::span<const graphics::RootBindingItem>(
        root_bindings.data(), root_bindings.size()))
      .SetDebugName("Vortex.BasePass.VelocityMerge")
      .Build();
  }

  auto TryGetVelocityDrawMetadata(const PreparedSceneFrame& prepared_frame,
    const std::uint32_t draw_index) -> const VelocityDrawMetadata*
  {
    if (draw_index >= prepared_frame.velocity_draw_metadata.size()) {
      return nullptr;
    }
    return &*std::next(
      prepared_frame.velocity_draw_metadata.begin(), draw_index);
  }

  auto TryGetCurrentMotionVectorStatusPublication(
    const PreparedSceneFrame& prepared_frame,
    const VelocityDrawMetadata& velocity_metadata)
    -> const MotionVectorStatusPublication*
  {
    if (!HasAnyVelocityDrawPublicationFlag(velocity_metadata.publication_flags,
          VelocityDrawPublicationFlagBits::kCurrentMotionVectorStatusValid)
      || velocity_metadata.current_motion_vector_status_index
        == kInvalidVelocityPublicationIndex
      || velocity_metadata.current_motion_vector_status_index
        >= prepared_frame.current_motion_vector_status_publications.size()) {
      return nullptr;
    }
    return &*std::next(
      prepared_frame.current_motion_vector_status_publications.begin(),
      velocity_metadata.current_motion_vector_status_index);
  }

  auto TryGetPreviousMotionVectorStatusPublication(
    const PreparedSceneFrame& prepared_frame,
    const VelocityDrawMetadata& velocity_metadata)
    -> const MotionVectorStatusPublication*
  {
    if (!HasAnyVelocityDrawPublicationFlag(velocity_metadata.publication_flags,
          VelocityDrawPublicationFlagBits::kPreviousMotionVectorStatusValid)
      || velocity_metadata.previous_motion_vector_status_index
        == kInvalidVelocityPublicationIndex
      || velocity_metadata.previous_motion_vector_status_index
        >= prepared_frame.previous_motion_vector_status_publications.size()) {
      return nullptr;
    }
    return &*std::next(
      prepared_frame.previous_motion_vector_status_publications.begin(),
      velocity_metadata.previous_motion_vector_status_index);
  }

  auto MotionVectorStatusUsesAuxiliaryPath(
    const MotionVectorStatusPublication* const publication) -> bool
  {
    return publication != nullptr
      && HasAnyMotionPublicationCapability(publication->capability_flags,
        MotionPublicationCapabilityBits::kUsesMotionVectorWorldOffset);
  }

  auto DrawRequiresMotionVectorWorldOffset(
    const PreparedSceneFrame& prepared_frame,
    const BasePassDrawCommand& draw_command) -> bool
  {
    const auto* velocity_metadata
      = TryGetVelocityDrawMetadata(prepared_frame, draw_command.draw_index);
    if (velocity_metadata == nullptr) {
      return false;
    }

    return MotionVectorStatusUsesAuxiliaryPath(
             TryGetCurrentMotionVectorStatusPublication(
               prepared_frame, *velocity_metadata))
      || MotionVectorStatusUsesAuxiliaryPath(
        TryGetPreviousMotionVectorStatusPublication(
          prepared_frame, *velocity_metadata));
  }

  auto MakeVelocityAuxCandidates(const PreparedSceneFrame& prepared_frame,
    const std::span<const BasePassDrawCommand> draw_commands)
    -> std::vector<occlusion::internal::IndirectDrawCandidate>
  {
    auto candidates
      = std::vector<occlusion::internal::IndirectDrawCandidate> {};
    for (const auto& draw_command : draw_commands) {
      if (DrawRequiresMotionVectorWorldOffset(prepared_frame, draw_command)) {
        candidates.push_back(occlusion::internal::MakeIndirectDrawCandidate(
          prepared_frame.GetDrawMetadata(), draw_command));
      }
    }
    return candidates;
  }

  auto BeginPersistentWriteTarget(
    graphics::CommandRecorder& recorder, graphics::Texture& texture) -> void
  {
    if (!recorder.IsResourceTracked(texture)
      && !recorder.AdoptKnownResourceState(texture)) {
      auto initial = texture.GetDescriptor().initial_state;
      if (initial == graphics::ResourceStates::kUnknown
        || initial == graphics::ResourceStates::kUndefined) {
        initial = graphics::ResourceStates::kCommon;
      }
      recorder.BeginTrackingResourceState(texture, initial, false);
    }
  }

  auto BeginBasePassResourceTracking(graphics::CommandRecorder& recorder,
    SceneTextures& scene_textures, const BasePassConfig& config) -> void
  {
    BeginPersistentWriteTarget(recorder, scene_textures.GetGBufferNormal());
    BeginPersistentWriteTarget(recorder, scene_textures.GetGBufferMaterial());
    BeginPersistentWriteTarget(recorder, scene_textures.GetGBufferBaseColor());
    BeginPersistentWriteTarget(recorder, scene_textures.GetGBufferCustomData());
    BeginPersistentWriteTarget(recorder, scene_textures.GetSceneColor());
    BeginPersistentWriteTarget(recorder, scene_textures.GetSceneDepth());
    if (scene_textures.GetVelocity() != nullptr) {
      BeginPersistentWriteTarget(recorder, *scene_textures.GetVelocity());
    }

    recorder.RequireResourceState(scene_textures.GetGBufferNormal(),
      graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(scene_textures.GetGBufferMaterial(),
      graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(scene_textures.GetGBufferBaseColor(),
      graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(scene_textures.GetGBufferCustomData(),
      graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(
      scene_textures.GetSceneColor(), graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(scene_textures.GetSceneDepth(),
      config.early_z_pass_done ? graphics::ResourceStates::kDepthRead
                               : graphics::ResourceStates::kDepthWrite);
    if (config.write_velocity && scene_textures.GetVelocity() != nullptr) {
      recorder.RequireResourceState(
        *scene_textures.GetVelocity(), graphics::ResourceStates::kRenderTarget);
    } else if (scene_textures.GetVelocity() != nullptr) {
      recorder.RequireResourceState(*scene_textures.GetVelocity(),
        graphics::ResourceStates::kShaderResource);
    }
  }

  auto TransitionBasePassFinalStates(
    graphics::CommandRecorder& recorder, SceneTextures& scene_textures) -> void
  {
    recorder.RequireResourceState(scene_textures.GetGBufferNormal(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(scene_textures.GetGBufferMaterial(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(scene_textures.GetGBufferBaseColor(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(scene_textures.GetGBufferCustomData(),
      graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(
      scene_textures.GetSceneColor(), graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(
      scene_textures.GetSceneDepth(), graphics::ResourceStates::kDepthRead);
    if (scene_textures.GetVelocity() != nullptr) {
      recorder.RequireResourceState(*scene_textures.GetVelocity(),
        graphics::ResourceStates::kShaderResource);
    }
  }

  auto SetViewportAndScissor(graphics::CommandRecorder& recorder,
    const RenderContext& ctx, const SceneTextures& scene_textures) -> void
  {
    const auto extent = scene_textures.GetExtent();
    if (ctx.current_view.resolved_view != nullptr) {
      const auto clamped
        = oxygen::vortex::internal::ResolveClampedViewportState(
          ctx.current_view.resolved_view->Viewport(),
          ctx.current_view.resolved_view->Scissor(), extent.x, extent.y);
      recorder.SetViewport(clamped.viewport);
      recorder.SetScissors(clamped.scissors);
      return;
    }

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

} // namespace

BasePassModule::BasePassModule(
  Renderer& renderer, const SceneTexturesConfig& scene_textures_config)
  : renderer_(renderer)
  , mesh_processor_(std::make_unique<BasePassMeshProcessor>(renderer))
  , list_builder_(std::make_unique<occlusion::internal::IndirectListBuilder>(
      renderer, "Vortex.Stage9.BasePass.Lists"))
{
  std::ignore = scene_textures_config;
}

BasePassModule::~BasePassModule()
{
  if (auto* gfx = renderer_.GetGraphics().get(); gfx != nullptr) {
    ResetStageTexture(*gfx, velocity_base_copy_);
    ResetStageTexture(*gfx, velocity_motion_vector_world_offset_);
  }
}

auto BasePassModule::WriteVelocityMergeInputs(Graphics& gfx,
  const RenderContext& ctx, const std::uint32_t base_velocity_srv,
  const std::uint32_t aux_velocity_srv) -> ShaderVisibleIndex
{
  if (!velocity_merge_inputs_publisher_) {
    velocity_merge_inputs_publisher_ = std::make_unique<
      internal::PerViewStructuredPublisher<std::array<std::uint32_t, 4>>>(
      observer_ptr { &gfx }, renderer_.GetStagingProvider(),
      observer_ptr { &renderer_.GetInlineTransfersCoordinator() },
      "Vortex.Stage9.VelocityMerge.Inputs");
  }
  velocity_merge_inputs_publisher_->OnFrameStart(
    ctx.frame_sequence, ctx.frame_slot);
  return internal::SlotOrInvalid(
    velocity_merge_inputs_publisher_->Publish(ctx.current_view.view_id,
      { base_velocity_srv, aux_velocity_srv, 0U, 0U }),
    ctx.current_view.view_id, "velocity merge inputs");
}

auto BasePassModule::WriteWireframeConstants(Graphics& gfx,
  const RenderContext& ctx, const bool write_pre_exposed) -> ShaderVisibleIndex
{
  if (!wireframe_constants_publisher_) {
    wireframe_constants_publisher_ = std::make_unique<
      internal::PerViewStructuredPublisher<std::array<float, 8>>>(
      observer_ptr { &gfx }, renderer_.GetStagingProvider(),
      observer_ptr { &renderer_.GetInlineTransfersCoordinator() },
      "Vortex.Stage20.Wireframe.PassConstants");
  }
  if (wireframe_constants_frame_ != ctx.frame_sequence) {
    wireframe_constants_publisher_->OnFrameStart(
      ctx.frame_sequence, ctx.frame_slot);
    wireframe_constants_frame_ = ctx.frame_sequence;
  }
  const auto constants = WireframePassConstants {
    .wire_color = { ctx.wireframe_color.r, ctx.wireframe_color.g,
      ctx.wireframe_color.b, ctx.wireframe_color.a, },
    .write_pre_exposed = write_pre_exposed ? 1.0F : 0.0F,
  };
  return internal::RequirePublished(
    wireframe_constants_publisher_->Publish(
      ctx.current_view.view_id, std::bit_cast<std::array<float, 8>>(constants)),
    ctx.current_view.view_id, "wireframe pass constants");
}

auto BasePassModule::BuildDrawList(RenderContext& ctx,
  graphics::CommandRecorder& recorder,
  const std::span<const occlusion::internal::IndirectDrawCandidate> candidates)
  -> occlusion::internal::IndirectDrawList
{
  return list_builder_->Build(recorder, ctx.frame_sequence, ctx.frame_slot,
    candidates, ctx.current_view.draw_visibility,
    DrawVisibilityPredicate::Drawn());
}

auto BasePassModule::Execute(RenderContext& ctx,
  graphics::CommandRecorder& recorder, SceneTextures& scene_textures)
  -> BasePassExecutionResult
{
  const profiling::CpuProfileScope cpu_scope(
    "Vortex.BasePass.Execute", profiling::ProfileCategory::kPass);
  last_execution_result_ = {};
  const auto geometry_view_only
    = DrawsGeometryView(config_.shader_debug_mode, config_.render_mode);
  const auto forward_solid
    = config_.shading_mode == ShadingMode::kForward && !geometry_view_only;
  if (config_.shading_mode != ShadingMode::kDeferred && !forward_solid
    && !geometry_view_only) {
    return last_execution_result_;
  }

  const auto has_current_view_payload = mesh_processor_ != nullptr
    && ctx.current_view.prepared_frame != nullptr
    && ctx.current_view.prepared_frame->IsValid();
  if (!has_current_view_payload) {
    return last_execution_result_;
  }

  const auto writes_velocity = !forward_solid && config_.write_velocity
    && scene_textures.GetVelocity() != nullptr;
  const auto draw_command_mode
    = geometry_view_only ? ShadingMode::kDeferred : config_.shading_mode;
  mesh_processor_->BuildDrawCommands(
    *ctx.current_view.prepared_frame, draw_command_mode, writes_velocity);
  last_execution_result_.draw_count
    = static_cast<std::uint32_t>(mesh_processor_->GetDrawCommands().size());

  auto* gfx = renderer_.GetGraphics().get();
  if (gfx == nullptr || !ctx.view_constants.IsValid()) {
    return last_execution_result_;
  }
  const auto& prepared_frame = *ctx.current_view.prepared_frame;
  const auto requires_velocity_aux = writes_velocity
    && std::ranges::any_of(mesh_processor_->GetDrawCommands(),
      [&prepared_frame](const BasePassDrawCommand& draw_command) -> bool {
        return DrawRequiresMotionVectorWorldOffset(
          prepared_frame, draw_command);
      });

  graphics::GpuEventScope stage_scope(recorder, gpu_work::kBasePassLabel,
    profiling::ProfileGranularity::kTelemetry,
    profiling::ProfileCategory::kPass);
  const auto draw_list = BuildDrawList(ctx, recorder,
    occlusion::internal::MakeIndirectDrawCandidates(
      prepared_frame.GetDrawMetadata(), mesh_processor_->GetDrawCommands()));

  last_execution_result_.completed_velocity_for_dynamic_geometry
    = !config_.write_velocity;
  last_execution_result_.wrote_velocity_target = writes_velocity;

  const auto reverse_z = ctx.current_view.resolved_view == nullptr
    || ctx.current_view.resolved_view->ReverseZ();

  const auto root_constants_param
    = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants);
  const auto view_constants_param
    = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kViewConstants);

  if (geometry_view_only) {
    const auto depth_read_only = false;
    if (NeedsGeometryViewFramebufferRebuild(
          geometry_view_framebuffer_, scene_textures, depth_read_only)) {
      geometry_view_framebuffer_ = gfx->CreateFramebuffer(
        BuildGeometryViewFramebuffer(scene_textures, depth_read_only));
    }

    BeginPersistentWriteTarget(recorder, scene_textures.GetSceneColor());
    BeginPersistentWriteTarget(recorder, scene_textures.GetSceneDepth());
    recorder.RequireResourceState(
      scene_textures.GetSceneColor(), graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(
      scene_textures.GetSceneDepth(), graphics::ResourceStates::kDepthWrite);
    recorder.FlushBarriers();

    graphics::GpuEventScope wire_scope(recorder,
      "Vortex.Stage9.BasePass.GeometryView",
      profiling::ProfileGranularity::kDiagnostic,
      profiling::ProfileCategory::kPass);
    recorder.ClearFramebuffer(
      *geometry_view_framebuffer_, std::nullopt, reverse_z ? 0.0F : 1.0F, 0U);
    recorder.BindFrameBuffer(*geometry_view_framebuffer_);
    SetViewportAndScissor(recorder, ctx, scene_textures);
    const auto wireframe_constants_index
      = WriteWireframeConstants(*gfx, ctx, true);
    occlusion::internal::IndirectListBuilder::Draw(recorder, draw_list,
      [&](const internal::MeshRasterState& raster_state) -> void {
        recorder.SetPipelineState(BuildGeometryViewPipelineDesc(scene_textures,
          GeometryViewPipeline {
            .debug_mode = config_.shader_debug_mode,
            .raster_state = raster_state,
            .reverse_z = reverse_z,
            .depth_write = true,
            .overlay = false,
          }));
        recorder.SetGraphicsRootConstantBufferView(
          view_constants_param, ctx.view_constants.GpuAddress());
        recorder.SetGraphicsRoot32BitConstant(
          root_constants_param, wireframe_constants_index.get(), 1U);
      });

    recorder.RequireResourceState(
      scene_textures.GetSceneColor(), graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(
      scene_textures.GetSceneDepth(), graphics::ResourceStates::kDepthRead);
    last_execution_result_.completed_velocity_for_dynamic_geometry = true;
    last_execution_result_.wrote_velocity_target = false;
    last_execution_result_.wrote_scene_color = true;
    return last_execution_result_;
  }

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

  const auto validate_without_prepass = [&] -> void {
    if (config_.early_z_pass_done || !ctx.current_view.frame_exposure) {
      return;
    }
    // Without a complete prepass, only the finished depth buffer determines
    // visibility independently of draw order. Replay with color/depth writes
    // disabled; the same shader checks only surviving material sources.
    graphics::GpuEventScope range_scope(recorder,
      "Vortex.Stage9.BasePass.VisibleRadianceCheck",
      profiling::ProfileGranularity::kDiagnostic,
      profiling::ProfileCategory::kPass);
    auto range_config = config_;
    range_config.early_z_pass_done = true;
    auto& target
      = forward_solid ? forward_range_framebuffer_ : range_framebuffer_;
    if (forward_solid) {
      if (NeedsForwardFramebufferRebuild(target, scene_textures, true)) {
        target = gfx->CreateFramebuffer(
          BuildForwardBasePassFramebuffer(scene_textures, true));
      }
    } else if (NeedsFramebufferRebuild(
                 target, scene_textures, writes_velocity, true)) {
      target = gfx->CreateFramebuffer(
        BuildBasePassFramebuffer(scene_textures, true, writes_velocity));
    }
    recorder.RequireResourceState(
      scene_textures.GetSceneDepth(), graphics::ResourceStates::kDepthRead);
    recorder.FlushBarriers();
    recorder.BindFrameBuffer(*target);
    occlusion::internal::IndirectListBuilder::Draw(recorder, draw_list,
      [&](const internal::MeshRasterState& raster_state) -> void {
        recorder.SetPipelineState(forward_solid
            ? BuildForwardBasePassPipelineDesc(
                scene_textures, range_config, raster_state, reverse_z, true)
            : BuildBasePassPipelineDesc(scene_textures, range_config,
                raster_state, reverse_z, writes_velocity, true));
        recorder.SetGraphicsRootConstantBufferView(
          view_constants_param, ctx.view_constants.GpuAddress());
        recorder.SetGraphicsRoot32BitConstant(
          root_constants_param, kInvalidShaderVisibleIndex.get(), 1U);
      });
  };

  if (forward_solid) {
    const auto depth_read_only = config_.early_z_pass_done;
    if (NeedsForwardFramebufferRebuild(
          forward_framebuffer_, scene_textures, depth_read_only)) {
      forward_framebuffer_ = gfx->CreateFramebuffer(
        BuildForwardBasePassFramebuffer(scene_textures, depth_read_only));
    }
    if (config_.early_z_pass_done
      && NeedsForwardColorClearFramebufferRebuild(
        forward_color_clear_framebuffer_, scene_textures)) {
      forward_color_clear_framebuffer_ = gfx->CreateFramebuffer(
        BuildForwardColorClearFramebuffer(scene_textures));
    }

    BeginPersistentWriteTarget(recorder, scene_textures.GetSceneColor());
    BeginPersistentWriteTarget(recorder, scene_textures.GetSceneDepth());
    recorder.RequireResourceState(
      scene_textures.GetSceneColor(), graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(scene_textures.GetSceneDepth(),
      depth_read_only ? graphics::ResourceStates::kDepthRead
                      : graphics::ResourceStates::kDepthWrite);
    recorder.FlushBarriers();

    graphics::GpuEventScope forward_scope(recorder,
      "Vortex.Stage9.BasePass.Forward",
      profiling::ProfileGranularity::kDiagnostic,
      profiling::ProfileCategory::kPass);
    if (!config_.early_z_pass_done) {
      recorder.ClearFramebuffer(
        *forward_framebuffer_, std::nullopt, reverse_z ? 0.0F : 1.0F, 0U);
    } else if (forward_color_clear_framebuffer_) {
      recorder.ClearFramebuffer(*forward_color_clear_framebuffer_);
    }
    recorder.BindFrameBuffer(*forward_framebuffer_);
    SetViewportAndScissor(recorder, ctx, scene_textures);

    occlusion::internal::IndirectListBuilder::Draw(recorder, draw_list,
      [&](const internal::MeshRasterState& raster_state) -> void {
        recorder.SetPipelineState(BuildForwardBasePassPipelineDesc(
          scene_textures, config_, raster_state, reverse_z));
        recorder.SetGraphicsRootConstantBufferView(
          view_constants_param, ctx.view_constants.GpuAddress());
        recorder.SetGraphicsRoot32BitConstant(
          root_constants_param, kInvalidShaderVisibleIndex.get(), 1U);
      });

    validate_without_prepass();
    recorder.RequireResourceState(
      scene_textures.GetSceneColor(), graphics::ResourceStates::kRenderTarget);
    recorder.RequireResourceState(
      scene_textures.GetSceneDepth(), graphics::ResourceStates::kDepthRead);
    last_execution_result_.completed_velocity_for_dynamic_geometry = true;
    last_execution_result_.wrote_velocity_target = false;
    last_execution_result_.wrote_scene_color = true;
    return last_execution_result_;
  }

  last_execution_result_.published_base_pass_products = true;
  last_execution_result_.wrote_scene_color = true;
  BeginBasePassResourceTracking(recorder, scene_textures, config_);

  if (NeedsFramebufferRebuild(framebuffer_, scene_textures, writes_velocity,
        config_.early_z_pass_done)) {
    framebuffer_ = gfx->CreateFramebuffer(BuildBasePassFramebuffer(
      scene_textures, config_.early_z_pass_done, writes_velocity));
  }
  if (config_.early_z_pass_done
    && NeedsColorClearFramebufferRebuild(
      color_clear_framebuffer_, scene_textures, writes_velocity)) {
    color_clear_framebuffer_ = gfx->CreateFramebuffer(
      BuildBasePassColorClearFramebuffer(scene_textures, writes_velocity));
  }

  recorder.FlushBarriers();

  {
    graphics::GpuEventScope main_pass_scope(recorder,
      "Vortex.Stage9.BasePass.MainPass",
      profiling::ProfileGranularity::kDiagnostic,
      profiling::ProfileCategory::kPass);
    if (!config_.early_z_pass_done) {
      recorder.ClearFramebuffer(
        *framebuffer_, std::nullopt, reverse_z ? 0.0F : 1.0F, 0U);
    } else if (color_clear_framebuffer_) {
      recorder.ClearFramebuffer(*color_clear_framebuffer_);
    }
    recorder.BindFrameBuffer(*framebuffer_);
    SetViewportAndScissor(recorder, ctx, scene_textures);
    occlusion::internal::IndirectListBuilder::Draw(recorder, draw_list,
      [&](const internal::MeshRasterState& raster_state) -> void {
        recorder.SetPipelineState(BuildBasePassPipelineDesc(
          scene_textures, config_, raster_state, reverse_z, writes_velocity));
        recorder.SetGraphicsRootConstantBufferView(
          view_constants_param, ctx.view_constants.GpuAddress());
        recorder.SetGraphicsRoot32BitConstant(
          root_constants_param, kInvalidShaderVisibleIndex.get(), 1U);
      });
  }

  validate_without_prepass();

  if (requires_velocity_aux) {
    auto& velocity_base_copy
      = EnsureStageTexture(*gfx, velocity_base_copy_, "VelocityBasePassCopy",
        *scene_textures.GetVelocity(), false, true, false);
    auto& velocity_aux = EnsureStageTexture(*gfx,
      velocity_motion_vector_world_offset_, "VelocityMotionVectorWorldOffset",
      *scene_textures.GetVelocity(), true, true, false);

    if (NeedsVelocityAuxFramebufferRebuild(velocity_aux_framebuffer_,
          scene_textures, velocity_motion_vector_world_offset_)) {
      velocity_aux_framebuffer_
        = gfx->CreateFramebuffer(BuildVelocityAuxFramebuffer(
          scene_textures, velocity_motion_vector_world_offset_));
    }
    if (NeedsVelocityAuxColorClearFramebufferRebuild(
          velocity_aux_color_clear_framebuffer_,
          velocity_motion_vector_world_offset_)) {
      velocity_aux_color_clear_framebuffer_
        = gfx->CreateFramebuffer(BuildVelocityAuxColorClearFramebuffer(
          velocity_motion_vector_world_offset_));
    }

    BeginPersistentWriteTarget(recorder, velocity_base_copy);
    BeginPersistentWriteTarget(recorder, velocity_aux);
    recorder.RequireResourceState(
      *scene_textures.GetVelocity(), graphics::ResourceStates::kCopySource);
    recorder.RequireResourceState(
      velocity_base_copy, graphics::ResourceStates::kCopyDest);
    recorder.RequireResourceState(
      velocity_aux, graphics::ResourceStates::kRenderTarget);
    recorder.FlushBarriers();
    recorder.CopyTexture(*scene_textures.GetVelocity(),
      graphics::TextureSlice {},
      graphics::TextureSubResourceSet::EntireTexture(), velocity_base_copy,
      graphics::TextureSlice {},
      graphics::TextureSubResourceSet::EntireTexture());
    const auto velocity_aux_list = BuildDrawList(ctx, recorder,
      MakeVelocityAuxCandidates(
        prepared_frame, mesh_processor_->GetDrawCommands()));

    {
      graphics::GpuEventScope velocity_aux_scope(recorder,
        "Vortex.Stage9.BasePass.VelocityAux",
        profiling::ProfileGranularity::kDiagnostic,
        profiling::ProfileCategory::kPass);
      recorder.ClearFramebuffer(*velocity_aux_color_clear_framebuffer_,
        std::vector<std::optional<graphics::Color>> {
          graphics::Color { 0.0F, 0.0F, 0.0F, 0.0F },
        },
        std::nullopt, std::nullopt);
      recorder.BindFrameBuffer(*velocity_aux_framebuffer_);
      SetViewportAndScissor(recorder, ctx, scene_textures);

      occlusion::internal::IndirectListBuilder::Draw(recorder,
        velocity_aux_list,
        [&](const internal::MeshRasterState& raster_state) -> void {
          recorder.SetPipelineState(BuildVelocityAuxPipelineDesc(
            scene_textures, raster_state, reverse_z));
          recorder.SetGraphicsRootConstantBufferView(
            view_constants_param, ctx.view_constants.GpuAddress());
          recorder.SetGraphicsRoot32BitConstant(
            root_constants_param, kInvalidShaderVisibleIndex.get(), 1U);
        });
    }

    const auto velocity_base_copy_srv = RegisterTextureView(
      *gfx, velocity_base_copy, MakeTextureSrvDesc(velocity_base_copy));
    const auto velocity_aux_srv = RegisterTextureView(
      *gfx, velocity_aux, MakeTextureSrvDesc(velocity_aux));
    const auto merge_inputs = WriteVelocityMergeInputs(
      *gfx, ctx, velocity_base_copy_srv, velocity_aux_srv);
    if (!merge_inputs.IsValid()) {
      LOG_F(ERROR, "BasePassModule: velocity merge inputs were not published");
      return last_execution_result_;
    }

    recorder.RequireResourceState(
      velocity_base_copy, graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(
      velocity_aux, graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(*scene_textures.GetVelocity(),
      graphics::ResourceStates::kUnorderedAccess);
    recorder.FlushBarriers();

    {
      graphics::GpuEventScope velocity_merge_scope(recorder,
        "Vortex.Stage9.BasePass.VelocityMerge",
        profiling::ProfileGranularity::kDiagnostic,
        profiling::ProfileCategory::kPass);
      recorder.SetPipelineState(BuildVelocityMergePipelineDesc());
      recorder.SetComputeRootConstantBufferView(
        view_constants_param, ctx.view_constants.GpuAddress());
      recorder.SetComputeRoot32BitConstant(root_constants_param, 0U, 0U);
      recorder.SetComputeRoot32BitConstant(
        root_constants_param, merge_inputs.get(), 1U);
      const auto extent = scene_textures.GetExtent();
      recorder.Dispatch((extent.x + (kVelocityMergeThreadGroupSize - 1U))
          / kVelocityMergeThreadGroupSize,
        (extent.y + (kVelocityMergeThreadGroupSize - 1U))
          / kVelocityMergeThreadGroupSize,
        1U);
    }
  }

  last_execution_result_.completed_velocity_for_dynamic_geometry
    = !config_.write_velocity || writes_velocity;
  TransitionBasePassFinalStates(recorder, scene_textures);

  last_execution_result_.published_base_pass_products = true;
  return last_execution_result_;
}

auto BasePassModule::ExecuteWireframeOverlay(RenderContext& ctx,
  graphics::CommandRecorder& recorder, SceneTextures& scene_textures,
  const graphics::Framebuffer* display_target) -> std::uint32_t
{
  if (config_.shading_mode != ShadingMode::kDeferred) {
    return 0U;
  }
  const auto has_current_view_payload = mesh_processor_ != nullptr
    && ctx.current_view.prepared_frame != nullptr
    && ctx.current_view.prepared_frame->IsValid();
  if (!has_current_view_payload) {
    return 0U;
  }

  auto* gfx = renderer_.GetGraphics().get();
  if (gfx == nullptr || !ctx.view_constants.IsValid()) {
    return 0U;
  }

  const auto& prepared_frame = *ctx.current_view.prepared_frame;
  mesh_processor_->BuildDrawCommands(
    prepared_frame, config_.shading_mode, false);
  const auto draw_count
    = static_cast<std::uint32_t>(mesh_processor_->GetDrawCommands().size());
  if (draw_count == 0U) {
    return 0U;
  }

  graphics::GpuEventScope overlay_scope(recorder,
    gpu_work::kWireframeOverlayLabel, profiling::ProfileGranularity::kTelemetry,
    profiling::ProfileCategory::kPass);

  constexpr auto depth_read_only = true;
  auto color = display_target
    ? display_target->GetDescriptor().color_attachments.front().texture
    : scene_textures.GetSceneColorResource();
  const auto& old_target = geometry_view_framebuffer_;
  if (!old_target
    || old_target->GetDescriptor().color_attachments.front().texture != color
    || old_target->GetDescriptor().depth_attachment.texture
      != scene_textures.GetSceneDepthResource()) {
    geometry_view_framebuffer_ = gfx->CreateFramebuffer(
      BuildGeometryViewFramebuffer(scene_textures, depth_read_only, color));
  }
  BeginPersistentWriteTarget(recorder, *color);
  BeginPersistentWriteTarget(recorder, scene_textures.GetSceneDepth());
  recorder.RequireResourceState(
    *color, graphics::ResourceStates::kRenderTarget);
  recorder.RequireResourceState(
    scene_textures.GetSceneDepth(), graphics::ResourceStates::kDepthRead);
  const auto draw_list = BuildDrawList(ctx, recorder,
    occlusion::internal::MakeIndirectDrawCandidates(
      prepared_frame.GetDrawMetadata(), mesh_processor_->GetDrawCommands()));
  recorder.FlushBarriers();
  recorder.BindFrameBuffer(*geometry_view_framebuffer_);
  SetViewportAndScissor(recorder, ctx, scene_textures);

  const auto reverse_z = ctx.current_view.resolved_view == nullptr
    || ctx.current_view.resolved_view->ReverseZ();
  const auto wireframe_constants_index
    = WriteWireframeConstants(*gfx, ctx, display_target == nullptr);
  const auto root_constants_param
    = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants);
  const auto view_constants_param
    = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kViewConstants);
  occlusion::internal::IndirectListBuilder::Draw(recorder, draw_list,
    [&](const internal::MeshRasterState& raster_state) -> void {
      recorder.SetPipelineState(BuildGeometryViewPipelineDesc(scene_textures,
        GeometryViewPipeline {
          .raster_state = raster_state,
          .reverse_z = reverse_z,
          .depth_write = false,
          .overlay = true,
        },
        color.get()));
      recorder.SetGraphicsRootConstantBufferView(
        view_constants_param, ctx.view_constants.GpuAddress());
      recorder.SetGraphicsRoot32BitConstant(
        root_constants_param, wireframe_constants_index.get(), 1U);
    });

  recorder.RequireResourceState(
    *color, graphics::ResourceStates::kRenderTarget);
  recorder.RequireResourceState(
    scene_textures.GetSceneDepth(), graphics::ResourceStates::kDepthRead);
  return draw_count;
}

void BasePassModule::SetConfig(const BasePassConfig& config)
{
  config_ = config;
}

auto BasePassModule::HasPublishedBasePassProducts() const -> bool
{
  return last_execution_result_.published_base_pass_products;
}

auto BasePassModule::HasCompletedVelocityForDynamicGeometry() const -> bool
{
  return last_execution_result_.completed_velocity_for_dynamic_geometry;
}

auto BasePassModule::GetLastExecutionResult() const
  -> const BasePassExecutionResult&
{
  return last_execution_result_;
}

} // namespace oxygen::vortex
