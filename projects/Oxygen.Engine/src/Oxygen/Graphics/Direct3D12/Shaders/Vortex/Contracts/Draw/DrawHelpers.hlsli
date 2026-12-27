//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_RENDERER_DRAWHELPERS_HLSLI
#define OXYGEN_D3D12_SHADERS_RENDERER_DRAWHELPERS_HLSLI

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
// Shadows still draw DrawMetadata entries, by their index in that buffer.

#include "Vortex/Contracts/Draw/DrawFrameBindings.hlsli"
#include "Vortex/Contracts/Draw/VelocityPublications.hlsli"
#include "Vortex/Contracts/View/ViewHistoryFrameBindings.hlsli"
#include "Vortex/Contracts/View/ViewConstants.hlsli"
#include "Vortex/Contracts/View/ViewFrameBindings.hlsli"

// Which draw an instance of a command belongs to. Nothing else in the shaders of
// a view knows how a command says it.
static inline uint ResolveDrawIndex(uint start_instance, uint instance_id)
{
    // A command draws one instance.
    return start_instance + instance_id;
}

static inline ViewFrameBindings LoadResolvedViewFrameBindings()
{
    return LoadViewFrameBindings(bindless_view_frame_bindings_slot);
}

static inline DrawFrameBindings LoadResolvedDrawFrameBindings()
{
    const ViewFrameBindings view_bindings = LoadResolvedViewFrameBindings();
    return LoadDrawFrameBindings(view_bindings.draw_frame_slot);
}

static inline bool TryLoadResolvedViewHistoryFrameBindings(
    out ViewHistoryFrameBindings history)
{
    const ViewFrameBindings view_bindings = LoadResolvedViewFrameBindings();
    return TryLoadViewHistoryFrameBindings(
        view_bindings.history_frame_slot, history);
}

#endif // OXYGEN_D3D12_SHADERS_RENDERER_DRAWHELPERS_HLSLI
