//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_VORTEX_STAGES_OCCLUSION_LISTEDRUNS_HLSLI
#define OXYGEN_D3D12_SHADERS_VORTEX_STAGES_OCCLUSION_LISTEDRUNS_HLSLI

// Goes over the draws of many runs as if they were in one list. Mirrors
// oxygen::vortex::occlusion::internal::ListedRuns.

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/Stages/Occlusion/Generated.OcclusionContracts.hlsli"

struct ListedDraw
{
    uint draw_index;
    uint run_index;
    ListedRun run;
};

// `position` counts through all runs, and is less than all their draws. No run
// is empty.
static ListedDraw FindListedDraw(uint runs_srv, uint run_count, uint position)
{
    StructuredBuffer<ListedRun> runs = ResourceDescriptorHeap[runs_srv];
    // The last run that starts at or before the position.
    uint first = 0u;
    uint last = run_count - 1u;
    while (first < last) {
        const uint middle = (first + last + 1u) / 2u;
        if (runs[middle].first_draw <= position) {
            first = middle;
        } else {
            last = middle - 1u;
        }
    }
    ListedDraw found;
    found.run_index = first;
    found.run = runs[first];
    // Threads of one wave can be in different runs.
    StructuredBuffer<uint> list
        = ResourceDescriptorHeap[NonUniformResourceIndex(found.run.list_srv)];
    found.draw_index
        = list[found.run.first_in_list + position - found.run.first_draw];
    return found;
}

#endif // OXYGEN_D3D12_SHADERS_VORTEX_STAGES_OCCLUSION_LISTEDRUNS_HLSLI
