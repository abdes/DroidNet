//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_RENDERER_DRAWMETADATA_HLSLI
#define OXYGEN_D3D12_SHADERS_RENDERER_DRAWMETADATA_HLSLI

#include "Vortex/Contracts/Draw/Generated.DrawContracts.hlsli"

static const uint DRAW_PRIMITIVE_DISABLE_SHADOW_RECEPTION = 1u << 2u;

// Mirrors oxygen::vortex::PassMaskBit::kTransparent.
static const uint PASS_MASK_TRANSPARENT = 1u << 4u;

#endif  // OXYGEN_D3D12_SHADERS_RENDERER_DRAWMETADATA_HLSLI
