//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Highlight mask: where the shapes are that have an outline or a silhouette.
// They are drawn with the depth prepass vertex shader and a depth test of their
// own, so the nearest one counts. Two passes write it, each some channels:
//
//   R  the style of the outline, from 1 on; 0 is none
//   G  whether that shape is seen there, or something else is in front
//   B  the style of the silhouette, where that shape is hidden; 0 elsewhere

#include "Vortex/Stages/DepthPrepass/DepthPrepass.hlsl"

struct HighlightMaskConstants
{
    uint scene_depth_srv;
    uint style;
    uint test_occlusion;
    uint _pad0;
};

[shader("pixel")]
float4 VortexHighlightMaskPS(DepthPrepassVSOutput input) : SV_Target0
{
#if defined(ALPHA_TEST)
    ApplyMaskedAlphaClip(
        EvaluateMaskedAlphaTest(input.uv, input.draw_index));
#endif

    if (!BX_IsValidSlot(g_PassConstantsIndex)) {
        return float4(0.0f, 0.0f, 0.0f, 0.0f);
    }
    StructuredBuffer<HighlightMaskConstants> constants
        = ResourceDescriptorHeap[g_PassConstantsIndex];
    const HighlightMaskConstants pc = constants[0];

    float visible = 1.0f;
    if (pc.test_occlusion != 0u && BX_IsValidSlot(pc.scene_depth_srv)) {
        Texture2D<float> scene_depth = ResourceDescriptorHeap[pc.scene_depth_srv];
        const float scene_z
            = scene_depth.Load(int3(int2(input.position.xy), 0));
        // The scene depth came from a different shader: accept a small
        // relative difference as the same surface.
        const float tolerance = 1.0e-5f + abs(scene_z) * 2.0e-3f;
        visible = reverse_z != 0u
            ? (input.position.z >= scene_z - tolerance ? 1.0f : 0.0f)
            : (input.position.z <= scene_z + tolerance ? 1.0f : 0.0f);
    }
    const float style = (float)pc.style / 255.0f;
    return float4(style, visible, visible > 0.0f ? 0.0f : style, 0.0f);
}
