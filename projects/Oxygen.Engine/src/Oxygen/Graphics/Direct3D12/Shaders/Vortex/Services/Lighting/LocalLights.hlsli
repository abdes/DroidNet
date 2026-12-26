//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_VORTEX_SERVICES_LIGHTING_LOCALLIGHTS_HLSLI
#define OXYGEN_VORTEX_SERVICES_LIGHTING_LOCALLIGHTS_HLSLI

#include "Vortex/Contracts/Lighting/ForwardLocalLightRecord.hlsli"
#include "Vortex/Contracts/Lighting/LightingHelpers.hlsli"
#include "Vortex/Services/Lighting/ClusterLookup.hlsli"
#include "Vortex/Services/Lighting/FiniteEmitter.hlsli"
#include "Vortex/Services/Shadows/ContactShadow.hlsli"
#include "Vortex/Services/Shadows/DirectionalShadowCommon.hlsli"
#include "Vortex/Shared/BRDFCommon.hlsli"

// A place on a surface, opaque or not, that receives light.
struct LightReceiver
{
    float3 world_position;
    float3 normal;
    float3 geometric_normal;
    float3 view_direction;
    bool receives_shadows;
};

// How much of the light arrives. The contact shadow walks through the depth, so
// it is only asked where the shadow map leaves light.
static float ComputeLocalLightVisibility(LightingFrameBindings lighting,
    ForwardLocalLightRecord light, LightReceiver receiver,
    float3 direction_to_light)
{
    if (!receiver.receives_shadows) {
        return 1.0f;
    }
    const float visibility = ComputeLocalShadowVisibility(
        LoadLightShadowReference(
            lighting.local_shadow_map_srv, light.selection_index),
        receiver.world_position, receiver.normal, direction_to_light);
    if (visibility <= 0.0f) {
        return 0.0f;
    }
    return visibility
        * ComputeContactShadowVisibility(light.flags, true,
            receiver.world_position, receiver.geometric_normal,
            direction_to_light);
}

// What all lights of the receiver's cell add to it, scene referred. For each
// light, the cheapest test comes first.
static float3 AccumulateLocalLights(LightingFrameBindings lighting,
    LightReceiver receiver, float2 pixel, float view_depth,
    GgxDirectContext brdf)
{
    if (!IsLightingPublicationReady(lighting) || lighting.local_count == 0u
        || !BX_IN_GLOBAL_SRV(lighting.local_records_srv)
        || !BX_IN_GLOBAL_SRV(lighting.cluster_ranges_srv)
        || !BX_IN_GLOBAL_SRV(lighting.grid_metadata_srv)) {
        return 0.0f.xxx;
    }
    StructuredBuffer<ForwardLocalLightRecord> lights
        = ResourceDescriptorHeap[lighting.local_records_srv];
    uint record_count = 0u;
    uint record_stride = 0u;
    lights.GetDimensions(record_count, record_stride);
    if (record_count < lighting.local_count) {
        return 0.0f.xxx;
    }
    const LightGridMetadata grid
        = LoadLightGridMetadata(lighting.grid_metadata_srv);
    if (any(grid.grid_size == 0u) || any(grid.content_extent_px <= 0.0f)) {
        return 0.0f.xxx;
    }
    ClusterLightIteration iteration;
    if (!TryResolveClusterLightIteration(
            GetClusterLightRange(lighting.cluster_ranges_srv,
                ComputeClusterIndex(pixel, view_depth, grid)),
            lighting.local_count, lighting.local_indices_srv, iteration)) {
        return 0.0f.xxx;
    }

    float3 sum = 0.0f.xxx;
    [loop] for (uint i = 0u; i < iteration.count; ++i) {
        const uint index = LoadClusterLightIndex(iteration, i);
        if (index >= lighting.local_count) {
            continue;
        }
        const ForwardLocalLightRecord light = lights[index];
        if (light.kind != FORWARD_LOCAL_LIGHT_POINT
            && light.kind != FORWARD_LOCAL_LIGHT_SPOT) {
            continue;
        }
        LocalEmitterInput source;
        if (!PrepareLocalEmitterInput(light, receiver.world_position, source)
            || !LocalEmitterFacesSurface(light, source, receiver.normal)) {
            continue;
        }
        const float visibility = ComputeLocalLightVisibility(
            lighting, light, receiver, source.direction_to_center);
        if (visibility <= 0.0f) {
            continue;
        }
        const GgxDirectLobes lobes = EvaluatePreparedLocalEmitterLobes(light,
            source, receiver.normal, receiver.view_direction, brdf);
        sum += (lobes.single_scattering + lobes.multiple_scattering
            + lobes.diffuse) * visibility;
    }
    return sum;
}

#endif // OXYGEN_VORTEX_SERVICES_LIGHTING_LOCALLIGHTS_HLSLI
