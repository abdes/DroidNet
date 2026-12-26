//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// The depth of shadow maps: of a directional cascade, or with SHADOW_SIDES of
// all sides of the maps of lamps, each draw into the layer of its side. It has
// no camera view: every input comes from the pass constants.

#include "Vortex/Contracts/Draw/DrawFrameBindings.hlsli"
#include "Vortex/Contracts/Draw/DrawMetadata.hlsli"
#include "Vortex/Contracts/Draw/MeshPosition.hlsli"
#include "Vortex/Shared/MaskedAlphaTest.hlsli"
#include "Vortex/Contracts/Draw/Vertex.hlsli"
#include "Vortex/Contracts/Shadows/Generated.ShadowContracts.hlsli"
#include "Vortex/Contracts/Shadows/Generated.ShadowPassContracts.hlsli"

#define BX_VERTEX_TYPE Vertex
#include "Core/Bindless/BindlessHelpers.hlsl"

// Mesh shaders take their draw index from SV_StartInstanceLocation (see
// Vortex/Contracts/Draw/DrawHelpers.hlsli), or from the pair that it names;
// they read only the pass constants root constant.
cbuffer RootConstants : register(b2, space0)
{
    uint g_PassConstantsIndex : packoffset(c0.y);
}

struct ShadowDepthVSOutput
{
    float4 position : SV_POSITION;
    float4 uv : TEXCOORD0;
#if !defined(CUBE_SHADOW)
    float biased_depth : TEXCOORD1;
#endif
    nointerpolation uint draw_index : DRAW_INDEX;
#if defined(SHADOW_SIDES)
    uint layer : SV_RenderTargetArrayIndex;
#endif
};

// Where a draw goes, and how its depth is made.
struct ShadowTarget
{
    float4x4 light_view_projection;
    float4 shadow_bias_parameters;
    float4 light_direction_to_source;
    // The range is only there for a lamp.
    float4 light_position_and_inv_range;
    uint draw_index;
    uint layer;
};

// The slot of the view's draws; false when the constants or their draw routing
// are missing.
static inline bool TryLoadDrawFrameSlot(out uint draw_frame_slot)
{
#if defined(SHADOW_SIDES)
    ShadowSidesPassConstants constants;
    const bool loaded
        = TryLoadShadowSidesPassConstants(g_PassConstantsIndex, constants);
#else
    ShadowPassConstants constants;
    const bool loaded
        = TryLoadShadowPassConstants(g_PassConstantsIndex, constants);
#endif
    draw_frame_slot = constants.draw_frame_slot;
    return loaded && draw_frame_slot != K_INVALID_BINDLESS_INDEX;
}

static inline bool TryLoadShadowTarget(
    uint start_instance, out ShadowTarget target)
{
    target = (ShadowTarget)0;
#if defined(SHADOW_SIDES)
    ShadowSidesPassConstants constants;
    if (!TryLoadShadowSidesPassConstants(g_PassConstantsIndex, constants)) {
        return false;
    }
    StructuredBuffer<ShadowSidePair> pairs
        = ResourceDescriptorHeap[constants.pairs_srv];
    const ShadowSidePair pair = pairs[start_instance];
    StructuredBuffer<ShadowSide> sides
        = ResourceDescriptorHeap[constants.sides_srv];
    const ShadowSide side = sides[pair.side];
    target.light_view_projection = side.light_view_projection;
    target.shadow_bias_parameters = side.shadow_bias_parameters;
    target.light_direction_to_source = side.light_direction_to_source;
    target.light_position_and_inv_range = side.light_position_and_inv_range;
    target.draw_index = pair.draw_index;
    target.layer = side.layer;
#else
    ShadowPassConstants constants;
    if (!TryLoadShadowPassConstants(g_PassConstantsIndex, constants)) {
        return false;
    }
    target.light_view_projection = constants.light_view_projection;
    // A cascade fitted on the GPU has its matrix there.
    if (constants.cascade_records_srv != K_INVALID_BINDLESS_INDEX) {
        VortexShadowCascadeBinding cascade;
        if (!TryLoadVortexShadowCascadeBinding(
                constants.cascade_records_srv, constants.cascade_index, cascade)) {
            return false;
        }
        target.light_view_projection = cascade.light_view_projection;
    }
    target.shadow_bias_parameters = constants.shadow_bias_parameters;
    target.light_direction_to_source = constants.light_direction_to_source;
    target.draw_index = start_instance;
#endif
    return true;
}

[shader("vertex")]
ShadowDepthVSOutput VortexShadowDepthVS(uint vertex_id : SV_VertexID,
    uint instance_id : SV_InstanceID,
    uint start_instance : SV_StartInstanceLocation)
{
    ShadowDepthVSOutput output = (ShadowDepthVSOutput)0;
    output.position = float4(0.0f, 0.0f, 0.0f, 1.0f);

    uint draw_frame_slot;
    ShadowTarget target;
    if (!TryLoadDrawFrameSlot(draw_frame_slot)
        || !TryLoadShadowTarget(start_instance, target)) {
        return output;
    }
    const uint draw_index = target.draw_index;
    output.draw_index = draw_index;
#if defined(SHADOW_SIDES)
    output.layer = target.layer;
#endif
    const DrawFrameBindings draw_bindings
        = LoadDrawFrameBindings(draw_frame_slot);

    DrawMetadata metadata;
    if (!BX_LoadDrawMetadata(
            draw_bindings.draw_metadata_slot, draw_index, metadata)) {
        return output;
    }

    const uint actual_vertex_index =
        BX_ResolveVertexIndex(metadata, vertex_id);
    const Vertex vertex =
        BX_LoadVertex(metadata.vertex_buffer_index, actual_vertex_index);
    output.uv = float4(vertex.texcoord, vertex.texcoord1);

    float4x4 world_matrix;
    if (!BX_TryLoadInstanceWorldMatrix(
            draw_bindings.current_worlds_slot, draw_bindings.instance_data_slot,
            metadata, instance_id, world_matrix)) {
        return output;
    }
    const float4 world_position = ComputeMeshWorldPosition(world_matrix,
        vertex.position, ResolveDrawWorldOffset(draw_bindings, draw_index));
    output.position = mul(target.light_view_projection, world_position);
#if !defined(CUBE_SHADOW)
    float slope_bias = 0.0f;
    if (target.shadow_bias_parameters.y > 0.0f) {
        // Reuse the inverse-transpose publication consumed by the base pass.
        // Multiplying normals by world is incorrect under nonuniform scale.
        uint transform_index = 0u;
        float4x4 normal_transform;
        if (!BX_TryResolveTransformIndex(metadata,
                draw_bindings.instance_data_slot, instance_id, transform_index)
            || !BX_TryLoadMatrix(draw_bindings.normal_matrices_slot,
                transform_index, normal_transform)) {
            return output;
        }
        const float3x3 normal_matrix = (float3x3)normal_transform;
        const float3 transformed_normal = mul(normal_matrix, vertex.normal);
        const float3 world_normal = dot(transformed_normal, transformed_normal) > 1.0e-8f
            ? normalize(transformed_normal) : float3(0.0f, 1.0f, 0.0f);
        const float no_l = abs(dot(
            normalize(target.light_direction_to_source.xyz), world_normal));
        const float max_slope = target.shadow_bias_parameters.z;
        const float slope = clamp(no_l > 1.0e-4f
            ? sqrt(saturate(1.0f - no_l * no_l)) / no_l : max_slope,
            0.0f, max_slope);
        slope_bias = target.shadow_bias_parameters.y * slope;
    }
    const float depth_bias = target.shadow_bias_parameters.x
        + slope_bias;
    if (target.light_position_and_inv_range.w > 0.0f) {
        const float3 light_to_vertex =
            world_position.xyz - target.light_position_and_inv_range.xyz;
        const float axial_distance = max(
            0.0f,
            dot(light_to_vertex, normalize(target.light_direction_to_source.xyz)));
        output.biased_depth =
            1.0f - axial_distance * target.light_position_and_inv_range.w
            - depth_bias;
    } else {
        // Bias the written depth only: moving SV_Position before
        // rasterization would shift coverage, especially for perspective
        // local-light shadows near the far end of the cone.
        const float biased_z = output.position.z - depth_bias;
        output.biased_depth = biased_z / max(abs(output.position.w), 1.0e-6f);
    }
#endif
    return output;
}

[shader("pixel")]
void VortexShadowDepthMaskedPS(ShadowDepthVSOutput input
#if !defined(CUBE_SHADOW)
    , out float out_depth : SV_Depth
#endif
)
{
#if defined(ALPHA_TEST)
    // The casters, like the vertex shader's, come from the view's draws.
    uint draw_frame_slot;
    if (!TryLoadDrawFrameSlot(draw_frame_slot)) {
        discard;
    }
    const DrawFrameBindings draw_bindings
        = LoadDrawFrameBindings(draw_frame_slot);
    ApplyMaskedAlphaClip(EvaluateMaskedAlphaTestFromSlots(input.uv,
        draw_bindings.draw_metadata_slot,
        draw_bindings.material_shading_constants_slot, input.draw_index));
#endif
#if !defined(CUBE_SHADOW)
    out_depth = saturate(input.biased_depth);
#endif
}
