//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "Vortex/Contracts/Scene/GBufferHelpers.hlsli"
#include "Vortex/Contracts/View/ViewFrameBindings.hlsli"
#include "Vortex/Contracts/View/FrameExposureHelpers.hlsli"
#include "Vortex/Services/Diagnostics/DebugHelpers.hlsli"
#include "Vortex/Services/IndirectLighting/IblEvaluation.hlsli"
#include "Vortex/Services/Lighting/ClusterLookup.hlsli"
#include "Vortex/Services/Lighting/DeferredShadingCommon.hlsli"
#include "Vortex/Services/Shadows/DirectionalShadowCommon.hlsli"
#include "Vortex/Shared/FullscreenTriangle.hlsli"
#include "Vortex/Shared/PositionReconstruction.hlsli"
#include "Vortex/Contracts/View/ViewConstants.hlsli"

#if defined(DEBUG_LIGHT_HEATMAP) || defined(DEBUG_DEPTH_SLICE) || defined(DEBUG_CLUSTER_INDEX)
#define DEBUG_LIGHT_GRID
#endif
#if defined(DEBUG_IBL_RAW_SKY) || defined(DEBUG_IBL_IRRADIANCE) \
    || defined(DEBUG_IBL_NO_BRDF_LUT) || defined(DEBUG_IBL_SPECULAR)
#define DEBUG_SKY_LIGHT
#endif

#if defined(DEBUG_LIGHT_GRID)
// The cell of the light grid at the opaque surface: the cell that a forward
// shaded surface at this place would read.
static float3 EvaluateLightGridView(float2 uv, float2 pixel, float device_depth)
{
    const LightingFrameBindings lighting = LoadResolvedLightingFrameBindings();
    if (!IsLightingPublicationReady(lighting)) {
        return kDebugMissingColor;
    }
#if defined(DEBUG_LIGHT_HEATMAP)
    if (lighting.local_count == 0u) {
        return 0.0f.xxx;
    }
#endif
    // Without local lights there is no grid to show.
    const LightGridMetadata grid = LoadLightGridMetadata(lighting.grid_metadata_srv);
    if (any(grid.grid_size == 0u)) {
        return kDebugMissingColor;
    }
    const float3 world_position = ReconstructDeferredWorldPosition(uv, device_depth);
    const float view_depth = -mul(view_matrix, float4(world_position, 1.0f)).z;
    const uint cluster = ComputeClusterIndex(pixel, view_depth, grid);
#if defined(DEBUG_LIGHT_HEATMAP)
    // The scale is fixed, so that two pictures can be compared.
    static const float kHotLightCount = 16.0f;
    ClusterLightIteration iteration;
    if (!TryResolveClusterLightIteration(
            GetClusterLightRange(lighting.cluster_ranges_srv, cluster),
            lighting.local_count, lighting.active_lights_srv,
            lighting.local_indices_srv, iteration)) {
        return kDebugMissingColor;
    }
    // No room for the list of this cell: it goes through every light.
    return iteration.complete ? float3(0.0f, 0.0f, 1.0f)
                              : HeatMapColor(float(iteration.count) / kHotLightCount);
#else
    const uint layer = grid.grid_size.x * grid.grid_size.y;
#if defined(DEBUG_DEPTH_SLICE)
    return DepthSliceColor(cluster / layer);
#else
    const uint in_layer = cluster % layer;
    return ClusterIndexColor(uint3(
        in_layer % grid.grid_size.x, in_layer / grid.grid_size.x, cluster / layer));
#endif
#endif
}
#endif

#if defined(DEBUG_SKY_LIGHT)
// The missing color as radiance: whatever the exposure, it shows as itself.
static float3 MissingSkyRadiance()
{
    const uint slot = GetFrameExposure().global_exposure_state_slot;
    float gain = 1.0f;
    if (slot != K_INVALID_BINDLESS_INDEX) {
        ByteAddressBuffer state = ResourceDescriptorHeap[slot];
        gain = LoadExposureStateData(state, 0u).displayed_scale;
    }
    return gain > 0.0f ? kDebugMissingColor / gain : kDebugMissingColor;
}

// One step from the captured sky to its reflection, in scene radiance. Each
// step is the function that the indirect lighting pass uses.
static float3 EvaluateSkyLightView(float2 uv, float device_depth,
    SceneTextureBindingData bindings)
{
    EnvironmentStaticData environment;
    IblProductMetadata generation;
    if (!LoadEnvironmentStaticData(environment)
        || !TryLoadSkyIblGeneration(environment.sky_light, generation)) {
        return MissingSkyRadiance();
    }
    const GpuSkyLightParams light = environment.sky_light;
    const DeferredLightingSurfaceData surface = LoadDeferredLightingSurface(uv,
        ReconstructDeferredWorldPosition(uv, device_depth), camera_position, bindings);
#if defined(DEBUG_IBL_RAW_SKY)
    if (!BX_IN_TEXTURES(light.cubemap_slot)) {
        return MissingSkyRadiance();
    }
    const float3 direction = IsDeferredBackgroundDepth(device_depth)
        ? ReconstructCameraRayDirection(uv, device_depth, camera_position,
            inverse_view_projection_matrix)
        : reflect(-surface.view_direction, surface.world_normal);
    TextureCube<float4> sky = ResourceDescriptorHeap[light.cubemap_slot];
    SamplerState linear_clamp = SamplerDescriptorHeap[K_SAMPLER_LINEAR_CLAMP];
    return sky.SampleLevel(linear_clamp, CubemapSamplingDirFromOxygenWS(direction), 0.0f).rgb
        * ResolveSkyIblGain(light, generation);
#else
    if (surface.shading_model != SHADING_MODEL_DEFAULT_LIT) {
        return 0.0f.xxx;
    }
#if defined(DEBUG_IBL_NO_BRDF_LUT)
    return SampleSkyReflection(light.prefilter_map_slot, light, surface.world_normal,
        surface.view_direction, surface.perceptual_roughness)
        * ResolveSkyIblGain(light, generation) * light.specular_intensity;
#elif defined(DEBUG_IBL_IRRADIANCE)
    // The diffuse light of a white surface that nothing occludes.
    return EvaluateSkyIbl(light, ResolveIblBrdfSlot(), surface.world_normal,
        surface.view_direction, 1.0f.xxx, 0.0f, surface.perceptual_roughness, 1.0f,
        surface.specular_f0).diffuse;
#else
    return EvaluateSkyIbl(light, ResolveIblBrdfSlot(), surface.world_normal,
        surface.view_direction, surface.base_color, surface.metallic,
        surface.perceptual_roughness, surface.ambient_occlusion, surface.specular_f0).specular;
#endif
#endif
}
#endif

static float3 EvaluateBasePassDebugView(
    float2 uv, float2 pixel, SceneTextureBindingData bindings)
{
    float device_depth;
    if (!HasDeferredLightingInputs(bindings)
        || !TrySampleSceneDepth(uv, bindings, device_depth)) {
        return kDebugMissingColor;
    }
#if !defined(DEBUG_IBL_RAW_SKY) && !defined(DEBUG_IBL_FACE_INDEX)
    // Only these two show something where there is no surface.
    if (IsDeferredBackgroundDepth(device_depth)) {
        return 0.0f.xxx;
    }
#endif
#if defined(DEBUG_LIGHT_GRID)
    return EvaluateLightGridView(uv, pixel, device_depth);
#elif defined(DEBUG_SKY_LIGHT)
    return EvaluateSkyLightView(uv, device_depth, bindings) * GetPreExposure();
#elif defined(DEBUG_IBL_FACE_INDEX)
    const DeferredLightingSurfaceData surface = LoadDeferredLightingSurface(uv,
        ReconstructDeferredWorldPosition(uv, device_depth), camera_position, bindings);
    return CubeFaceColor(CubemapSamplingDirFromOxygenWS(IsDeferredBackgroundDepth(device_depth)
        ? ReconstructCameraRayDirection(uv, device_depth, camera_position,
            inverse_view_projection_matrix)
        : reflect(-surface.view_direction, surface.world_normal)));
#elif defined(DEBUG_BASE_COLOR)
    const GBufferData data = ReadGBuffer(uv, bindings);
    return saturate(data.base_color);
#elif defined(DEBUG_WORLD_NORMALS)
    const GBufferData data = ReadGBuffer(uv, bindings);
    return saturate(data.world_normal * 0.5f + 0.5f);
#elif defined(DEBUG_ROUGHNESS)
    const GBufferData data = ReadGBuffer(uv, bindings);
    return saturate(data.roughness.xxx);
#elif defined(DEBUG_METALNESS)
    const GBufferData data = ReadGBuffer(uv, bindings);
    return saturate(data.metallic.xxx);
#elif defined(DEBUG_SCENE_DEPTH_RAW)
    return saturate(device_depth).xxx;
#elif defined(DEBUG_SCENE_DEPTH_LINEAR)
    const float3 world_position = ReconstructWorldPosition(
        uv, device_depth, inverse_view_projection_matrix);
    const float4 view_position = mul(view_matrix, float4(world_position, 1.0f));
    const float linear_eye_depth = max(-view_position.z, 0.0f);
    const float display = saturate(1.0f / (1.0f + linear_eye_depth));
    return display.xxx;
#elif defined(DEBUG_DIRECTIONAL_SHADOW_MASK)
    const VortexShadowFrameBindings shadow_bindings =
        LoadVortexShadowFrameBindings();
    if (!HasDirectionalConventionalShadowBindings(shadow_bindings)) {
        return kDebugMissingColor;
    }
    StructuredBuffer<DirectionalShadowRecord> families =
        ResourceDescriptorHeap[shadow_bindings.directional_records_srv];
    uint family_count, family_stride;
    families.GetDimensions(family_count, family_stride);
    DirectionalLightForwardData shadow_light;
    if (family_count == 0u || !TryLoadDirectionalLight(
        LoadResolvedLightingFrameBindings(), families[0].selection_index, shadow_light)) {
        return kDebugMissingColor;
    }

    const float3 world_position = ReconstructWorldPosition(
        uv, device_depth, inverse_view_projection_matrix);
    const GBufferData data = ReadGBuffer(uv, bindings);
    const float visibility = ComputeDirectionalShadowVisibility(
        shadow_light.selection_index, world_position,
        data.geometric_normal,
        normalize(shadow_light.direction_to_source_ws));
    return saturate(visibility).xxx;
#elif defined(DEBUG_MASKED_ALPHA_COVERAGE)
    const GBufferData data = ReadGBuffer(uv, bindings);
    if (data.custom_data.x < 0.5f)
    {
        return 0.15f.xxx;
    }
    return data.custom_data.y >= data.custom_data.z
        ? float3(0.0f, 1.0f, 0.0f)
        : float3(1.0f, 0.0f, 0.0f);
#else
    return kDebugMissingColor;
#endif
}

[shader("vertex")]
VortexFullscreenTriangleOutput BasePassDebugViewVS(uint vertex_id : SV_VertexID)
{
    return GenerateVortexFullscreenTriangle(vertex_id);
}

[shader("pixel")]
float4 BasePassDebugViewPS(VortexFullscreenTriangleOutput input) : SV_Target0
{
    const SceneTextureBindingData bindings
        = LoadSceneTextureBindings(bindless_view_frame_bindings_slot);
    return float4(EvaluateBasePassDebugView(
        input.uv, input.position.xy, bindings), 1.0f);
}
