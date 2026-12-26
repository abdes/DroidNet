//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_VORTEX_CONTRACTS_DRAW_SHAPEROWS_HLSLI
#define OXYGEN_D3D12_SHADERS_VORTEX_CONTRACTS_DRAW_SHAPEROWS_HLSLI

#include "Core/Bindless/Generated.BindlessAbi.hlsl"
#include "Vortex/Contracts/Draw/Generated.DrawContracts.hlsli"

// Finds the shape of one instance. A draw with several instances has them in
// the instance data; false when it is not there.
static bool TryResolveShapeIndex(DrawMetadata metadata,
    uint instance_data_slot, uint instance_id, out uint shape_index)
{
    shape_index = metadata.shape_index;
    if (metadata.instance_count <= 1u) {
        return true;
    }
    if (!BX_IN_GLOBAL_SRV(instance_data_slot)) {
        return false;
    }
    StructuredBuffer<uint> instance_data
        = ResourceDescriptorHeap[instance_data_slot];
    uint count;
    uint stride;
    instance_data.GetDimensions(count, stride);
    const uint entry = metadata.instance_metadata_offset + instance_id;
    if (entry >= count) {
        return false;
    }
    shape_index = instance_data[entry];
    return true;
}

// Loads where the shape of one instance is; false when it cannot be found. The
// caller then drops the draw: no other place would mean anything.
static bool TryLoadInstanceShape(DrawFrameBindings bindings,
    DrawMetadata metadata, uint instance_id, out ShapeRow shape)
{
    shape = (ShapeRow)0;
    uint shape_index;
    return TryResolveShapeIndex(metadata, bindings.instance_data_slot,
               instance_id, shape_index)
        && TryLoadShapeRow(bindings.shape_rows_slot, shape_index, shape);
}

#endif // OXYGEN_D3D12_SHADERS_VORTEX_CONTRACTS_DRAW_SHAPEROWS_HLSLI
