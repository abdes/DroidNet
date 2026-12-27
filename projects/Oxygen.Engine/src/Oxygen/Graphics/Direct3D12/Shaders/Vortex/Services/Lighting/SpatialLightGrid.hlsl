//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/Contracts/Lighting/LightingFrameBindings.hlsli"
#include "Vortex/Contracts/Lighting/ForwardLocalLightRecord.hlsli"
#include "Vortex/Contracts/Lighting/LightGridData.hlsli"

cbuffer RootConstants : register(b2, space0)
{
    uint g_DrawIndex;
    uint g_PassConstantsIndex;
}

float SliceDepth(uint slice, LightGridMetadata grid)
{
    float fraction = (float)slice / (float)grid.grid_size.z;
    if (grid.projection_kind == LIGHT_GRID_PERSPECTIVE)
        fraction = (exp2((float)slice / grid.grid_z_params.z) - 1.0f)
            / grid.grid_z_params.y;
    return lerp(grid.near_depth_m, grid.far_depth_m, saturate(fraction));
}

struct Box
{
    float3 lower;
    float3 upper;
};

// The box around the cells from `first` up to, and without, `end`, seen from
// the camera. False when a corner is not a number.
bool TryMakeBox(uint3 first, uint3 end, LightGridMetadata grid,
    LightGridPassConstants pass, out Box box)
{
    const float2 first_pixel = float2(first.xy << grid.pixel_size_shift);
    const float2 end_pixel = min(
        float2(end.xy << grid.pixel_size_shift), grid.content_extent_px);
    const float2 to_ndc = float2(2.0f, -2.0f) / grid.content_extent_px;
    const float2 ndc_first = first_pixel * to_ndc + float2(-1.0f, 1.0f);
    const float2 ndc_end = end_pixel * to_ndc + float2(-1.0f, 1.0f);
    box.lower = 3.402823466e+38f.xxx;
    box.upper = -box.lower;
    [unroll] for (uint corner = 0u; corner < 8u; ++corner) {
        const float view_z
            = -SliceDepth((corner & 4u) != 0u ? end.z : first.z, grid);
        const float clip_z
            = (pass.depth_projection.x * view_z + pass.depth_projection.y)
            / (pass.depth_projection.z * view_z + pass.depth_projection.w);
        float4 position = mul(pass.inverse_projection, float4(
            (corner & 1u) != 0u ? ndc_end.x : ndc_first.x,
            (corner & 2u) != 0u ? ndc_end.y : ndc_first.y, clip_z, 1.0f));
        position.xyz /= position.w;
        if (!all(isfinite(position.xyz))) {
            return false;
        }
        box.lower = min(box.lower, position.xyz);
        box.upper = max(box.upper, position.xyz);
    }
    return true;
}

bool Touches(float4 sphere, Box box)
{
    const float3 delta
        = sphere.xyz - clamp(sphere.xyz, box.lower, box.upper);
    return sphere.w >= 0.0f && dot(delta, delta) <= sphere.w * sphere.w;
}

// The range of a light around its middle, seen from the camera, and made larger
// by the error of the computation. A light that lights nothing has a radius of
// -1, which touches nothing.
float4 MakeLightSphere(ForwardLocalLightRecord light, float4x4 view)
{
    if (light.range_m <= 0.0f || !any(light.intensity_rgb_cd > 0.0f)) {
        return float4(0.0f, 0.0f, 0.0f, -1.0f);
    }
    const float3 center = mul(view, float4(light.position_ws, 1.0f)).xyz;
    // The row-sum bound on A*A^T covers non-rigid view transforms as well.
    const float3 a = view[0].xyz;
    const float3 b = view[1].xyz;
    const float3 c = view[2].xyz;
    const float scale2 = max(dot(a, a) + abs(dot(a, b)) + abs(dot(a, c)),
        max(dot(b, b) + abs(dot(a, b)) + abs(dot(b, c)),
            dot(c, c) + abs(dot(a, c)) + abs(dot(b, c))));
    const float radius = light.range_m * sqrt(max(scale2, 0.0f));
    const float magnitude = max(max(1.0f, radius),
        max(abs(center.x), max(abs(center.y), abs(center.z))));
    return float4(center, radius + 1.0e-4f * magnitude);
}

// Starts the status of the view, and writes the sphere of each light that
// shines, at its place in the list of them.
[shader("compute")]
[numthreads(64, 1, 1)]
void LightBoundsCS(uint3 dispatch_id : SV_DispatchThreadID)
{
    StructuredBuffer<LightGridPassConstants> passes
        = ResourceDescriptorHeap[g_PassConstantsIndex];
    const LightGridPassConstants pass = passes[0];
    const LightingFrameBindings lighting
        = LoadLightingFrameBindings(pass.lighting_bindings_srv);
    const uint place = dispatch_id.x;
    if (place == 0u) {
        RWStructuredBuffer<LightGridBuildStatus> status
            = ResourceDescriptorHeap[pass.status_uav];
        LightGridBuildStatus initial = (LightGridBuildStatus)0;
        // A block that cannot be built raises it to failed.
        initial.state = LIGHT_GRID_BUILD_VALID;
        initial.view_generation = lighting.view_generation;
        status[0] = initial;
    }
    if (place >= lighting.local_count) {
        return;
    }
    StructuredBuffer<ForwardLocalLightRecord> lights
        = ResourceDescriptorHeap[lighting.local_records_srv];
    StructuredBuffer<uint> active_lights
        = ResourceDescriptorHeap[lighting.active_lights_srv];
    RWStructuredBuffer<float4> spheres
        = ResourceDescriptorHeap[pass.spheres_uav];
    spheres[place]
        = MakeLightSphere(lights[active_lights[place]], pass.view_matrix);
}

// One group fills a block of 4 x 4 x 4 cells, one thread for each cell.
static const uint BLOCK_SIDE = 4u;
static const uint BLOCK_CELLS = BLOCK_SIDE * BLOCK_SIDE * BLOCK_SIDE;
// The masks have room for this many lights. More are done in lots.
static const uint LOT_LIGHTS = 65536u;
static const uint LOT_WORDS = LOT_LIGHTS / 32u;
static const uint NO_ROOM = 0xffffffffu;

groupshared uint g_BlockLights[LOT_WORDS]; // one bit for each light of the lot
groupshared uint g_UsedWords[LOT_WORDS / 32u]; // one bit for each word above
groupshared uint g_BlockLightCount; // of all lots
groupshared uint g_BlockIsShared; // a cell uses the list of the block
groupshared uint g_ListCounts[BLOCK_CELLS]; // entries of the cell's own list
groupshared uint g_FirstEntry; // of the lists of the block, or NO_ROOM

// Sets the bits of the lights of a lot that touch the block. Returns how many
// this thread has found.
uint FindBlockLights(RWStructuredBuffer<float4> spheres, uint first_light,
    uint light_count, Box block, bool block_is_valid, uint thread)
{
    // The bits of the lot before are not needed any more.
    GroupMemoryBarrierWithGroupSync();
    const uint word_count = (light_count + 31u) / 32u;
    for (uint word = thread; word < word_count; word += BLOCK_CELLS) {
        g_BlockLights[word] = 0u;
    }
    if (thread < LOT_WORDS / 32u) {
        g_UsedWords[thread] = 0u;
    }
    GroupMemoryBarrierWithGroupSync();
    uint found = 0u;
    if (block_is_valid) {
        for (uint light = thread; light < light_count; light += BLOCK_CELLS) {
            if (Touches(spheres[first_light + light], block)) {
                InterlockedOr(g_BlockLights[light / 32u], 1u << (light % 32u));
                InterlockedOr(
                    g_UsedWords[light / 1024u], 1u << ((light / 32u) % 32u));
                ++found;
            }
        }
    }
    GroupMemoryBarrierWithGroupSync();
    return found;
}

// Goes over the lights of the block in their order, counts those that touch the
// cell, or all of them, and writes them from `entry` on when asked to.
uint VisitBlockLights(LightGridPassConstants pass,
    LightingFrameBindings lighting, RWStructuredBuffer<float4> spheres,
    uint first_light, uint light_count,
    Box cell, bool all_lights, bool writes, uint entry)
{
    uint count = 0u;
    const uint used_count = (light_count + 1023u) / 1024u;
    for (uint used = 0u; used < used_count; ++used) {
        for (uint words = g_UsedWords[used]; words != 0u; words &= words - 1u) {
            const uint word = used * 32u + firstbitlow(words);
            for (uint bits = g_BlockLights[word]; bits != 0u;
                 bits &= bits - 1u) {
                const uint place
                    = first_light + word * 32u + firstbitlow(bits);
                if (!all_lights && !Touches(spheres[place], cell)) {
                    continue;
                }
                if (writes) {
                    RWStructuredBuffer<uint> indices
                        = ResourceDescriptorHeap[pass.indices_uav];
                    StructuredBuffer<uint> active_lights
                        = ResourceDescriptorHeap[lighting.active_lights_srv];
                    indices[entry + count] = active_lights[place];
                }
                ++count;
            }
        }
    }
    return count;
}

// Takes the memory for the lists of one block, all or nothing.
uint TakeEntries(RWStructuredBuffer<LightGridBuildStatus> status,
    uint entry_count, uint capacity)
{
    if (entry_count == 0u) {
        return 0u;
    }
    // Pages, and not entries, so that the counter does not run over.
    uint first_page = 0u;
    InterlockedAdd(status[0].required_page_count,
        (entry_count + LIGHT_GRID_PAGE_ENTRIES - 1u) / LIGHT_GRID_PAGE_ENTRIES,
        first_page);
    if (first_page > capacity / LIGHT_GRID_PAGE_ENTRIES
        || entry_count > capacity - first_page * LIGHT_GRID_PAGE_ENTRIES) {
        return NO_ROOM;
    }
    InterlockedAdd(status[0].written_index_count, entry_count);
    return first_page * LIGHT_GRID_PAGE_ENTRIES;
}

// Writes the lists of the cells of one block.
[shader("compute")]
[numthreads(BLOCK_SIDE, BLOCK_SIDE, BLOCK_SIDE)]
void LightBlocksCS(uint3 block_id : SV_GroupID, uint3 cell : SV_DispatchThreadID,
    uint thread : SV_GroupIndex)
{
    StructuredBuffer<LightGridPassConstants> passes
        = ResourceDescriptorHeap[g_PassConstantsIndex];
    const LightGridPassConstants pass = passes[0];
    const LightingFrameBindings lighting
        = LoadLightingFrameBindings(pass.lighting_bindings_srv);
    StructuredBuffer<LightGridMetadata> metadata
        = ResourceDescriptorHeap[lighting.grid_metadata_srv];
    const LightGridMetadata grid = metadata[0];
    RWStructuredBuffer<float4> spheres
        = ResourceDescriptorHeap[pass.spheres_uav];
    RWStructuredBuffer<LightGridBuildStatus> status
        = ResourceDescriptorHeap[pass.status_uav];

    const uint3 first_cell = block_id * BLOCK_SIDE;
    Box block_box;
    const bool block_is_valid = TryMakeBox(first_cell,
        min(first_cell + BLOCK_SIDE, grid.grid_size), grid, pass, block_box);
    // Blocks at the edge of the picture have fewer cells.
    const bool has_cell = all(cell < grid.grid_size);
    Box cell_box = block_box;
    bool cell_is_valid = false;
    if (has_cell) {
        cell_is_valid = TryMakeBox(cell, cell + 1u, grid, pass, cell_box);
        if (!block_is_valid || !cell_is_valid) {
            InterlockedMax(status[0].state, LIGHT_GRID_BUILD_FAILED);
            InterlockedOr(status[0].reason, LIGHT_GRID_REASON_INVALID_BOUNDS);
        }
    }

    if (thread == 0u) {
        g_BlockLightCount = 0u;
        g_BlockIsShared = 0u;
    }
    GroupMemoryBarrierWithGroupSync();
    uint count = 0u;
    uint first = 0u;
    for (first = 0u; first < lighting.local_count; first += LOT_LIGHTS) {
        const uint lot = min(LOT_LIGHTS, lighting.local_count - first);
        const uint found = FindBlockLights(
            spheres, first, lot, block_box, block_is_valid, thread);
        InterlockedAdd(g_BlockLightCount, found);
        if (cell_is_valid) {
            count += VisitBlockLights(
                pass, lighting, spheres, first, lot, cell_box, false, false, 0u);
        }
    }
    GroupMemoryBarrierWithGroupSync();

    // Cells that have all lights of the block use one list together.
    const bool shares = count != 0u && count == g_BlockLightCount;
    if (shares) {
        InterlockedOr(g_BlockIsShared, 1u);
    }
    g_ListCounts[thread] = shares ? 0u : count;
    GroupMemoryBarrierWithGroupSync();
    uint entry = g_BlockIsShared != 0u ? g_BlockLightCount : 0u;
    for (uint before = 0u; before < thread; ++before) {
        entry += g_ListCounts[before];
    }
    if (thread == BLOCK_CELLS - 1u) {
        g_FirstEntry = TakeEntries(
            status, entry + g_ListCounts[thread], lighting.index_capacity);
    }
    GroupMemoryBarrierWithGroupSync();

    const bool has_room = g_FirstEntry != NO_ROOM;
    entry = shares ? g_FirstEntry : g_FirstEntry + entry;
    if (has_cell) {
        ClusterLightRange range = (ClusterLightRange)0;
        if (count != 0u && has_room) {
            range.offset = entry;
            range.count = count;
        } else if (count != 0u) {
            range.offset = COMPLETE_LIGHT_LIST_OFFSET;
            range.count = lighting.local_count;
            InterlockedAdd(status[0].fallback_cell_count, 1u);
            if (status[0].state != LIGHT_GRID_BUILD_FAILED) {
                InterlockedOr(status[0].reason, LIGHT_GRID_REASON_CAPACITY);
            }
        }
        RWStructuredBuffer<ClusterLightRange> ranges
            = ResourceDescriptorHeap[pass.ranges_uav];
        ranges[cell.x + grid.grid_size.x * (cell.y + grid.grid_size.y * cell.z)]
            = range;
    }

    const bool writes_block = thread == 0u && g_BlockIsShared != 0u && has_room;
    const bool writes_cell = count != 0u && !shares && has_room;
    uint block_entry = g_FirstEntry;
    for (first = 0u; first < lighting.local_count; first += LOT_LIGHTS) {
        const uint lot = min(LOT_LIGHTS, lighting.local_count - first);
        // With one lot, its bits are still there.
        if (lighting.local_count > LOT_LIGHTS) {
            FindBlockLights(
                spheres, first, lot, block_box, block_is_valid, thread);
        }
        if (writes_block) {
            block_entry += VisitBlockLights(pass, lighting, spheres, first,
                lot, cell_box, true, true, block_entry);
        }
        if (writes_cell) {
            entry += VisitBlockLights(
                pass, lighting, spheres, first, lot, cell_box, false, true, entry);
        }
    }
}
