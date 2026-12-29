//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_VORTEX_CONTRACTS_DRAW_DRAWEFFECTS_HLSLI
#define OXYGEN_D3D12_SHADERS_VORTEX_CONTRACTS_DRAW_DRAWEFFECTS_HLSLI

// What lies over the material of a draw: a tint, a glow and an opacity.

#include "Vortex/Contracts/Draw/Generated.DrawContracts.hlsli"

// `kNoEffect` of EffectIndex.h.
static const uint K_NO_EFFECT = 0xffffffffu;

// The effect of a draw; the neutral one when it names none.
static EffectRow LoadDrawEffect(uint effect_rows_slot, uint effect_index)
{
    EffectRow effect;
    if (effect_index != K_NO_EFFECT
        && TryLoadEffectRow(effect_rows_slot, effect_index, effect)) {
        return effect;
    }
    effect = (EffectRow)0;
    effect.tint = float3(1.0f, 1.0f, 1.0f);
    effect.opacity = 1.0f;
    return effect;
}

// What dissolves leaves out the pixels whose threshold its opacity does not
// exceed. The pattern is the same for everything in a picture. So where the
// shell of a thing is left out, its inner parts are too.

// 64 steps, from a Bayer matrix of 8 by 8 pixels.
static float DissolveThresholdOfPicture(uint2 pixel)
{
    const uint y = pixel.y;
    const uint x = pixel.x ^ y;
    const uint rank = ((x & 1u) << 5u) | ((y & 1u) << 4u)
        | ((x & 2u) << 2u) | ((y & 2u) << 1u)
        | ((x & 4u) >> 1u) | ((y & 4u) >> 2u);
    return ((float)rank + 0.5f) / 64.0f;
}

// Nine steps, from a pattern of 3 by 3 texels. The filters of the sun and of
// spot lights take the mean of as many, so they always see each threshold once,
// and the shadow is even. `kShadowSteps` in DrawRows.h is the same number.
static float DissolveThresholdOfShadow(uint2 texel)
{
    static const uint kRanks[9] = { 0u, 7u, 3u, 5u, 2u, 8u, 6u, 4u, 1u };
    return ((float)kRanks[(texel.y % 3u) * 3u + texel.x % 3u] + 0.5f) / 9.0f;
}

#endif // OXYGEN_D3D12_SHADERS_VORTEX_CONTRACTS_DRAW_DRAWEFFECTS_HLSLI
