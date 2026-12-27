#ifndef OXYGEN_VORTEX_SERVICES_LIGHTING_FORWARDDIRECTLIGHTING_HLSLI
#define OXYGEN_VORTEX_SERVICES_LIGHTING_FORWARDDIRECTLIGHTING_HLSLI

#include "Vortex/Contracts/View/HdrConsumerInputs.hlsli"
#include "Vortex/Stages/Translucency/ForwardPbr.hlsli"
#include "Vortex/Contracts/Lighting/LightingHelpers.hlsli"
#include "Vortex/Services/Shadows/DirectionalShadowCommon.hlsli"
#include "Vortex/Services/Shadows/ShadowSurfaceNormal.hlsli"
#include "Vortex/Services/Shadows/ContactShadow.hlsli"
#include "Vortex/Shared/Lighting.hlsli"
#include "Vortex/Shared/Geometry.hlsli"
#include "Vortex/Services/Lighting/AtmosphereDirectionalLightShared.hlsli"
#include "Vortex/Services/Lighting/LocalLights.hlsli"


static void RecordForwardHdrSource(float3 scene_rgb)
{
#if !defined(OXYGEN_OPAQUE_OUTPUT) || defined(OXYGEN_DEPTH_COMPLETE)
    RecordHdrSceneSource(scene_rgb, 4u);
#endif
}

static inline float3 EvaluateDirectionalLightContribution(
    DirectionalLightForwardData dl,
    float3 world_pos,
    float3 shadow_normal_ws,
    float3 N,
    float3 V,
    float3 F0,
    float3 base_rgb,
    float  metalness,
    float  roughness,
    bool receives_shadows)
{
    const float3 L = SafeNormalize(dl.direction_to_source_ws);
    if (dot(L, L) < 0.5 || saturate(dot(N, L)) <= 0.0) {
        return 0.0.xxx;
    }

    const float shadow_visibility = receives_shadows
        ? saturate(ComputeDirectionalShadowVisibility(
            dl.selection_index, world_pos, shadow_normal_ws, L))
            * ComputeContactShadowVisibility(dl.flags, true, world_pos, shadow_normal_ws, L) : 1.0f;
    const float3 brdf = EvaluateGgxDirectResponse(N, V, L, F0, base_rgb * (1.0 - metalness),
        roughness, LoadResolvedLightingFrameBindings());
    const float3 radiance = brdf
        * ResolveDirectionalLightAtmosphereRadiance(
            world_pos,
            dl.direction_to_source_ws,
            dl.ground_transmittance_rgb,
            dl.atmosphere_mode_flags,
            dl.illuminance_rgb_lux)
        * shadow_visibility;
    RecordForwardHdrSource(radiance);
    return radiance;
}

float3 AccumulateDirectionalLights(
    float3 world_pos,
    float2 screen_position_xy,
    GpuSkyAtmosphereParams atmo,
    float3 shadow_normal_ws,
    float3 N,
    float3 V,
    float  NdotV,
    float3 F0,
    float3 base_rgb,
    float  metalness,
    float  roughness,
    bool receives_shadows)
{
    const LightingFrameBindings lighting = LoadResolvedLightingFrameBindings();
    float3 result = 0.0.xxx;
    for (uint index = 0; index < lighting.directional_count; ++index) {
        DirectionalLightForwardData light;
        if (TryLoadDirectionalLight(lighting, index, light))
            result += EvaluateDirectionalLightContribution(light, world_pos,
                shadow_normal_ws, N, V, F0, base_rgb, metalness, roughness, receives_shadows);
    }
    return result;
}

#endif
