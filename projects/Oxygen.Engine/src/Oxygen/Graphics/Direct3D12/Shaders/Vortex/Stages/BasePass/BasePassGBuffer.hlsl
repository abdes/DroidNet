//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "Vortex/Contracts/Draw/DrawHelpers.hlsli"
#include "Vortex/Contracts/Draw/DrawMetadata.hlsli"
#include "Vortex/Contracts/Draw/Vertex.hlsli"
#include "Vortex/Contracts/View/ViewConstants.hlsli"
#include "Vortex/Contracts/Draw/MeshPosition.hlsli"

#include "Vortex/Materials/MaterialTemplateAdapter.hlsli"

#define BX_VERTEX_TYPE Vertex
#include "Core/Bindless/BindlessHelpers.hlsl"
#include "Vortex/Services/Diagnostics/GpuDebugView.hlsli"

// Mesh shaders take their draw index from SV_StartInstanceLocation (see
// Vortex/Contracts/Draw/DrawHelpers.hlsli); they read only the pass constants
// root constant.
cbuffer RootConstants : register(b2, space0)
{
    uint g_PassConstantsIndex : packoffset(c0.y);
}

struct BasePassGBufferVSOutput
{
    float4 position : SV_POSITION;
    float4 current_clip_position : TEXCOORD2;
    float4 previous_clip_position : TEXCOORD3;
    float3 color : COLOR;
    float4 uv : TEXCOORD0;
    float3 world_pos : TEXCOORD1;
    float3 world_normal : NORMAL;
    float3 world_tangent : TANGENT;
    float3 world_bitangent : BINORMAL;
    nointerpolation uint draw_index : DRAW_INDEX;
};

[shader("vertex")]
BasePassGBufferVSOutput BasePassGBufferVS(
    uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID,
    uint draw_index : SV_StartInstanceLocation)
{
    BasePassGBufferVSOutput output = (BasePassGBufferVSOutput)0;
    output.draw_index = draw_index;
    output.position = float4(0.0f, 0.0f, 0.0f, 1.0f);
    output.world_normal = float3(0.0f, 0.0f, 1.0f);
    output.world_tangent = float3(1.0f, 0.0f, 0.0f);
    output.world_bitangent = float3(0.0f, 1.0f, 0.0f);
    output.color = float3(1.0f, 1.0f, 1.0f);

    const DrawFrameBindings draw_bindings = LoadResolvedDrawFrameBindings();

    DrawMetadata metadata;
    if (!BX_LoadDrawMetadata(
            draw_bindings.draw_metadata_slot, draw_index, metadata)) {
        ReportGpuDebugInvalidBindless(draw_bindings.draw_metadata_slot);
        return output;
    }

    const uint actual_vertex_index
        = BX_ResolveVertexIndex(metadata, vertex_id);
    const Vertex vertex
        = BX_LoadVertex(metadata.vertex_buffer_index, actual_vertex_index);

    float4x4 world_matrix;
    if (!BX_TryLoadInstanceWorldMatrix(
            draw_bindings.current_worlds_slot, draw_bindings.instance_data_slot,
            metadata, instance_id, world_matrix)) {
        ReportGpuDebugInvalidBindless(draw_bindings.current_worlds_slot);
        return output;
    }
    float4x4 previous_world_matrix;
    if (!BX_TryLoadInstanceWorldMatrix(
            draw_bindings.previous_worlds_slot, draw_bindings.instance_data_slot,
            metadata, instance_id, previous_world_matrix)) {
        ReportGpuDebugInvalidBindless(draw_bindings.previous_worlds_slot);
        return output;
    }
    uint transform_index = 0u;
    float4x4 normal_transform;
    if (!BX_TryResolveTransformIndex(
            metadata, draw_bindings.instance_data_slot, instance_id,
            transform_index)
        || !BX_TryLoadMatrix(draw_bindings.normal_matrices_slot,
            transform_index, normal_transform)) {
        ReportGpuDebugInvalidBindless(draw_bindings.normal_matrices_slot);
        return output;
    }
    VelocityDrawMetadata velocity_metadata = MakeInvalidVelocityDrawMetadata();
    LoadVelocityDrawMetadata(
        draw_bindings.velocity_draw_metadata_slot, draw_index, velocity_metadata);
    ViewHistoryFrameBindings view_history;
    if (!TryLoadResolvedViewHistoryFrameBindings(view_history)) {
        return output;
    }

    const float3x3 normal_matrix = (float3x3)normal_transform;

    const float3x3 world_basis = (float3x3)world_matrix;
    const float3 current_material_wpo_offset
        = ResolveCurrentMaterialWpoOffset(draw_bindings, velocity_metadata);
    const float3 previous_material_wpo_offset
        = ResolvePreviousMaterialWpoOffset(draw_bindings, velocity_metadata);
    float4 world_position
        = mul(world_matrix, float4(vertex.position, 1.0f));
    world_position.xyz += current_material_wpo_offset;
    float4 previous_world_position
        = mul(previous_world_matrix, float4(vertex.position, 1.0f));
    previous_world_position.xyz += previous_material_wpo_offset;
    float4 previous_view_position
        = mul(view_history.previous_view_matrix, previous_world_position);

    float3 world_normal = SafeNormalize(mul(normal_matrix, vertex.normal));
    if (dot(world_normal, world_normal) < 0.5f) {
        world_normal = float3(0.0f, 0.0f, 1.0f);
    }

    float3 world_tangent = mul(world_basis, vertex.tangent);
    world_tangent -= world_normal * dot(world_normal, world_tangent);
    if (dot(world_tangent, world_tangent) <= 1e-6f) {
        const float3 axis = abs(world_normal.z) > 0.9f
            ? float3(1.0f, 0.0f, 0.0f)
            : float3(0.0f, 0.0f, 1.0f);
        world_tangent = cross(world_normal, axis);
    }
    world_tangent = SafeNormalize(world_tangent);

    // space::texture: B = cross(N, T) * sign(dot(cross(N, T), B_vertex)); a
    // vertex without a usable bitangent takes the unmirrored B = -cross(N, T).
    const float3 bitangent_from_cross = cross(world_normal, world_tangent);
    const float3 transformed_bitangent = mul(world_basis, vertex.bitangent);
    const float handedness = dot(bitangent_from_cross, transformed_bitangent) > 0.0f
        ? 1.0f : -1.0f;
    const float3 world_bitangent
        = SafeNormalize(bitangent_from_cross * handedness);

    output.position = ComputeMeshClipPosition(world_matrix, vertex.position,
        current_material_wpo_offset, view_matrix, projection_matrix);
    output.current_clip_position = output.position;
    output.previous_clip_position = mul(
        view_history.previous_projection_matrix, previous_view_position);
    if ((view_history.validity_flags & VIEW_HISTORY_FLAG_PREVIOUS_VIEW_VALID) == 0u) {
        output.previous_clip_position = output.current_clip_position;
    }
    output.color = vertex.color.rgb;
    output.uv = float4(vertex.texcoord, vertex.texcoord1);
    output.world_pos = world_position.xyz;
    output.world_normal = world_normal;
    output.world_tangent = world_tangent;
    output.world_bitangent = world_bitangent;
    return output;
}

[shader("pixel")]
#if defined(OXYGEN_DEPTH_COMPLETE)
[earlydepthstencil]
#endif
GBufferOutput BasePassGBufferPS(
    BasePassGBufferVSOutput input, bool is_front_face : SV_IsFrontFace)
{
    BasePassMaterialTemplateInput material_input;
    material_input.world_pos = input.world_pos;
    material_input.world_normal = input.world_normal;
    material_input.world_tangent = input.world_tangent;
    material_input.world_bitangent = input.world_bitangent;
    material_input.uvs = input.uv;
    material_input.draw_index = input.draw_index;
    material_input.is_front_face = is_front_face ? 1u : 0u;
    GBufferOutput output = EvaluateBasePassMaterialOutput(material_input);
#if defined(HAS_VELOCITY)
    const float current_w = max(abs(input.current_clip_position.w), 1.0e-5f);
    const float previous_w = max(abs(input.previous_clip_position.w), 1.0e-5f);
    const float2 current_ndc = input.current_clip_position.xy / current_w;
    const float2 previous_ndc = input.previous_clip_position.xy / previous_w;
    output.velocity = current_ndc - previous_ndc;
#endif
    return output;
}

// Read-only-depth validation replay; no GBuffer packing or velocity work.
[shader("pixel")]
[earlydepthstencil]
void BasePassValidateRadiancePS(
    BasePassGBufferVSOutput input, bool is_front_face : SV_IsFrontFace)
{
    const BasePassMaterial material
        = LoadClippedBasePassMaterial(input.uv, input.draw_index);
    const MaterialSurface surface = EvaluateBasePassSurface(material,
        input.world_pos, input.world_normal, input.world_tangent,
        input.world_bitangent, input.uv, is_front_face);
    const float3 radiance
        = ResolveSelfLitRadiance(surface, ResolveVortexShadingModel(material));
    CheckHdrStoreRange(
        float4(radiance, 1.0f), 1u, GetExposureStatusUav(), 0u, 1.0f);
}
