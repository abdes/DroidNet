//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_RENDERER_DEBUG_HELPERS_HLSLI
#define OXYGEN_RENDERER_DEBUG_HELPERS_HLSLI

#include "Vortex/Shared/CubemapGeometry.hlsli"

// What a debug view has to show does not exist.
static const float3 kDebugMissingColor = float3(1.0f, 0.0f, 1.0f);

// Black at 0, then green, yellow, and red from 1 on.
static float3 HeatMapColor(float t)
{
    t = saturate(t);
    const float3 colors[4] = { float3(0, 0, 0), float3(0, 1, 0), float3(1, 1, 0), float3(1, 0, 0) };
    const float segment = t * 3.0f;
    const uint index = min((uint)segment, 2u);
    return lerp(colors[index], colors[index + 1u], segment - float(index));
}

// Eight colors in turn: neighbors always differ, and none is the missing color.
static float3 DepthSliceColor(uint slice)
{
    static const float3 colors[8] = {
        float3(1, 0, 0), float3(1, 0.5f, 0), float3(1, 1, 0), float3(0, 1, 0),
        float3(0, 0.5f, 1), float3(0.5f, 0, 0), float3(0, 0.5f, 0), float3(1, 1, 0.5f)
    };
    return colors[slice % 8u];
}

// A color for each cell, light and dark in turns like a chessboard.
static float3 ClusterIndexColor(uint3 cell)
{
    const float3 base = 0.25f + 0.75f * frac(float3(cell) * float3(0.123f, 0.567f, 0.901f) + 0.5f);
    return ((cell.x + cell.y + cell.z) & 1u) != 0u ? base : base * 0.5f;
}

// The cube side that a cube sampling direction meets, with a white line every
// eighth of the side.
static float3 CubeFaceColor(float3 cube_direction)
{
    static const float3 colors[6] = {
        float3(1, 0, 0), float3(0, 1, 0), // +X, -X
        float3(0, 0, 1), float3(1, 1, 0), // +Y, -Y
        float3(0, 1, 1), float3(1, 0.5f, 0) // +Z, -Z
    };
    uint face;
    float2 uv;
    CubemapFaceUvFromDirection(cube_direction, face, uv);
    const float2 cell = frac(uv * 8.0f);
    return any(cell < 0.02f) || any(cell > 0.98f) ? 1.0f.xxx : colors[face];
}

#endif // OXYGEN_RENDERER_DEBUG_HELPERS_HLSLI
