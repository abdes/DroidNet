//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <ranges>
#include <span>
#include <vector>

#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/Shaders.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Vortex/Internal/BindlessRootBindings.h>
#include <Oxygen/Vortex/Internal/MeshRasterState.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowDepthDraws.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/PassMask.h>

namespace oxygen::vortex::shadows::internal {

auto MakeShadowDepthPipeline(const graphics::TextureDesc& surface,
  const vortex::internal::MeshRasterState& raster_state,
  const ShadowDepthSource source) -> graphics::GraphicsPipelineDesc
{
  constexpr auto kPath = "Vortex/Services/Shadows/DirectionalShadowDepth.hlsl";
  static const auto root_bindings = vortex::internal::BuildVortexRootBindings();
  auto defines = std::vector<graphics::ShaderDefine> {};
  if (source == ShadowDepthSource::kSides) {
    defines.push_back({ .name = "SHADOW_SIDES", .value = "1" });
  }
  if (raster_state.alpha_test) {
    defines.push_back({ .name = "ALPHA_TEST", .value = "1" });
  }
  if (surface.texture_type == TextureType::kTextureCubeArray) {
    defines.push_back({ .name = "CUBE_SHADOW", .value = "1" });
  }
  return graphics::GraphicsPipelineDesc::Builder {}
    .SetVertexShader({
      .stage = ShaderType::kVertex,
      .source_path = kPath,
      .entry_point = "VortexShadowDepthVS",
      .defines = defines,
    })
    .SetPixelShader({
      .stage = ShaderType::kPixel,
      .source_path = kPath,
      .entry_point = "VortexShadowDepthMaskedPS",
      .defines = defines,
    })
    .SetPrimitiveTopology(graphics::PrimitiveType::kTriangleList)
    .SetRasterizerState(raster_state.Rasterizer())
    .SetDepthStencilState({
      .depth_test_enable = true,
      .depth_write_enable = true,
      .depth_func = graphics::CompareOp::kGreaterOrEqual,
      .stencil_enable = false,
    })
    .SetFramebufferLayout({
      .color_target_formats = {},
      .depth_stencil_format = surface.format,
      .sample_count = surface.sample_count,
      .sample_quality = surface.sample_quality,
    })
    .SetRootBindings(std::span<const graphics::RootBindingItem>(root_bindings))
    .SetDebugName(raster_state.alpha_test ? "Vortex.ShadowDepth.Masked"
                                          : "Vortex.ShadowDepth.Opaque")
    .Build();
}

auto CollectShadowCasters(const PreparedSceneFrame& prepared_scene)
  -> std::vector<DrawWithState>
{
  const auto metadata = prepared_scene.GetDrawMetadata();
  auto candidates = std::vector<DrawWithState> {};
  candidates.reserve(metadata.size());
  for (const auto& [index, draw] : std::views::enumerate(metadata)) {
    if (draw.flags.IsSet(PassMaskBit::kShadowCaster)) {
      candidates.push_back({
        .draw_index = static_cast<std::uint32_t>(index),
        .state = PipelineStateOf(draw.flags),
      });
    }
  }
  return candidates;
}

} // namespace oxygen::vortex::shadows::internal
