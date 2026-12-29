//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Contact-shadow caster depth: camera-space depth of the shadow casters.
//
// The pass records before the camera's view constants are final, so it reads
// only its inputs record: the camera matrices current at record time and the
// view's draw publication.

#include "Vortex/Contracts/Draw/DrawFrameBindings.hlsli"
#include "Vortex/Contracts/Draw/VelocityPublications.hlsli"
#include "Vortex/Shared/MaskedAlphaTest.hlsli"
#include "Vortex/Contracts/Draw/MeshPosition.hlsli"
#include "Vortex/Contracts/Shadows/Generated.ShadowPassContracts.hlsli"
#include "Vortex/Shared/MeshVertex.hlsli"

// Mesh shaders take their draw index from SV_StartInstanceLocation (see
// Vortex/Shared/MeshVertex.hlsli); they read only the pass constants
// root constant.
cbuffer RootConstants : register(b2, space0)
{
    uint g_PassConstantsIndex : packoffset(c0.y);
}

// Mirrors ContactShadowCasterDepthPassConstants in
// ContactShadowCasterDepthPass.cpp.
struct ContactShadowCasterDepthVSOutput
{
    float4 position : SV_POSITION;
    float4 uv : TEXCOORD0;
    nointerpolation uint draw_index : DRAW_INDEX;
};

static inline bool TryLoadPassConstants(
    out ContactShadowCasterDepthPassConstants constants)
{
    return TryLoadContactShadowCasterDepthPassConstants(
               g_PassConstantsIndex, constants)
        && constants.draw_frame_slot != K_INVALID_BINDLESS_INDEX;
}

[shader("vertex")]
ContactShadowCasterDepthVSOutput VortexContactShadowCasterDepthVS(
    uint vertex_id : SV_VertexID,
    uint instance_id : SV_InstanceID,
    uint start_instance : SV_StartInstanceLocation)
{
    const uint draw_index = ResolveDrawIndex(start_instance, instance_id);
    ContactShadowCasterDepthVSOutput output
        = (ContactShadowCasterDepthVSOutput)0;
    output.position = float4(0.0f, 0.0f, 0.0f, 1.0f);
    output.draw_index = draw_index;

    ContactShadowCasterDepthPassConstants pass_constants;
    if (!TryLoadPassConstants(pass_constants)) {
        return output;
    }
    const DrawFrameBindings draw_bindings
        = LoadDrawFrameBindings(pass_constants.draw_frame_slot);

    MeshVertex mesh;
    if (!TryLoadMeshVertex(draw_bindings, draw_index, vertex_id, mesh)) {
        return output;
    }
    output.uv = float4(mesh.vertex.texcoord, mesh.vertex.texcoord1);
    output.position = ComputeMeshClipPosition(mesh.shape.world,
        mesh.vertex.position, ResolveDrawWorldOffset(draw_bindings, draw_index),
        pass_constants.view_matrix, pass_constants.projection_matrix);
    return output;
}

[shader("pixel")]
void VortexContactShadowCasterDepthPS(ContactShadowCasterDepthVSOutput input)
{
#if defined(ALPHA_TEST)
    ContactShadowCasterDepthPassConstants pass_constants;
    if (!TryLoadPassConstants(pass_constants)) {
        return;
    }
    const DrawFrameBindings draw_bindings
        = LoadDrawFrameBindings(pass_constants.draw_frame_slot);
    ClipInPicture(EvaluateMaskedAlphaTestForDraw(
        input.uv, draw_bindings, input.draw_index), input.position);
#endif
}
