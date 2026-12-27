//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_VORTEX_SHARED_MESHVERTEXVIEW_HLSLI
#define OXYGEN_D3D12_SHADERS_VORTEX_SHARED_MESHVERTEXVIEW_HLSLI

// The vertices of the camera passes. Other passes use TryLoadMeshVertex, since
// they have no bound view to report to.

#include "Vortex/Contracts/Draw/DrawHelpers.hlsli"
#include "Vortex/Services/Diagnostics/GpuDebugView.hlsli"
#include "Vortex/Shared/MeshVertex.hlsli"

// The same as TryLoadMeshVertex, and reports the rows that are not there.
static bool TryLoadMeshVertexOfView(DrawFrameBindings bindings,
    uint draw_index, uint vertex_id, out MeshVertex mesh)
{
    if (TryLoadMeshVertex(bindings, draw_index, vertex_id, mesh)) {
        return true;
    }
    DrawRow draw;
    const bool has_row
        = TryLoadDrawRow(bindings.draw_rows_slot, draw_index, draw);
    ReportGpuDebugInvalidBindless(
        has_row ? bindings.shape_rows_slot : bindings.draw_rows_slot);
    return false;
}

#endif // OXYGEN_D3D12_SHADERS_VORTEX_SHARED_MESHVERTEXVIEW_HLSLI
