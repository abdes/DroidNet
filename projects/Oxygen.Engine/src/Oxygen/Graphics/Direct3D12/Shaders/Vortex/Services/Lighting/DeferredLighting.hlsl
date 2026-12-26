//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Direct light on all opaque surfaces of a view. Each pixel is read once and
// written once, however many lights it has.

#include "Vortex/Contracts/Lighting/DeferredLightingPassConstants.hlsli"
#include "Vortex/Contracts/View/HdrConsumerInputs.hlsli"
#include "Vortex/Contracts/View/ViewConstants.hlsli"
#include "Vortex/Contracts/View/ViewFrameBindings.hlsli"
#include "Vortex/Services/Lighting/AtmosphereDirectionalLightShared.hlsli"
#include "Vortex/Services/Lighting/DeferredShadingCommon.hlsli"
#include "Vortex/Services/Lighting/LocalLights.hlsli"

cbuffer RootConstants : register(b2, space0)
{
    uint g_DrawIndex;
    uint g_PassConstantsIndex;
}

// What all directional lights add to the receiver, scene referred. The view
// modes that show one term of them replace it here.
static float3 AccumulateDirectionalLights(LightingFrameBindings lighting,
    LightReceiver receiver, GgxDirectContext brdf)
{
    float3 sum = 0.0f.xxx;
    [loop] for (uint index = 0u; index < lighting.directional_count; ++index) {
        DirectionalLightForwardData light;
        if (!TryLoadDirectionalLight(lighting, index, light)) {
            continue;
        }
        const float3 direction = light.direction_to_source_ws;
        const LightShadowReference shadow = LoadLightShadowReference(
            lighting.directional_shadow_map_srv, light.selection_index);
        float visibility = 1.0f;
        if (receiver.receives_shadows
            && shadow.projection_kind == SHADOW_PROJECTION_CASCADED_2D) {
            visibility = ComputeDirectionalShadowVisibility(
                light.selection_index, receiver.world_position,
                receiver.geometric_normal, direction);
        }
        visibility *= ComputeContactShadowVisibility(light.flags,
            receiver.receives_shadows, receiver.world_position,
            receiver.geometric_normal, direction);
#if defined(DEBUG_DIRECT_LIGHT_GATES)
        sum += float3(saturate(visibility),
            dot(saturate(light.ground_transmittance_rgb),
                float3(0.2126f, 0.7152f, 0.0722f)), 0.0f);
#else
        const GgxDirectLobes lobes = EvaluatePreparedGgxDirectLobes(
            receiver.normal, receiver.view_direction, normalize(direction), brdf);
        const float3 response = lobes.single_scattering
            + lobes.multiple_scattering + lobes.diffuse;
#if defined(DEBUG_DIRECT_BRDF_CORE)
        sum += response;
#else
        sum += response * visibility
            * ResolveDirectionalLightAtmosphereRadiance(receiver.world_position,
                direction, light.ground_transmittance_rgb,
                light.atmosphere_mode_flags, light.illuminance_rgb_lux);
#endif
#endif
    }
    return sum;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void DeferredLightingCS(uint3 dispatch_id : SV_DispatchThreadID)
{
    StructuredBuffer<DeferredLightingPassConstants> passes
        = ResourceDescriptorHeap[g_PassConstantsIndex];
    const DeferredLightingPassConstants pass = passes[0];
    if (any(dispatch_id.xy >= pass.pixel_count)) {
        return;
    }
    const SceneTextureBindingData textures
        = LoadSceneTextureBindings(bindless_view_frame_bindings_slot);
    if (!HasDeferredLightingInputs(textures)
        || textures.scene_color_uav == INVALID_BINDLESS_INDEX) {
        return;
    }

    const uint2 texel = pass.first_pixel + dispatch_id.xy;
    const float2 pixel = float2(texel) + 0.5f;
    const float2 texture_uv = pixel * pass.inverse_texture_extent;
    float device_depth;
    if (!TrySampleSceneDepth(texture_uv, textures, device_depth)
        || IsDeferredBackgroundDepth(device_depth)) {
        return;
    }
    const float2 view_uv
        = (pixel - pass.viewport_origin_px) / pass.viewport_extent_px;
    const float3 world_position
        = ReconstructDeferredWorldPosition(view_uv, device_depth);
    const DeferredLightingSurfaceData surface = LoadDeferredLightingSurface(
        texture_uv, world_position, camera_position, textures);
    // The base pass has already written all that an unlit surface shows.
    if (surface.shading_model == SHADING_MODEL_UNLIT) {
        return;
    }

    LightReceiver receiver;
    receiver.world_position = world_position;
    receiver.normal = surface.world_normal;
    receiver.geometric_normal = surface.geometric_normal;
    receiver.view_direction = surface.view_direction;
    receiver.receives_shadows = surface.receives_shadows;
    const LightingFrameBindings lighting = LoadResolvedLightingFrameBindings();
    const GgxDirectContext brdf = PrepareGgxDirect(surface.world_normal,
        surface.view_direction, surface.specular_f0,
        surface.base_color * (1.0f - surface.metallic), surface.roughness,
        lighting);

    float3 light = 0.0f.xxx;
    if (pass.directional_lights != 0u) {
        light += AccumulateDirectionalLights(lighting, receiver, brdf);
    }
    if (pass.local_lights != 0u) {
        const float view_depth
            = -mul(view_matrix, float4(world_position, 1.0f)).z;
        light += AccumulateLocalLights(
            lighting, receiver, pixel, view_depth, brdf);
    }
#if !defined(DEBUG_DIRECT_LIGHT_GATES)
#if !defined(DEBUG_DIRECT_BRDF_CORE)
    RecordHdrSceneSource(light, 2u);
#endif
    light *= GetPreExposure();
#endif

    RWTexture2D<float4> scene_color
        = ResourceDescriptorHeap[textures.scene_color_uav];
    const float4 before = scene_color[texel];
    scene_color[texel] = float4(before.rgb + light, before.a);
}
