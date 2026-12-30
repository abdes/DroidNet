//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Highlight composite: draws the outlines and the silhouettes of the highlight
// mask over the view output. An outline is a band around a shape, anti-aliased by
// distance, and dimmed where the shape is hidden. A silhouette fills a shape
// where it is hidden, and lets what hides it shine through.

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/Shared/FullscreenTriangle.hlsli"

cbuffer RootConstants : register(b2, space0)
{
    uint g_DrawIndex;
    uint g_PassConstantsIndex;
}

struct HighlightCompositeConstants
{
    uint mask_srv;
    uint styles_srv;
    // In whole pixels: how far the widest band goes.
    uint reach;
    uint pad0;
};

struct HighlightStyle
{
    float4 color;
    // Of the band, in pixels.
    float radius;
    // How much of the color is seen where the shape is hidden.
    float hidden_alpha;
    float2 pad0;
};

static const int kMaxReach = 3;

static uint StyleIn(float channel)
{
    return (uint)round(channel * 255.0f);
}

[shader("vertex")]
VortexFullscreenTriangleOutput VortexHighlightCompositeVS(
    uint vertex_id : SV_VertexID)
{
    return GenerateVortexFullscreenTriangle(vertex_id);
}

[shader("pixel")]
float4 VortexHighlightCompositePS(VortexFullscreenTriangleOutput input)
    : SV_Target0
{
    if (g_PassConstantsIndex == K_INVALID_BINDLESS_INDEX) {
        discard;
    }
    StructuredBuffer<HighlightCompositeConstants> constants
        = ResourceDescriptorHeap[g_PassConstantsIndex];
    const HighlightCompositeConstants pc = constants[0];
    Texture2D<float4> mask = ResourceDescriptorHeap[pc.mask_srv];
    StructuredBuffer<HighlightStyle> styles
        = ResourceDescriptorHeap[pc.styles_srv];

    const int2 pixel = int2(input.position.xy);
    const float4 here = mask.Load(int3(pixel, 0));

    // The band is outside the shape, and takes the style of the nearest one.
    if (here.r <= 0.0f) {
        const int reach = min(kMaxReach, (int)pc.reach);
        float nearest = 1.0e9f;
        uint style = 0u;
        float visible = 0.0f;
        for (int dy = -reach; dy <= reach; ++dy) {
            for (int dx = -reach; dx <= reach; ++dx) {
                // Out-of-range loads return zero: the band stops at the edges.
                const float2 m = mask.Load(int3(pixel + int2(dx, dy), 0)).rg;
                const uint found = StyleIn(m.r);
                if (found == 0u) {
                    continue;
                }
                const float away = length(float2(dx, dy));
                if (away < nearest) {
                    nearest = away;
                    // A pixel of the same shape a little farther away can be
                    // the one that is seen.
                    visible = found == style ? max(visible, m.g) : m.g;
                    style = found;
                } else if (found == style) {
                    visible = max(visible, m.g);
                }
            }
        }
        if (style != 0u) {
            const HighlightStyle band = styles[style - 1u];
            const float coverage = saturate(band.radius + 0.5f - nearest);
            if (coverage > 0.0f) {
                float4 color = band.color;
                color.a *= coverage * (visible > 0.5f ? 1.0f : band.hidden_alpha);
                return color;
            }
        }
    }

    const uint silhouette = StyleIn(here.b);
    if (silhouette == 0u) {
        discard;
    }
    const HighlightStyle shape = styles[silhouette - 1u];
    return float4(shape.color.rgb, shape.color.a * shape.hidden_alpha);
}
