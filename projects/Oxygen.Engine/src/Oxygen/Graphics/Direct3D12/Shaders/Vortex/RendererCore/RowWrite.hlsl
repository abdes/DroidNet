//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Writes rows that changed to their places. It does not know what is in them: a
// row is a number of words. Each thread writes one row.

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/RendererCore/Generated.RowWriteContracts.hlsli"

cbuffer RootConstants : register(b2, space0)
{
    uint g_DrawIndex; // of the batch
    uint g_PassConstantsIndex;
}

static const uint ROWS_PER_GROUP = 64u;

[shader("compute")]
[numthreads(ROWS_PER_GROUP, 1, 1)]
void VortexWriteRowsCS(uint3 thread_id : SV_DispatchThreadID)
{
    RowWriteBatch batch;
    if (!TryLoadRowWriteBatch(g_PassConstantsIndex, g_DrawIndex, batch)
        || thread_id.x >= batch.row_count) {
        return;
    }
    StructuredBuffer<uint> entries = ResourceDescriptorHeap[batch.entries_srv];
    RWStructuredBuffer<uint> rows = ResourceDescriptorHeap[batch.rows_uav];

    const uint entry = thread_id.x * (1u + batch.row_words);
    const uint row = entries[entry] * batch.row_words;
    for (uint word = 0u; word < batch.row_words; ++word) {
        rows[row + word] = entries[entry + 1u + word];
    }
}
