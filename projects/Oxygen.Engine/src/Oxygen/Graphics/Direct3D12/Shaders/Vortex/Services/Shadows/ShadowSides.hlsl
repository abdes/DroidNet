//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Finds which casters can be seen on which sides of the shadow maps of lamps,
// and writes a draw command for each such pair.

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/Contracts/Draw/DrawClipBox.hlsli"
#include "Vortex/Contracts/Draw/DrawFrameBindings.hlsli"
#include "Vortex/Contracts/Shadows/Generated.ShadowPassContracts.hlsli"

cbuffer RootConstants : register(b2, space0)
{
    uint g_BatchIndex;
    uint g_PassConstantsIndex;
}

static const uint CASTERS_PER_GROUP = 64u;

// Sets the counts of all batches of the job to zero.
[shader("compute")]
[numthreads(64, 1, 1)]
void ShadowSidesResetCS(uint3 dispatch_id : SV_DispatchThreadID)
{
    ShadowSidesPassConstants pass;
    if (!TryLoadShadowSidesPassConstants(g_PassConstantsIndex, pass)
        || dispatch_id.x >= pass.count_total) {
        return;
    }
    RWStructuredBuffer<uint> counts = ResourceDescriptorHeap[pass.counts_uav];
    counts[dispatch_id.x] = 0u;
}

// True when the lamp reaches the sphere around the box of the caster.
static bool Reaches(float4 reach, float4x4 world, DrawCullRecord record)
{
    const float3 middle = mul(world, float4(record.box_center, 1.0f)).xyz;
    const float radius
        = length(mul(world, float4(record.box_extent.x, 0.0f, 0.0f, 0.0f)).xyz)
        + length(mul(world, float4(0.0f, record.box_extent.y, 0.0f, 0.0f)).xyz)
        + length(mul(world, float4(0.0f, 0.0f, record.box_extent.z, 0.0f)).xyz);
    const float3 apart = middle - reach.xyz;
    const float sum = radius + reach.w;
    return dot(apart, apart) <= sum * sum;
}

// One group takes one lamp and 64 casters.
[shader("compute")]
[numthreads(CASTERS_PER_GROUP, 1, 1)]
void ShadowSidesFindCS(uint3 dispatch_id : SV_DispatchThreadID)
{
    ShadowSidesPassConstants pass;
    if (!TryLoadShadowSidesPassConstants(g_PassConstantsIndex, pass)) {
        return;
    }
    StructuredBuffer<ShadowSideBatch> batches
        = ResourceDescriptorHeap[pass.batches_srv];
    const ShadowSideBatch batch = batches[g_BatchIndex];
    if (dispatch_id.x >= batch.caster_count) {
        return;
    }
    StructuredBuffer<ShadowSideCaster> casters
        = ResourceDescriptorHeap[pass.casters_srv];
    StructuredBuffer<ShadowSideLight> lights
        = ResourceDescriptorHeap[pass.lights_srv];
    const ShadowSideCaster caster = casters[batch.first_caster + dispatch_id.x];
    const ShadowSideLight light = lights[batch.first_light + dispatch_id.y];

    const DrawFrameBindings draws = LoadDrawFrameBindings(pass.draw_frame_slot);
    // Without its record, a caster has no box to test, and is on all sides.
    DrawCullRecord record = (DrawCullRecord)0;
    bool on_all_sides = true;
    if (draws.cull_records_slot != K_INVALID_BINDLESS_INDEX) {
        StructuredBuffer<DrawCullRecord> records
            = ResourceDescriptorHeap[draws.cull_records_slot];
        record = records[caster.draw_index];
        on_all_sides = (record.flags & DRAW_CULL_ALWAYS_VISIBLE) != 0u;
    }
    const float4x4 world = LoadDrawCullWorld(draws.draw_metadata_slot,
        draws.shape_rows_slot, record, caster.draw_index);
    if (!on_all_sides && !Reaches(light.reach, world, record)) {
        return;
    }

    StructuredBuffer<ShadowSide> sides = ResourceDescriptorHeap[pass.sides_srv];
    RWStructuredBuffer<uint> counts = ResourceDescriptorHeap[pass.counts_uav];
    RWStructuredBuffer<ShadowSidePair> pairs
        = ResourceDescriptorHeap[pass.pairs_uav];
    RWStructuredBuffer<uint4> commands
        = ResourceDescriptorHeap[pass.commands_uav];
    for (uint i = 0u; i < light.side_count; ++i) {
        const uint side = light.first_side + i;
        if (!on_all_sides
            && IsOutsideClipVolume(
                ProjectDrawBox(sides[side].light_view_projection, world,
                    record.box_center, record.box_extent))) {
            continue;
        }
        uint found = 0u;
        InterlockedAdd(counts[batch.count_index], 1u, found);
        ShadowSidePair pair;
        pair.draw_index = caster.draw_index;
        pair.side = side;
        const uint at = batch.first_pair + found;
        pairs[at] = pair;
        // Vertices, instances, first vertex, first instance. The vertex shader
        // finds its pair by the first instance.
        commands[at]
            = uint4(caster.vertex_count, caster.instance_count, 0u, at);
    }
}
