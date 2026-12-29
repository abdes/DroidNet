//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_RENDERER_MASKEDALPHATEST_HLSLI
#define OXYGEN_D3D12_SHADERS_RENDERER_MASKEDALPHATEST_HLSLI

// Pure masked alpha test: callers pass the bindings of the draws or the
// material. Camera passes resolve them through MaskedAlphaTestView.hlsli.

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/Contracts/Definitions/MaterialFlags.hlsli"
#include "Vortex/Contracts/Draw/DrawEffects.hlsli"
#include "Vortex/Contracts/Draw/DrawFlags.hlsli"
#include "Vortex/Contracts/Draw/MaterialShadingConstants.hlsli"

struct MaskedAlphaTestResult {
  bool has_material_data;
  bool alpha_test_enabled;
  float alpha;
  float cutoff;
  // Of the effect that lies over the material.
  float opacity;
};

// A draw's material, with what else material evaluation needs of the draw.
struct DrawMaterial {
  MaterialShadingConstants constants;
  uint material_handle;
  uint primitive_flags;
  EffectRow effect;
};

static inline bool TryLoadMaterial(uint material_shading_constants_slot,
  uint material_index, out MaterialShadingConstants material)
{
  material = (MaterialShadingConstants)0;
  if (material_shading_constants_slot == K_INVALID_BINDLESS_INDEX
    || !BX_IN_MATERIALS(material_shading_constants_slot)) {
    return false;
  }
  StructuredBuffer<MaterialShadingConstants> materials
    = ResourceDescriptorHeap[material_shading_constants_slot];
  uint material_count = 0u;
  uint material_stride = 0u;
  materials.GetDimensions(material_count, material_stride);
  if (material_index >= material_count) {
    return false;
  }
  material = materials[material_index];
  return true;
}

static inline bool TryLoadDrawMaterial(
  DrawFrameBindings bindings, uint draw_index, out DrawMaterial material)
{
  material = (DrawMaterial)0;
  DrawRow draw;
  if (!TryLoadDrawRow(bindings.draw_rows_slot, draw_index, draw)) {
    return false;
  }
  material.material_handle = draw.material_index;
  material.primitive_flags = draw.primitive_flags;
  material.effect
    = LoadDrawEffect(bindings.effect_rows_slot, draw.effect_index);
  return TryLoadMaterial(bindings.material_shading_constants_slot,
    draw.material_index, material.constants);
}

static inline float SampleMaskedMaterialAlpha(
  float4 uvs, MaterialShadingConstants material)
{
  float alpha = material.base_color.a;
  const bool no_texture_sampling
    = (material.flags & MATERIAL_FLAG_NO_TEXTURE_SAMPLING) != 0u;

  if (!no_texture_sampling
    && material.base_color_texture_index != K_INVALID_BINDLESS_INDEX) {
    alpha *= SampleSlot(material.base_color_texture_index,
      material.base_color_sampling, uvs)
               .a;
  }

  return alpha;
}

static inline MaskedAlphaTestResult EvaluateMaskedAlphaTestForMaterial(
  float4 uvs, DrawMaterial draw_material)
{
  const MaterialShadingConstants material = draw_material.constants;
  MaskedAlphaTestResult result = (MaskedAlphaTestResult)0;
  result.opacity = draw_material.effect.opacity;
  result.has_material_data = true;
  result.alpha_test_enabled = (material.flags & MATERIAL_FLAG_ALPHA_TEST) != 0u;
  if (!result.alpha_test_enabled) {
    return result;
  }

  result.alpha = SampleMaskedMaterialAlpha(uvs, material);
  result.cutoff = material.alpha_cutoff;
  return result;
}

static inline MaskedAlphaTestResult EvaluateMaskedAlphaTestForDraw(
  float4 uvs, DrawFrameBindings bindings, uint draw_index)
{
  DrawMaterial material;
  if (!TryLoadDrawMaterial(bindings, draw_index, material)) {
    return (MaskedAlphaTestResult)0;
  }
  return EvaluateMaskedAlphaTestForMaterial(uvs, material);
}

// Leaves out the holes of the material, and nothing of what dissolves. The
// outline of a thing and whether it can be picked go by its whole shape.
// Masked pixels without material data are discarded, never kept unclipped.
static inline void ApplyMaskedAlphaClip(MaskedAlphaTestResult result)
{
  if (!result.has_material_data) {
    discard;
  }
  if (result.alpha_test_enabled) {
    clip(result.alpha - result.cutoff);
  }
}

// Leaves out the holes of the material, and what is dissolved of it in a
// picture. `position` is SV_Position.
static inline void ClipInPicture(MaskedAlphaTestResult result, float4 position)
{
  ApplyMaskedAlphaClip(result);
  if (result.opacity <= DissolveThresholdOfPicture((uint2)position.xy)) {
    discard;
  }
}

// The same in a shadow map.
static inline void ClipInShadowMap(
  MaskedAlphaTestResult result, float4 position)
{
  ApplyMaskedAlphaClip(result);
  if (result.opacity <= DissolveThresholdOfShadow((uint2)position.xy)) {
    discard;
  }
}

#endif // OXYGEN_D3D12_SHADERS_RENDERER_MASKEDALPHATEST_HLSLI
