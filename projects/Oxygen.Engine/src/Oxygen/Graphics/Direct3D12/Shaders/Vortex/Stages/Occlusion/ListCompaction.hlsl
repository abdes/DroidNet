//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Order-preserving stream compaction of indirect draws.
//
// The draws come in runs that share one pipeline each. Three dispatches keep
// those whose visibility bits match the predicate, in their order:
//
// 1. Scan: one group of 256 draws scans its keep flags and writes each draw's
//    group-local exclusive prefix and the group total.
// 2. Groups: one group turns the group totals into exclusive group prefixes.
// 3. Scatter: each kept draw writes its command at its run's first command
//    plus its rank within the run; the last draw of a run writes the count of
//    the run to the separate count buffer.
//
// No step depends on scheduling order, so the lists are deterministic.

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/Contracts/Draw/DrawVisibility.hlsli"
#include "Vortex/Contracts/Draw/Generated.DrawContracts.hlsli"
#include "Vortex/Stages/Occlusion/Generated.OcclusionContracts.hlsli"
#include "Vortex/Stages/Occlusion/ListedRuns.hlsli"

cbuffer RootConstants : register(b2, space0)
{
    uint g_DrawIndex;
    uint g_PassConstantsIndex;
}

static const uint LIST_COMPACTION_GROUP_SIZE = 256u;
// D3D12_DRAW_ARGUMENTS.
static const uint INDIRECT_DRAW_COMMAND_UINTS = 4u;

groupshared uint gs_scan[2][LIST_COMPACTION_GROUP_SIZE];

ListCompactionPassConstants LoadPassConstants()
{
    ListCompactionPassConstants constants;
    TryLoadListCompactionPassConstants(g_PassConstantsIndex, constants);
    return constants;
}

// Inclusive Hillis-Steele scan of one value per thread across the group.
uint GroupInclusiveScan(uint value, uint thread_index)
{
    uint source = 0u;
    gs_scan[source][thread_index] = value;
    GroupMemoryBarrierWithGroupSync();
    [unroll]
    for (uint offset = 1u; offset < LIST_COMPACTION_GROUP_SIZE; offset <<= 1u)
    {
        uint sum = gs_scan[source][thread_index];
        if (thread_index >= offset)
        {
            sum += gs_scan[source][thread_index - offset];
        }
        gs_scan[1u - source][thread_index] = sum;
        source = 1u - source;
        GroupMemoryBarrierWithGroupSync();
    }
    return gs_scan[source][thread_index];
}

bool KeepsDraw(ListCompactionPassConstants c, uint draw_index)
{
    if (c.predicate_mask == 0u)
    {
        return true;
    }
    StructuredBuffer<uint> visibility = ResourceDescriptorHeap[c.visibility_srv];
    return (visibility[draw_index] & c.predicate_mask) != 0u;
}

[shader("compute")]
[numthreads(LIST_COMPACTION_GROUP_SIZE, 1, 1)]
void VortexListCompactionScanCS(
    uint3 dispatch_id : SV_DispatchThreadID,
    uint3 group_id : SV_GroupID,
    uint3 thread_id : SV_GroupThreadID)
{
    const ListCompactionPassConstants c = LoadPassConstants();
    const uint index = dispatch_id.x;
    uint keep = 0u;
    if (index < c.draw_count)
    {
        const ListedDraw draw = FindListedDraw(c.runs_srv, c.run_count, index);
        keep = KeepsDraw(c, draw.draw_index) ? 1u : 0u;
    }

    const uint inclusive = GroupInclusiveScan(keep, thread_id.x);
    RWStructuredBuffer<uint> scan = ResourceDescriptorHeap[c.scan_uav];
    if (index < c.draw_count)
    {
        scan[index] = ((inclusive - keep) << 1u) | keep;
    }
    if (thread_id.x == LIST_COMPACTION_GROUP_SIZE - 1u)
    {
        scan[c.group_prefix_base + group_id.x] = inclusive;
    }
}

[shader("compute")]
[numthreads(LIST_COMPACTION_GROUP_SIZE, 1, 1)]
void VortexListCompactionGroupsCS(uint3 thread_id : SV_GroupThreadID)
{
    const ListCompactionPassConstants c = LoadPassConstants();
    RWStructuredBuffer<uint> scan = ResourceDescriptorHeap[c.scan_uav];

    // Each thread owns a contiguous chunk of group totals, so one group
    // covers any group count.
    const uint chunk = (c.group_count + LIST_COMPACTION_GROUP_SIZE - 1u)
        / LIST_COMPACTION_GROUP_SIZE;
    const uint first = min(thread_id.x * chunk, c.group_count);
    const uint last = min(first + chunk, c.group_count);
    uint chunk_total = 0u;
    for (uint group = first; group < last; ++group)
    {
        chunk_total += scan[c.group_prefix_base + group];
    }

    uint running = GroupInclusiveScan(chunk_total, thread_id.x) - chunk_total;
    for (uint group = first; group < last; ++group)
    {
        const uint total = scan[c.group_prefix_base + group];
        scan[c.group_prefix_base + group] = running;
        running += total;
    }
}

uint GlobalExclusivePrefix(
    ListCompactionPassConstants c, RWStructuredBuffer<uint> scan, uint index)
{
    return (scan[index] >> 1u)
        + scan[c.group_prefix_base + index / LIST_COMPACTION_GROUP_SIZE];
}

// Vertices, instances, first vertex, first instance. The first instance says
// which draw it is.
uint4 MakeCommand(ListCompactionPassConstants c, uint draw_index)
{
    if (c.draw_rows_srv != K_INVALID_BINDLESS_INDEX)
    {
        DrawRow draw;
        TryLoadDrawRow(c.draw_rows_srv, draw_index, draw);
        return uint4(draw.is_indexed != 0u ? draw.index_count : draw.vertex_count,
            1u, 0u, draw_index);
    }
    StructuredBuffer<DrawMetadata> metadata
        = ResourceDescriptorHeap[c.draw_metadata_srv];
    const DrawMetadata draw = metadata[draw_index];
    return uint4(draw.is_indexed != 0u ? draw.index_count : draw.vertex_count,
        max(draw.instance_count, 1u), 0u, draw_index);
}

[shader("compute")]
[numthreads(LIST_COMPACTION_GROUP_SIZE, 1, 1)]
void VortexListCompactionScatterCS(uint3 dispatch_id : SV_DispatchThreadID)
{
    const ListCompactionPassConstants c = LoadPassConstants();
    const uint index = dispatch_id.x;
    if (index >= c.draw_count)
    {
        return;
    }

    RWStructuredBuffer<uint> scan = ResourceDescriptorHeap[c.scan_uav];
    RWStructuredBuffer<uint> arguments
        = ResourceDescriptorHeap[c.arguments_uav];

    const ListedDraw draw = FindListedDraw(c.runs_srv, c.run_count, index);
    const uint keep = scan[index] & 1u;
    const uint prefix = GlobalExclusivePrefix(c, scan, index);
    const uint run_prefix
        = GlobalExclusivePrefix(c, scan, draw.run.first_draw);
    const uint rank = prefix - run_prefix;

    if (keep != 0u)
    {
        const uint base
            = (draw.run.first_draw + rank) * INDIRECT_DRAW_COMMAND_UINTS;
        const uint4 command = MakeCommand(c, draw.draw_index);
        arguments[base + 0u] = command.x;
        arguments[base + 1u] = command.y;
        arguments[base + 2u] = command.z;
        arguments[base + 3u] = command.w;
    }

    if (index == draw.run.first_draw + draw.run.draw_count - 1u)
    {
        RWStructuredBuffer<uint> counts = ResourceDescriptorHeap[c.counts_uav];
        counts[draw.run_index] = rank + keep;
    }
}
