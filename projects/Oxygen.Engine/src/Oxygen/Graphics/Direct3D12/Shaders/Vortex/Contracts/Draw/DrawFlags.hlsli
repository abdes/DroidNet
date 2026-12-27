//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_RENDERER_DRAWFLAGS_HLSLI
#define OXYGEN_D3D12_SHADERS_RENDERER_DRAWFLAGS_HLSLI

#include "Vortex/Contracts/Draw/Generated.DrawContracts.hlsli"

// Mirrors oxygen::vortex::DrawPrimitiveFlagBits.
static const uint DRAW_PRIMITIVE_DISABLE_SHADOW_RECEPTION = 1u << 2u;

// Mirror oxygen::vortex::PassMaskBit.
static const uint PASS_MASK_TRANSPARENT = 1u << 4u;
static const uint PASS_MASK_SHADOW_CASTER = 1u << 9u;

#endif  // OXYGEN_D3D12_SHADERS_RENDERER_DRAWFLAGS_HLSLI
