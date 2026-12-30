//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "Vortex/Contracts/Draw/DrawHelpers.hlsli"
#include "Vortex/Shared/MaskedAlphaTestView.hlsli"
#include "Vortex/Contracts/Draw/MeshPosition.hlsli"
#include "Vortex/Shared/MeshVertexView.hlsli"
#include "Vortex/Contracts/View/ViewConstants.hlsli"

// Mesh shaders read only the pass constants of the root constants.
cbuffer RootConstants : register(b2, space0)
{
    uint g_PassConstantsIndex : packoffset(c0.y);
}

struct BasePassVelocityAuxVSOutput
{
    float4 position : SV_POSITION;
    float4 base_current_clip_position : TEXCOORD0;
    float4 base_previous_clip_position : TEXCOORD1;
    float4 mv_current_clip_position : TEXCOORD2;
    float4 mv_previous_clip_position : TEXCOORD3;
    float4 uv : TEXCOORD4;
    nointerpolation uint draw_index : DRAW_INDEX;
};

static float2 ClipToNdc(float4 clip_position)
{
    const float safe_w = max(abs(clip_position.w), 1.0e-5f);
    return clip_position.xy / safe_w;
}

[shader("vertex")]
BasePassVelocityAuxVSOutput BasePassVelocityAuxVS(
    uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID,
    uint start_instance : SV_StartInstanceLocation)
{
    const uint draw_index = ResolveDrawIndex(start_instance, instance_id);
    BasePassVelocityAuxVSOutput output = (BasePassVelocityAuxVSOutput)0;
    output.draw_index = draw_index;
    output.position = float4(0.0f, 0.0f, 0.0f, 1.0f);

    const DrawFrameBindings draw_bindings = LoadResolvedDrawFrameBindings();

    MeshVertex mesh;
    if (!TryLoadMeshVertexOfView(draw_bindings, draw_index, vertex_id, mesh)) {
        return output;
    }
    const Vertex vertex = mesh.vertex;
    const ShapeRow shape = mesh.shape;
    output.uv = float4(vertex.texcoord, vertex.texcoord1);
    VelocityDrawMetadata velocity_metadata = MakeInvalidVelocityDrawMetadata();
    LoadVelocityDrawMetadata(
        draw_bindings.draw_motion_slot, draw_index, velocity_metadata);
    ViewHistoryFrameBindings view_history;
    if (!TryLoadResolvedViewHistoryFrameBindings(view_history)) {
        return output;
    }

    float4 base_current_world_position
        = mul(shape.world, float4(vertex.position, 1.0f));
    float4 base_previous_world_position
        = mul(shape.last_world, float4(vertex.position, 1.0f));
    base_current_world_position.xyz += ResolveCurrentMaterialWpoOffset(
        draw_bindings, velocity_metadata);
    base_previous_world_position.xyz += ResolvePreviousMaterialWpoOffset(
        draw_bindings, velocity_metadata);

    float4 mv_current_world_position = base_current_world_position;
    float4 mv_previous_world_position = base_previous_world_position;
    mv_current_world_position.xyz += ResolveCurrentMotionVectorWorldOffset(
        draw_bindings, velocity_metadata);
    mv_previous_world_position.xyz += ResolvePreviousMotionVectorWorldOffset(
        draw_bindings, velocity_metadata);

    output.position = ComputeMeshClipPosition(shape.world, vertex.position,
        ResolveCurrentMaterialWpoOffset(draw_bindings, velocity_metadata),
        view_matrix, projection_matrix);
    output.base_current_clip_position = output.position;
    output.base_previous_clip_position = mul(
        view_history.previous_projection_matrix,
        mul(view_history.previous_view_matrix, base_previous_world_position));
    output.mv_current_clip_position
        = mul(projection_matrix, mul(view_matrix, mv_current_world_position));
    output.mv_previous_clip_position = mul(
        view_history.previous_projection_matrix,
        mul(view_history.previous_view_matrix, mv_previous_world_position));

    if ((view_history.validity_flags & VIEW_HISTORY_FLAG_PREVIOUS_VIEW_VALID) == 0u) {
        output.base_previous_clip_position = output.base_current_clip_position;
        output.mv_previous_clip_position = output.mv_current_clip_position;
    }

    return output;
}

[shader("pixel")]
float2 BasePassVelocityAuxPS(BasePassVelocityAuxVSOutput input) : SV_Target0
{
#if defined(ALPHA_TEST)
    ClipInPicture(EvaluateMaskedAlphaTest(input.uv, input.draw_index),
        input.position);
#endif

    const float2 base_current_ndc = ClipToNdc(input.base_current_clip_position);
    const float2 base_previous_ndc = ClipToNdc(input.base_previous_clip_position);
    const float2 mv_current_ndc = ClipToNdc(input.mv_current_clip_position);
    const float2 mv_previous_ndc = ClipToNdc(input.mv_previous_clip_position);
    return (mv_current_ndc - mv_previous_ndc)
        - (base_current_ndc - base_previous_ndc);
}
