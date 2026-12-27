//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_VORTEX_CONTRACTS_DRAW_DRAWCLIPBOX_HLSLI
#define OXYGEN_VORTEX_CONTRACTS_DRAW_DRAWCLIPBOX_HLSLI

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/Contracts/Draw/DrawCullRecord.hlsli"
#include "Vortex/Contracts/Draw/DrawMetadata.hlsli"

// The box of a draw in clip space: its middle, and half of each of its sides.
struct ClipBox
{
    float4 center;
    float4 axes[3];
};

// The draw's world matrix; identity for world-space boxes.
static float4x4 LoadDrawCullWorld(uint draw_metadata_srv, uint shape_rows_srv,
    DrawCullRecord record, uint draw_index)
{
    if ((record.flags & DRAW_CULL_WORLD_SPACE_BOX) != 0u
        || shape_rows_srv == K_INVALID_BINDLESS_INDEX) {
        return float4x4(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    }
    StructuredBuffer<DrawMetadata> metadata
        = ResourceDescriptorHeap[draw_metadata_srv];
    StructuredBuffer<ShapeRow> shapes = ResourceDescriptorHeap[shape_rows_srv];
    return shapes[metadata[draw_index].shape_index].world;
}

// `extent` is half of the size of the box.
static ClipBox ProjectDrawBox(float4x4 view_projection, float4x4 world,
    float3 center, float3 extent)
{
    const float4x4 to_clip = mul(view_projection, world);
    ClipBox box;
    box.center = mul(to_clip, float4(center, 1.0f));
    box.axes[0] = mul(to_clip, float4(extent.x, 0.0f, 0.0f, 0.0f));
    box.axes[1] = mul(to_clip, float4(0.0f, extent.y, 0.0f, 0.0f));
    box.axes[2] = mul(to_clip, float4(0.0f, 0.0f, extent.z, 0.0f));
    return box;
}

static float4 BoxCorner(ClipBox box, uint corner)
{
    const float3 signs = float3((corner & 1u) != 0u ? 1.0f : -1.0f,
        (corner & 2u) != 0u ? 1.0f : -1.0f,
        (corner & 4u) != 0u ? 1.0f : -1.0f);
    return box.center + signs.x * box.axes[0] + signs.y * box.axes[1]
        + signs.z * box.axes[2];
}

// True when all corners are beyond the same clip plane.
static bool IsOutsideClipVolume(ClipBox box)
{
    static const float4 planes[6] = {
        float4(1.0f, 0.0f, 0.0f, 1.0f),
        float4(-1.0f, 0.0f, 0.0f, 1.0f),
        float4(0.0f, 1.0f, 0.0f, 1.0f),
        float4(0.0f, -1.0f, 0.0f, 1.0f),
        float4(0.0f, 0.0f, 1.0f, 0.0f),
        float4(0.0f, 0.0f, -1.0f, 1.0f),
    };
    [unroll] for (uint plane = 0u; plane < 6u; ++plane) {
        const float reach = dot(box.center, planes[plane])
            + abs(dot(box.axes[0], planes[plane]))
            + abs(dot(box.axes[1], planes[plane]))
            + abs(dot(box.axes[2], planes[plane]));
        if (reach < 0.0f) {
            return true;
        }
    }
    return false;
}

#endif // OXYGEN_VORTEX_CONTRACTS_DRAW_DRAWCLIPBOX_HLSLI
