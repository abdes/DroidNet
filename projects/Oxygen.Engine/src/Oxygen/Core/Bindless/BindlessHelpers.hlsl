//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_BINDLESS_HELPERS_HLSL
#define OXYGEN_BINDLESS_HELPERS_HLSL

// Usage: Shaders include only this file. This header includes the generated
// bindless layout file and provides policy-level helpers.
//
// Quick start (SM 6.6 descriptor heaps)
// -------------------------------------
//   // Define USE_SM66_BINDLESS if you want BX_SRV/BX_SAMPLER shortcuts.
//   #include "BindlessHelpers.hlsl"
//
//   BX_VERTEX_TYPE v = BX_LoadVertex(vertex_buffer_index, vertex_index);
//
//   // Sample a texture via SM 6.6 descriptor heap (example)
//   // Indices provided by the engine are already global within the descriptor table.
//   uint texIdx  = /* global texture index (e.g., mat.base_color_texture_index) */ 0;
//   uint sampIdx = /* global sampler index */ 0;
//   Texture2D<float4> tex = BX_SRV(texIdx);
//   float4 color = tex.Sample(BX_SAMPLER(sampIdx), float2(0.5, 0.5));
//
// Customizing types
// -----------------
//   // Before including this file, you can override the following to match your structs:
//   // #define BX_VERTEX_TYPE    MyVertex
//   // #include "BindlessHelpers.hlsl"
//
// Classic typed arrays (non-SM 6.6)
// ---------------------------------
//   // If you use classic register-based arrays, declare them in your shader and
//   // use the provided global indices directly:
//   // Texture2D<float4> g_Textures[] : register(t2, space0);
//   // SamplerState      g_Samplers[] : register(s0, space0);
//   // uint texIdx = /* global texture index */;
//   // uint smpIdx = /* global sampler index */;
//   // float4 c = g_Textures[texIdx].Sample(g_Samplers[smpIdx], uv);

// Notes
// -----
// - For optional validation in debug, you can use BX_IN_TEXTURES(texIdx) or
//   BX_TRY_TEXTURES(texIdx) from the generated layout to check/guard indices.
// - Global indices are absolute—no per-domain base offsets are needed by shaders.

#include "Generated.BindlessAbi.hlsl"

// Generic helpers derived from the generated layout
static inline bool BX_IsValid(uint idx) { return idx != K_INVALID_BINDLESS_INDEX; }

// ----------------------------------------------------------------------------
// Type knobs (override in shaders before including this header if needed)
// ----------------------------------------------------------------------------
#ifndef BX_VERTEX_TYPE
#define BX_VERTEX_TYPE Vertex
#endif

// ----------------------------------------------------------------------------
// SM 6.6 descriptor-heap helpers (no declarations needed in RS)
// ----------------------------------------------------------------------------

// Quick validity check for a heap slot
static inline bool BX_IsValidSlot(uint slot) { return BX_IsValid(slot); }

// Load a vertex of a vertex buffer
static inline BX_VERTEX_TYPE BX_LoadVertex(uint vertexBufferIndex, uint vertexIndex)
{
    StructuredBuffer<BX_VERTEX_TYPE> vb = ResourceDescriptorHeap[vertexBufferIndex];
    return vb[vertexIndex];
}

// Shader Model 6.6 bindless accessors (optional)
#if defined(USE_SM66_BINDLESS)
#define BX_SRV(absIndex)      ResourceDescriptorHeap[(absIndex)]
#define BX_SAMPLER(absIndex)  SamplerDescriptorHeap[(absIndex)]
#endif

#endif // OXYGEN_BINDLESS_HELPERS_HLSL
