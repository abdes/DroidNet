//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_RENDERER_MASKEDALPHATESTVIEW_HLSLI
#define OXYGEN_D3D12_SHADERS_RENDERER_MASKEDALPHATESTVIEW_HLSLI

// Camera-view masked alpha test: resolves the draw's material through the bound
// view. Non-camera passes use EvaluateMaskedAlphaTestFromSlots with their own
// inputs record.

#include "Vortex/Contracts/Draw/DrawHelpers.hlsli"
#include "Vortex/Shared/MaskedAlphaTest.hlsli"

static inline MaskedAlphaTestResult EvaluateMaskedAlphaTest(
  float4 uvs, uint draw_index)
{
  DrawMaterial material;
  if (!TryLoadDrawMaterial(
        LoadResolvedDrawFrameBindings(), draw_index, material)) {
    return (MaskedAlphaTestResult)0;
  }
  return EvaluateMaskedAlphaTestForMaterial(uvs, material.constants);
}

#endif // OXYGEN_D3D12_SHADERS_RENDERER_MASKEDALPHATESTVIEW_HLSLI
