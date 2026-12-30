//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_VORTEX_SHARED_MESHVERTEX_HLSLI
#define OXYGEN_D3D12_SHADERS_VORTEX_SHARED_MESHVERTEX_HLSLI

// How all shaders that draw meshes find what they draw: from the index of the
// draw to its row, and from there to the vertex and to where the shape is. Pure:
// callers pass the bindings of the draws. Camera passes go through
// MeshVertexView.hlsli, which also reports what is missing.

// Mesh draw index contract
//
// Every mesh draw, direct or indirect, carries the index of its DrawRow in
// StartInstanceLocation: DrawInstanced(count, 1, 0, draw_index), or
// D3D12_DRAW_ARGUMENTS.StartInstanceLocation in an ExecuteIndirect argument
// buffer with a plain DRAW command signature. The vertex shader takes
//
//     uint start_instance : SV_StartInstanceLocation
//
// (Shader Model 6.8), gets the index from ResolveDrawIndex, and forwards it to
// the pixel shader as a nointerpolation DRAW_INDEX attribute. Root constants
// carry pass data only; no command signature changes root arguments.
//
// Only a draw for one side of the shadow map of a local light carries another index:
// that of a ShadowSidePair, which has the draw and the side.

#include "Vortex/Contracts/Draw/DrawFrameBindings.hlsli"
#include "Vortex/Contracts/Draw/Vertex.hlsli"

#define BX_VERTEX_TYPE Vertex
#include "Core/Bindless/BindlessHelpers.hlsl"

struct MeshVertex
{
    Vertex vertex;
    ShapeRow shape;
};

// Which draw an instance of a command belongs to. Nothing else in the
// shaders knows how a command says it.
static inline uint ResolveDrawIndex(uint start_instance, uint instance_id)
{
    // A command draws one instance.
    return start_instance + instance_id;
}

static uint ResolveVertexIndex(DrawRow draw, uint vertex_id)
{
    if (draw.index_count == 0u) {
        return vertex_id + (uint)draw.base_vertex;
    }
    Buffer<uint> indices = ResourceDescriptorHeap[draw.index_buffer_index];
    return indices[draw.first_index + vertex_id] + (uint)draw.base_vertex;
}

// False when a row is not there. The caller then gives all vertices the same
// place, so that nothing of the draw is seen.
static bool TryLoadMeshVertex(DrawFrameBindings bindings, uint draw_index,
    uint vertex_id, out MeshVertex mesh)
{
    mesh = (MeshVertex)0;
    DrawRow draw;
    if (!TryLoadDrawRow(bindings.draw_rows_slot, draw_index, draw)
        || !TryLoadShapeRow(
            bindings.shape_rows_slot, draw.shape_index, mesh.shape)) {
        return false;
    }
    mesh.vertex = BX_LoadVertex(
        draw.vertex_buffer_index, ResolveVertexIndex(draw, vertex_id));
    return true;
}

#endif // OXYGEN_D3D12_SHADERS_VORTEX_SHARED_MESHVERTEX_HLSLI
