//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#ifndef OXYGEN_D3D12_SHADERS_VORTEX_SHARED_POSITIONRECONSTRUCTION_HLSLI
#define OXYGEN_D3D12_SHADERS_VORTEX_SHARED_POSITIONRECONSTRUCTION_HLSLI

// For an orthographic projection, the inverse VP depth axis is the inverse
// view's Z axis, scaled by the signed depth interval. Translation has w=0.
static float3 ResolveSurfaceViewDirection(float3 world_position,
    float3 camera_world_position, float4x4 inverse_view_projection,
    uint orthographic, uint reversed_depth)
{
    const float3 direction = orthographic != 0u
        ? mul(inverse_view_projection,
            float4(0.0, 0.0, reversed_depth != 0u ? 1.0 : -1.0, 0.0)).xyz
        : camera_world_position - world_position;
    return normalize(direction);
}

static inline float4 MakeClipPositionFromScreenUv(float2 screen_uv, float device_depth)
{
    const float2 ndc_xy = float2(
        mad(screen_uv.x, 2.0f, -1.0f),
        mad(1.0f - screen_uv.y, 2.0f, -1.0f));
    return float4(ndc_xy, device_depth, 1.0f);
}

static inline float3 ReconstructViewPosition(
    float2 screen_uv, float device_depth, float4x4 inverse_projection_matrix)
{
    const float4 clip_position
        = MakeClipPositionFromScreenUv(screen_uv, device_depth);
    const float4 view_position = mul(inverse_projection_matrix, clip_position);
    const float inv_w = abs(view_position.w) > 1e-6f ? rcp(view_position.w) : 0.0f;
    return view_position.xyz * inv_w;
}

static inline float3 ReconstructWorldPosition(float2 screen_uv, float device_depth,
    float4x4 inverse_view_projection_matrix)
{
    const float4 clip_position
        = MakeClipPositionFromScreenUv(screen_uv, device_depth);
    const float4 world_position
        = mul(inverse_view_projection_matrix, clip_position);
    const float inv_w = abs(world_position.w) > 1e-6f ? rcp(world_position.w) : 0.0f;
    return world_position.xyz * inv_w;
}

// Unit direction from the camera through a pixel, toward the far plane.
static inline float3 ReconstructCameraRayDirection(float2 uv, float far_device_depth,
    float3 camera_world_position, float4x4 inverse_view_projection)
{
    const float3 far_world_position = ReconstructWorldPosition(
        uv, far_device_depth, inverse_view_projection);
    const float3 view_vector = far_world_position - camera_world_position;
    const float distance_to_sample = length(view_vector);
    return distance_to_sample > 1.0e-4f
        ? view_vector / distance_to_sample
        : normalize(float3(uv - 0.5f, 1.0f));
}

#endif // OXYGEN_D3D12_SHADERS_VORTEX_SHARED_POSITIONRECONSTRUCTION_HLSLI
