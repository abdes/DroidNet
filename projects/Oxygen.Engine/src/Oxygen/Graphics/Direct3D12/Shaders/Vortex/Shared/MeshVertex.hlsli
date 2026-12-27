//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_VORTEX_SHARED_MESHVERTEX_HLSLI
#define OXYGEN_D3D12_SHADERS_VORTEX_SHARED_MESHVERTEX_HLSLI

// How the mesh shaders of a view find what they draw: from the index of the
// draw to its row, and from there to the vertex and to where the shape is.

#include "Vortex/Contracts/Draw/DrawHelpers.hlsli"
#include "Vortex/Contracts/Draw/DrawMetadata.hlsli"
#include "Vortex/Contracts/Draw/Vertex.hlsli"

#define BX_VERTEX_TYPE Vertex
#include "Core/Bindless/BindlessHelpers.hlsl"
#include "Vortex/Services/Diagnostics/GpuDebugView.hlsli"

struct MeshVertex
{
    Vertex vertex;
    ShapeRow shape;
};

static uint ResolveVertexIndex(DrawRow draw, uint vertex_id)
{
    if (draw.is_indexed == 0u) {
        return vertex_id + (uint)draw.base_vertex;
    }
    Buffer<uint> indices = ResourceDescriptorHeap[draw.index_buffer_index];
    return indices[draw.first_index + vertex_id] + (uint)draw.base_vertex;
}

// False, and reported, when a row is not there. The caller then gives all
// vertices the same place, so that nothing of the draw is seen.
static bool TryLoadMeshVertex(DrawFrameBindings bindings, uint draw_index,
    uint vertex_id, out MeshVertex mesh)
{
    mesh = (MeshVertex)0;
    DrawRow draw;
    if (!TryLoadDrawRow(bindings.draw_rows_slot, draw_index, draw)) {
        ReportGpuDebugInvalidBindless(bindings.draw_rows_slot);
        return false;
    }
    if (!TryLoadShapeRow(
            bindings.shape_rows_slot, draw.shape_index, mesh.shape)) {
        ReportGpuDebugInvalidBindless(bindings.shape_rows_slot);
        return false;
    }
    mesh.vertex = BX_LoadVertex(
        draw.vertex_buffer_index, ResolveVertexIndex(draw, vertex_id));
    return true;
}

#endif // OXYGEN_D3D12_SHADERS_VORTEX_SHARED_MESHVERTEX_HLSLI
