//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Finds which casters can be seen on which sides of the shadow maps of local lights,
// and writes a draw command for each such pair.

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/Contracts/Draw/DrawClipBox.hlsli"
#include "Vortex/Contracts/Draw/DrawFlags.hlsli"
#include "Vortex/Contracts/Draw/DrawFrameBindings.hlsli"
#include "Vortex/Contracts/Draw/MeshPosition.hlsli"
#include "Vortex/Contracts/Shadows/Generated.ShadowPassContracts.hlsli"
#include "Vortex/Stages/Occlusion/ListedRuns.hlsli"

cbuffer RootConstants : register(b2, space0)
{
    uint g_BatchIndex;
    uint g_PassConstantsIndex;
}

static const uint DRAWS_PER_GROUP = 64u;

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

// True when the local light reaches the sphere around the box of the caster.
static bool Reaches(float4 reach, float4x4 world, DrawRow caster)
{
    const float3 middle = mul(world, float4(caster.box_center, 1.0f)).xyz;
    const float radius
        = length(mul(world, float4(caster.box_extent.x, 0.0f, 0.0f, 0.0f)).xyz)
        + length(mul(world, float4(0.0f, caster.box_extent.y, 0.0f, 0.0f)).xyz)
        + length(mul(world, float4(0.0f, 0.0f, caster.box_extent.z, 0.0f)).xyz);
    const float3 apart = middle - reach.xyz;
    const float sum = radius + reach.w;
    return dot(apart, apart) <= sum * sum;
}

// One group takes one local light and 64 draws.
[shader("compute")]
[numthreads(DRAWS_PER_GROUP, 1, 1)]
void ShadowSidesFindCS(uint3 dispatch_id : SV_DispatchThreadID)
{
    ShadowSidesPassConstants pass;
    if (!TryLoadShadowSidesPassConstants(g_PassConstantsIndex, pass)) {
        return;
    }
    StructuredBuffer<ShadowSideBatch> batches
        = ResourceDescriptorHeap[pass.batches_srv];
    const ShadowSideBatch batch = batches[g_BatchIndex];
    if (dispatch_id.x >= batch.draw_count) {
        return;
    }
    const DrawFrameBindings draws = LoadDrawFrameBindings(pass.draw_frame_slot);
    StructuredBuffer<uint> list = ResourceDescriptorHeap[batch.list_srv];
    const uint draw_index = list[batch.first_in_list + dispatch_id.x];
    DrawRow caster;
    ShapeRow shape;
    if (!TryLoadDrawRow(draws.draw_rows_slot, draw_index, caster)
        || !IsWanted(caster, pass.shown_lods_srv, PASS_MASK_SHADOW_CASTER)
        || !TryLoadShapeRow(draws.shape_rows_slot, caster.shape_index, shape)) {
        return;
    }
    // The box goes where a material moves the vertices.
    const float3 offset = ResolveDrawWorldOffset(draws, draw_index);
    float4x4 world = shape.world;
    world._m03_m13_m23 += offset;
    StructuredBuffer<ShadowSideLight> lights
        = ResourceDescriptorHeap[pass.lights_srv];
    const ShadowSideLight light = lights[batch.first_light + dispatch_id.y];

    // Without a usable box there is nothing to test.
    const bool on_all_sides = caster.always_visible != 0u;
    if (!on_all_sides && !Reaches(light.reach, world, caster)) {
        return;
    }

    const uint kind = shape.has_moved != 0u ? SHADOW_CASTERS_MOVING
                                            : SHADOW_CASTERS_STILL;
    StructuredBuffer<ShadowSide> sides = ResourceDescriptorHeap[pass.sides_srv];
    RWStructuredBuffer<uint> counts = ResourceDescriptorHeap[pass.counts_uav];
    RWStructuredBuffer<ShadowSidePair> pairs
        = ResourceDescriptorHeap[pass.pairs_uav];
    RWStructuredBuffer<uint4> commands
        = ResourceDescriptorHeap[pass.commands_uav];
    for (uint i = 0u; i < light.side_count; ++i) {
        const uint side = light.first_side + i;
        if ((sides[side].casters & kind) == 0u) {
            continue;
        }
        if (!on_all_sides
            && IsOutsideClipVolume(
                ProjectDrawBox(sides[side].light_view_projection, world,
                    caster.box_center, caster.box_extent))) {
            continue;
        }
        uint found = 0u;
        InterlockedAdd(counts[batch.count_index], 1u, found);
        ShadowSidePair pair;
        pair.draw_index = draw_index;
        pair.side = side;
        const uint at = batch.first_pair + found;
        pairs[at] = pair;
        // Vertices, instances, first vertex, first instance. The vertex shader
        // finds its pair by the first instance.
        commands[at] = uint4(caster.index_count != 0u ? caster.index_count
                                                     : caster.vertex_count,
            1u, 0u, at);
    }
}
