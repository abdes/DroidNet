//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "Vortex/Contracts/Draw/DrawHelpers.hlsli"
#include "Vortex/Shared/MaskedAlphaTestView.hlsli"
#include "Vortex/Contracts/Draw/MeshPosition.hlsli"
#include "Vortex/Shared/MeshVertex.hlsli"
#include "Vortex/Contracts/View/ViewConstants.hlsli"

// Mesh shaders read only the pass constants of the root constants.
cbuffer RootConstants : register(b2, space0)
{
    uint g_PassConstantsIndex : packoffset(c0.y);
}

struct DepthPrepassVSOutput
{
    float4 position : SV_POSITION;
    float4 uv : TEXCOORD0;
    nointerpolation uint draw_index : DRAW_INDEX;
};

[shader("vertex")]
DepthPrepassVSOutput DepthPrepassVS(uint vertex_id : SV_VertexID,
    uint instance_id : SV_InstanceID,
    uint start_instance : SV_StartInstanceLocation)
{
    const uint draw_index = ResolveDrawIndex(start_instance, instance_id);
    DepthPrepassVSOutput output = (DepthPrepassVSOutput)0;
    output.position = float4(0.0f, 0.0f, 0.0f, 1.0f);
    output.draw_index = draw_index;

    const DrawFrameBindings draw_bindings = LoadResolvedDrawFrameBindings();

    MeshVertex mesh;
    if (!TryLoadMeshVertex(draw_bindings, draw_index, vertex_id, mesh)) {
        return output;
    }
    output.uv = float4(mesh.vertex.texcoord, mesh.vertex.texcoord1);
    output.position = ComputeMeshClipPosition(mesh.shape.world,
        mesh.vertex.position,
        ResolveDrawWorldOffset(
            draw_bindings, draw_bindings.draw_motion_slot, draw_index),
        view_matrix, projection_matrix);
    return output;
}

#ifdef HAS_VELOCITY
struct DepthPrepassPSOutput
{
    float2 velocity : SV_Target0;
};

[shader("pixel")]
DepthPrepassPSOutput DepthPrepassPS(DepthPrepassVSOutput input)
{
#if defined(ALPHA_TEST)
    ApplyMaskedAlphaClip(
        EvaluateMaskedAlphaTest(input.uv, input.draw_index));
#endif

    // Prepass velocity is static; motion comes from the base-pass velocity
    // passes.
    DepthPrepassPSOutput output;
    output.velocity = float2(0.0f, 0.0f);
    return output;
}
#else
[shader("pixel")]
void DepthPrepassPS(DepthPrepassVSOutput input)
{
#if defined(ALPHA_TEST)
    ApplyMaskedAlphaClip(
        EvaluateMaskedAlphaTest(input.uv, input.draw_index));
#endif
}
#endif
