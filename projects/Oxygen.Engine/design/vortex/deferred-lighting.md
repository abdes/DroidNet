# Deferred lighting

**Stage:** 12 — Deferred Direct Lighting **Deliverable:** D.6 **Status:**
Implemented; broader EX07 qualification is tracked in the implementation plan.

## Exposure-package integration

[LightingService](lighting-service.md) owns stage-12 deferred lighting, using
the
[canonical indexed ABI](lighting-gpu-abi.md#shadow-association-and-deferred-draws)
and
[production BRDF model 2](physically-based-rendering.md#production-local-lighting-and-brdf-model-2).
Physical light records are shared with forward shading. Source attenuation,
analytic source response and energy compensation are shared helpers.

Accumulate P-scaled radiance into the existing pre-exposed emissive SceneColor.
Missing required inputs fail the view; valid disabled or empty direct lighting
preserves emissive. HDR formats and cumulative range checks follow the
[SceneTextures inventory](scene-textures.md#exposure-hdr-domain-and-format-inventory).
Exposure history remains owned by PostProcessService.

## 1. Scope and Context

### 1.1 What This Covers

`LightingService::RenderDeferredLighting` invokes `DeferredLightPass` for each
view. One compute dispatch lights all opaque surfaces: each pixel is read once,
gets the light of all directional lights and of all lights of its
[cell](../proposals/gpu-scene/lighting-from-clusters.md), and is written once.
The light of the sky is added by stage 13.

### 1.2 Stage Position

| Position                | Stage                                                       | Notes |
| ----------------------- | ----------------------------------------------------------- | ----- |
| Predecessor             | Stage 10 (RebuildSceneTextures) — GBuffers now SRV-readable |       |
| Predecessors (reserved) | Stage 11 (MatComposite post — stub)                         |       |
| **This**                | **Stage 12 — Deferred Direct Lighting**                     |       |
| Successor               | Stage 13 (IndirectLighting — sky IBL)                       |       |

### 1.3 Architectural Authority

- [architecture.md §6.2](architecture.md) — stage table, row 12
- [architecture.md §6.3.1](architecture.md) — deferred-core invariants
- [stages-and-services.md §7](stages-and-services.md) — deferred lighting design
- UE5 reference: `RenderLights` / `RenderDeferredLighting` families

### 1.4 Required Invariants For This Module

This module must preserve the following invariants from
[architecture.md §6.3.1](architecture.md):

- stage 12 is dispatched by `SceneRenderer` through `LightingService`
- the deferred-light shader family belongs to the Lighting domain
- scene-texture access flows through published `ViewFrameBindings` →
  `SceneTextureBindings`; no local binding synthesis is allowed

## 2. Interface Contracts

`LightingService::RenderDeferredLighting` receives the current render context,
command recorder, SceneTextures, immutable frame selection and one
`DeferredShadowInputs`: the view's shadow data, null when the view published
none, and the shadow surfaces by light kind. Its boolean result propagates
recording failure. The service owns publication; `DeferredLightPass` owns the
constants of the view, the pipeline and the dispatch.

Each recording publishes one `DeferredLightingPassConstants`: the pixels that
the view covers, its viewport, and which kinds of lights the view mode wants.
Light records, cells, per-view bindings and shadow references retain their
published frame/view identity until GPU use completes. The exact interface and
lifetimes are defined by the
[service contract](lighting-service.md#2-canonical-data-and-interfaces) and
[GPU ABI](lighting-gpu-abi.md).

## 3. One pass for all lights

`DeferredLightingCS` works in groups of 8 x 8 pixels. For each pixel it:

1. reads the depth, and stops where nothing was drawn;
2. reads the surface once, and stops where it is unlit: the base pass has
   already written its base color and its emission;
3. prepares what is the same for all lights;
4. adds the directional lights, in a loop;
5. looks up its cell, and adds the lights of its list, in a loop;
6. multiplies by the pre-exposure once, reads the scene color, adds, and writes.

No light has geometry, so the place of the camera, the projection and the size
of a source are no special cases. The CPU gives the same commands for any number
of lights. Without lights, or in a view mode that wants none, nothing is
recorded.

## 4. Data Flow and Dependencies

### 4.1 Inputs

| Source                                                   | Data                                                  | Purpose                                                |
| -------------------------------------------------------- | ----------------------------------------------------- | ------------------------------------------------------ |
| Published `SceneTextureBindings` via `ViewFrameBindings` | GBufferNormal/Material/BaseColor/CustomData (SRV)     | Material data for BRDF evaluation                      |
| Published `SceneTextureBindings` via `ViewFrameBindings` | SceneDepth (SRV)                                      | Position reconstruction                                |
| SceneTextures                                            | SceneColor (UAV)                                      | Read, added to, and written                            |
| `LightingFrameBindings`                                  | Records of the lights, cells and their lists          | What lights the pixel                                  |
| `ViewConstants.hlsli` globals                            | `view_matrix`, `projection_matrix`, `camera_position` | View-space transforms and camera data                  |
| Root constants                                           | `g_PassConstantsIndex`                                | Selects the constants of the view in the bindless heap |

### 4.2 Outputs

| Product    | Target                         | Blend Mode                      |
| ---------- | ------------------------------ | ------------------------------- |
| SceneColor | SceneTextures::GetSceneColor() | Added in the shader, alpha kept |

### 4.3 SceneTextures State

```text
Before stage 12:
  GBufferNormal/Material/BaseColor/CustomData = SRV (readable, from stage 10 transition)
  SceneColor    = contains emissive from BasePass (stage 9)
  SceneDepth    = SRV (readable)

After stage 12:
  GBufferNormal/Material/BaseColor/CustomData = SRV (unchanged)
  SceneColor    = emissive + direct lighting accumulated
```

A compute shader reads the scene color before it writes it, in both of its
formats. In Direct3D 12 this is `TypedUAVLoadAdditionalFormats`, which is one of
the [requirements](../../src/Oxygen/Graphics/README.md) of a device.

## 5. Shader Contracts

### 5.1 Directional lights

`AccumulateDirectionalLights` in `DeferredLighting.hlsl` loops over
`LightingFrameBindings.directional_count`, with each source's indexed shadow
visibility, atmosphere transport and illuminance. The view modes that show one
term of these lights are variants of the shader, which replace the sum here.

### 5.2 Point and spot lights

`AccumulateLocalLights` in `LocalLights.hlsli` is the loop over the lights of a
cell, for opaque and for transparent surfaces. For each light, the cheapest test
comes first:

1. `PrepareLocalEmitterInput` computes the direction to the center, the inverse
   distance and the attenuation by range and cone, and rejects a light that does
   not reach the place.
2. A light behind the horizon of the surface is rejected.
3. `ComputeLocalLightVisibility` reads the shadow map of the light, and traces
   its contact shadow only where the map leaves light.
4. `EvaluatePreparedLocalEmitterLobes` evaluates the response of the surface.

There is no runtime quadrature or shadow lookup inside a source-sampling loop.
Ordinary spots use projected shadow records; points and 90-degree soft spots use
cube records. Source radius changes the analytic diffuse/specular response
without expanding range or cone support.

### 5.3 Shared helpers and data

`DeferredShadingCommon.hlsli` owns deferred surface reconstruction and material
decoding. `FiniteEmitter.hlsli` and `LocalLightAttenuation.hlsli` evaluate the
sources. `Shared/BRDFCommon.hlsli` owns the shared direct/indirect BRDF and
compact energy lookup. View transforms and perspective/orthographic view
directions use the standard Vortex view contract.

## 8. Stage Integration

### 8.1 Dispatch Contract

SceneRenderer dispatches stage 12 through `LightingService` after establishing
the current view and published products in `RenderContext`.

### 8.2 Null-Safe Behavior

If there is no light, or the view mode wants none, the pass records nothing.
SceneColor retains the existing emissive contribution from BasePass.

### 8.3 Capability Gate

Requires `kDeferredShading` + `kLightingData`. If capabilities are absent, stage
12 is skipped.

## 9. Resource Management

### 9.1 GPU resources

| Resource              | Lifetime and ownership                                                                    |
| --------------------- | ----------------------------------------------------------------------------------------- |
| Constants of the view | One transient record per recording; retained through GPU completion                       |
| Pipelines             | Cached, one for the picture and one for each view mode that shows a term                  |
| Energy LUT            | One immutable 32x32 RG32F texture shared across views through LightingService publication |

### 9.2 Performance considerations

A pixel is reconstructed and prepared once, however many lights it has, and its
light is rounded once. Range, cone and horizon are tested before shadows, and
shadows before the BRDF. The cost follows the number of lights that reach a
pixel, not the number of lights in the scene.

The
[PBR rationale](physically-based-rendering.md#design-tradeoffs-and-rejected-alternatives)
explains the approximation and LUT choices. The
[benchmark results](../../src/Oxygen/Vortex/Benchmarks/results.md#many-lights)
have the measured improvements. Lights are found through clusters, as
[D7](lighting-decisions.md#d7--how-lights-are-found) decides.

### 9.3 Compared with Unreal Engine 5.7

Read in the source of version 5.7.4 (change 51494982).

| Subject                  | Unreal Engine 5.7.4                                                                                                                                                                                 | Oxygen                                                                                                       |
| ------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------ |
| Batching deferred lights | `LightRendering.cpp:1380-1400` leaves out lights with features it does not support. `DeferredShadingRenderer.cpp:2257-2259` needs virtual shadow maps, projected in one pass, for a shadowed light. | All lights are in one pass, with their conventional shadows, which it reads for each light of the cell.      |
| Shader variants          | `LightRendering.cpp:905-936` has variants for each feature and source shape.                                                                                                                        | One shader for all, with a branch for the kind of a light and one for a source with a size.                  |
| Point shadows            | `ShadowProjectionCommon.ush:153-237` compares in hardware on a cube.                                                                                                                                | The same method since the [hardware filter](point-shadow-filtering.md).                                      |
| Depth of point shadows   | The cube compares projected depth and scales its bias by clip W. `ShadowRendering.cpp:83-92,1876-1881` derives the bias from 0.02 and the resolution.                                               | The same, with the bias scaled by the near plane, because Oxygen counts in metres and Unreal in centimetres. |
| Depth of spot shadows    | `ShadowDepthPixelShader.usf:97-103` writes linear depth.                                                                                                                                            | Linear reversed depth along the axis of the spot. Do not apply the cube's rule to it.                        |

A constant copied from Unreal needs its unit and its depth format checked. The
same name is not enough.

## 10. Testability Approach

1. **Single directional light:** Render a white sphere on gray plane with one
   white directional light. Verify SceneColor shows correct diffuse+specular
   shading. Compare the shared model with independent diffuse/specular
   references.
2. **Range of a point light:** Place a point light with small range. Verify that
   pixels outside the light range show zero lighting contribution (only
   emissive).
3. **Multi-light accumulation:** Add 3 colored lights (red, green, blue). Verify
   additive accumulation produces expected color mixing.
4. **RenderDoc validation:** Inspect SceneColor after stage 12. Verify correct
   light accumulation and no banding.
