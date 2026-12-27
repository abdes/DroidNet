//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_VORTEX_CONTRACTS_LIGHTING_DEFERREDLIGHTINGPASSCONSTANTS_HLSLI
#define OXYGEN_VORTEX_CONTRACTS_LIGHTING_DEFERREDLIGHTINGPASSCONSTANTS_HLSLI

// Matches Vortex/Lighting/Types/DeferredLightingPassConstants.h (48 bytes).
struct DeferredLightingPassConstants
{
    uint2 first_pixel; // of the scene textures, that the view covers
    uint2 pixel_count;
    float2 viewport_origin_px;
    float2 viewport_extent_px;
    float2 inverse_texture_extent;
    uint directional_lights; // 0 leaves them out
    uint local_lights;
};

#endif // OXYGEN_VORTEX_CONTRACTS_LIGHTING_DEFERREDLIGHTINGPASSCONSTANTS_HLSLI
