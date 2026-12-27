//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Writes rows that changed, on the graphics queue. Each thread writes one row.

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/RendererCore/Generated.RowWriteContracts.hlsli"

cbuffer RootConstants : register(b2, space0)
{
    uint g_DrawIndex; // of the batch
    uint g_PassConstantsIndex;
}

static const uint ROWS_PER_GROUP = 64u;

// It does not know what is in the rows: each is a number of words.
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

// Where the fields of a ShapeRow are, in words.
static const uint WORLD = 0u;
static const uint LAST_WORLD = 16u;
static const uint NORMALS = 32u;
static const uint HAS_MOVED = 48u;
static const uint MATRIX_WORDS = 16u;
static const uint COLUMN_WORDS = 4u;

static float3 LoadColumn(StructuredBuffer<uint> words, uint matrix_start,
    uint column)
{
    const uint start = matrix_start + column * COLUMN_WORDS;
    return asfloat(uint3(words[start], words[start + 1u], words[start + 2u]));
}

static void StoreColumn(RWStructuredBuffer<uint> words, uint matrix_start,
    uint column, float4 value)
{
    const uint start = matrix_start + column * COLUMN_WORDS;
    for (uint i = 0u; i < COLUMN_WORDS; ++i) {
        words[start + i] = asuint(value[i]);
    }
}

// Writes the inverse transpose of the upper 3x3 of the matrix at `world`. When
// it has none, as for a shape that is flat, normals stay as they are.
static void StoreNormals(RWStructuredBuffer<uint> rows, uint normals,
    StructuredBuffer<uint> entries, uint world)
{
    static const float SMALLEST_DETERMINANT = 1.0e-12f;

    const float3 x = LoadColumn(entries, world, 0u);
    const float3 y = LoadColumn(entries, world, 1u);
    const float3 z = LoadColumn(entries, world, 2u);
    const float3 yz = cross(y, z);
    const float determinant = dot(x, yz);
    float3 columns[3] = {
        float3(1.0f, 0.0f, 0.0f),
        float3(0.0f, 1.0f, 0.0f),
        float3(0.0f, 0.0f, 1.0f),
    };
    if (isfinite(determinant) && abs(determinant) > SMALLEST_DETERMINANT) {
        columns[0] = yz / determinant;
        columns[1] = cross(z, x) / determinant;
        columns[2] = cross(x, y) / determinant;
    }
    for (uint column = 0u; column < 3u; ++column) {
        StoreColumn(rows, normals, column, float4(columns[column], 0.0f));
    }
    StoreColumn(rows, normals, 3u, float4(0.0f, 0.0f, 0.0f, 1.0f));
}

// The rows are those of shapes, and the entries say where each shape is now,
// what becomes of its last place, and whether it has ever moved.
[shader("compute")]
[numthreads(ROWS_PER_GROUP, 1, 1)]
void VortexWritePlacesCS(uint3 thread_id : SV_DispatchThreadID)
{
    RowWriteBatch batch;
    if (!TryLoadRowWriteBatch(g_PassConstantsIndex, g_DrawIndex, batch)
        || thread_id.x >= batch.row_count) {
        return;
    }
    StructuredBuffer<uint> entries = ResourceDescriptorHeap[batch.entries_srv];
    RWStructuredBuffer<uint> rows = ResourceDescriptorHeap[batch.rows_uav];

    const uint entry = thread_id.x * PLACE_WRITE_WORDS;
    const uint row = entries[entry] * batch.row_words;
    const uint change = entries[entry + 1u];
    const uint place = entry + 3u;

    rows[row + HAS_MOVED] = entries[entry + 2u];
    if (change == PLACE_KEEP) {
        return;
    }
    uint word;
    if (change != PLACE_CORRECT) {
        for (word = 0u; word < MATRIX_WORDS; ++word) {
            rows[row + LAST_WORLD + word] = change == PLACE_RESET
                ? entries[place + word] : rows[row + WORLD + word];
        }
    }
    if (change == PLACE_REST) {
        return;
    }
    for (word = 0u; word < MATRIX_WORDS; ++word) {
        rows[row + WORLD + word] = entries[place + word];
    }
    StoreNormals(rows, row + NORMALS, entries, place);
}
