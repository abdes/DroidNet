# VX-VIEW-03 — Camera-relative rendering

- **Purpose:** Deliver
  [camera-relative rendering](../design/proposals/camera-relative-rendering/README.md):
  [#58](https://github.com/abdes/DroidNet/issues/58).
- **Status:** Planned. S1 is next.
- **Reviewed:** Not yet

Every Vortex position is absolute float; this milestone moves the renderer to
translated world space. Decisions recorded; S1–S9 remain. Part of V0.1.
Evidence: gates in
[camera-relative-rendering.md §13](../design/proposals/camera-relative-rendering/README.md#13-validation-gates).

The design owns the numeric model, every layout and every gate:
[camera-relative-rendering.md](../design/proposals/camera-relative-rendering/README.md).
This plan owns only order, files, tests, owner actions and status. Paths are
relative to `projects/Oxygen.Engine/src/Oxygen/`; shaders are under
`Graphics/Direct3D12/Shaders/Vortex/`.

## Decisions

Decided 2026-10-12, with CR-D3 and CR-D10 revised 2026-10-28; rationale in
[LLD §2](../design/proposals/camera-relative-rendering/README.md#2-decisions).

| Decision | Topic                       | Value                                                                                                                     | Status  |
| -------- | --------------------------- | ------------------------------------------------------------------------------------------------------------------------- | ------- |
| CR-D1    | Transform encoding          | 64-byte `WorldTransform`, view-independent, translated in the vertex shader                                               | decided |
| CR-D2    | View origin                 | Eye position per view; own origin per shadow map                                                                          | decided |
| CR-D3    | CPU precision               | Double for views and records; the scene becomes double in V0.1 through [#49](https://github.com/abdes/DroidNet/issues/49) | decided |
| CR-D4    | Record rule                 | Per-view records CPU-translated; shared records GPU-translated                                                            | decided |
| CR-D5    | Shadow numeric domain       | Shadow origin in records; receivers add `O_view − O_shadow`; fitted cascades snap with CPU texel-phase remainders         | decided |
| CR-D6    | Absolute-position consumers | CPU-translated parameters or double-float helpers only                                                                    | decided |
| CR-D7    | View ABI                    | No absolute fields; no dual path                                                                                          | decided |
| CR-D8    | Previous frame              | Previous origin; double-built reprojection; history holds previous only                                                   | decided |
| CR-D9    | Migration                   | One family per slice at origin zero, then the origin switch                                                               | decided |
| CR-D10   | Schedule                    | In V0.1, with the double scene (abdes/DroidNet#49), on the VX-GPU-01 contracts; before VX-POST-02 and VX-SHADOW-01        | decided |

## Inventory

Every spatial value is 32-bit float and absolute; there is no double-precision
position in Scene, Core or Vortex. C++ paths are under `src/Oxygen/`; shader
paths are under the Vortex shader root.

| Area                 | Facts                                                                                                                                                                                                                                                                                                                                                                   |
| -------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Scene                | `Scene/Detail/TransformComponent.h:53-55, 200` uses `glm::vec3`, `glm::quat` and `glm::mat4`.                                                                                                                                                                                                                                                                           |
| Transform upload     | `Vortex/ScenePrep/SceneStages.cpp` → `Vortex/ScenePrep/ShapeRows.h` → `Vortex/Passes/RowWritePass.cpp`: an absolute `float4x4` place, the last place and the normals of each shape, once for the scene. Shaders load them with `TryLoadShapeRow`.                                                                                                                       |
| View constants       | Schema entry `ViewConstantsGpuData` (`Vortex/Meta/ShaderContracts.yaml:41-69`, 256 B at `b1`): absolute `view_matrix`, `inverse_view_projection_matrix`, `camera_position`; built in float by `Vortex/Types/ViewConstants.h:158-172`, `Vortex/Renderer.cpp:3812-3820` and `Core/Types/ResolvedView.cpp:42-53`.                                                          |
| View history         | `ViewHistoryFrameBindings` (`ShaderContracts.yaml:116-124`) has no origin and keeps three current fields no shader reads (stable projection, jitter, view rect). `BasePassVelocityAux.hlsl:118-121` substitutes the current clip position when history is invalid.                                                                                                      |
| Mesh vertex shaders  | 6 entry points (`BasePassGBuffer`, `BasePassVelocityAux`, `DepthPrepass`, `ForwardMesh_VS`, `DirectionalShadowDepth`, `ContactShadowCasterDepth`) used by about 11 pipelines, including selection outline and view pick (`DepthPrepass`). Previous positions and the shadow and forward clip transforms are hand-written beside `Contracts/Draw/MeshPosition.hlsli`.    |
| Depth reconstruction | 11 live shader files call `Shared/PositionReconstruction.hlsli`, more through `DeferredShadingCommon.hlsli`; 4 are unfinished VSM shaders. Conventional receivers reconstruct in `Services/Shadows/Conventional/ShadowReceiverCommon.hlsli:85-87`. CPU: `Vortex/Passes/ViewPickPass.cpp:266, 407`, `CascadeShadowSetup.cpp:83-87`.                                      |
| Lights               | `LightEvaluationRecords.cpp` writes the absolute `position_ws` of a light into its row, once for all views, and only when it changes; `SpatialLightGrid.hlsl` has an absolute view matrix. There is no volume for a light.                                                                                                                                              |
| Shadows              | `CascadeShadowSetup.cpp:128-143, 276-323` snaps in absolute float; the GPU fit snaps again against the float `light_space_origin` (`ConventionalShadowReceiverAnalysis.hlsl:180-185`). Local records carry absolute `light_view_projection` and `shadow_origin_ws`; `HasSameShadowDepth` compares the places of lights in absolute float (`LocalShadowProjection.cpp`). |
| Environment          | `AtmosphereView.cpp:138-202` and `LocalFogVolumeState.cpp:127-154` already translate, in float, from the absolute camera position (`EnvironmentLightingService.cpp:483-490`); height fog uses the absolute camera height (`HeightFog.hlsli:57-107`); local fog tiled culling takes world-space frustum planes.                                                          |
| Materials and editor | `ForwardMaterialEval.hlsli:34-56` stable grid; `GroundGridPass.cpp:323-434` (the only positional double math, `dvec2`); `ViewOverlay.hlsl`, `GpuDebugDraw.hlsl` take absolute positions.                                                                                                                                                                                |
| Hand-written records | Not in the schema: `LightGridPassConstants`, `ForwardLocalLightRecord`, `EnvironmentViewData`, `GroundGridPassConstants`, local fog instances, `IblSkySnapshot`.                                                                                                                                                                                                        |

## Only for this work

- **The view origin stays at zero until S8.** Slices S2 to S7 run with it forced
  to zero, and pass gate G1 against the slice before.
- A hand-written record that a slice changes moves into the generated schema in
  that slice.
- The documents that change with the code are in
  [section 14 of the design](../design/proposals/camera-relative-rendering/README.md#14-owner-documents).

## Slices

| Slice | Scope                                             | Depends on | Status      |
| ----- | ------------------------------------------------- | ---------- | ----------- |
| S0    | Decisions                                         | —          | `validated` |
| S1    | Double view construction and double-float library | S0         | `planned`   |
| S2    | View ABI and depth reconstruction                 | S1         | `planned`   |
| S3    | World transforms, mesh shaders and culling        | S2         | `planned`   |
| S4    | Lighting records                                  | S2         | `planned`   |
| S5    | Shadows                                           | S3         | `planned`   |
| S6    | Environment                                       | S2         | `planned`   |
| S7    | Materials, editor and debug primitives            | S3         | `planned`   |
| S8    | Origin switch and precision gates                 | S3–S7      | `planned`   |
| S9    | Closeout                                          | S8         | `planned`   |

### S0 — Decisions

- [x] Decide CR-D1–CR-D10 (2026-10-12).
- [x] Record them in the LLD, this plan, the roadmap, PLAN and the dependent
      plans (VX-POST-02, VX-SHADOW-01).

### S1 — Double view construction and double-float library

Design: LLD §3, §4, §5.4.

- [ ] `Core/Types/ResolvedView.{h,cpp}`: double view origin; translated, stable
      and inverse matrices built in double; float conversion once.
- [ ] `Vortex/SceneCameraViewResolver.cpp`: rotation-only view; the eye is the
      origin. The origin is forced to zero until S8.
- [ ] `Shared/DoubleFloat.hlsli` with every §5.4 function, `precise` throughout.
- [ ] Schema entries for `WorldTransform` and the new `ViewConstants` and
      `ViewHistoryFrameBindings` layouts, in a separate schema file entry with
      `Next`-suffixed names so `b1` keeps emitting the current cbuffer; S2
      replaces the current entries and drops the suffix.
- [ ] **Tests.** CPU: matrix construction against a double reference at 0 / 10
      km / 100 km. GPU: each double-float function against a CPU double
      reference (G7).

### S2 — View ABI and depth reconstruction

Design: LLD §5.2, §5.3, §6, §8.

- [ ] `ViewConstants` and `ViewHistoryFrameBindings` switch to the new layouts;
      `Renderer.cpp`, `Vortex/Types/ViewConstants.h` and
      `PreviousViewHistoryCache` (`CurrentState` stores the double origin) build
      them from `ResolvedView`. The unread current history fields go;
      `BasePassVelocityAux.hlsl` branches on the validity flag instead of
      substituting current values.
- [ ] `Shared/PositionReconstruction.hlsli` reconstructs `T`; migrate all
      reconstruction sites and view-vector sites in one change (deferred
      lighting, IBL, fog, sky, atmosphere, local fog, volumetric fog, debug
      views, forward debug, `ForwardMaterialEval`).
- [ ] Non-camera inputs records that carry view matrices take the translated
      forms and their origin (LLD §5.5): light grid, receiver fit
      (`ShadowReceiverFitInputs`, built at `SceneRenderer.cpp:2059-2069`) and
      mask, occlusion culling, local fog tiled culling, camera aerial
      perspective, LUT and capture passes.
- [ ] `SpatialLightGrid`, `ContactShadow.hlsli` and the shadow cascade depth
      selection use `translated_world_to_view`.
- [ ] Volumetric fog reprojects with `translated_world_to_previous_clip`.
- [ ] **Tests.** G1 against S1 on the standard scenes; CPU test that history
      records carry the previous origin and are invalidated by a discontinuity.

### S3 — World transforms, mesh shaders and culling

Design: LLD §5.1, §5.5, §5.6, §8.

- [ ] `ShapeRow` (`Vortex/Meta/ShaderContracts.yaml`): `WorldTransform` for the
      place and the last place. `RowWrite.hlsl`, which writes the rows and makes
      the last place and the normals, follows.
- [ ] The shared mesh-position helper (`MeshPosition.hlsli`) takes
      `WorldTransform`, the world-space offsets and a double-float origin; all
      six vertex shaders compute current and previous positions through it.
      `TryLoadShapeRow` gives `WorldTransform`; the receiver fit's translucent
      boxes (`ShadowReceiverCommon.hlsli:110-138`) read it.
- [ ] Contact-shadow caster inputs record: camera origin and translated
      matrices.
- [ ] `OcclusionCull.hlsl` and `DrawCullPass.cpp`: translated clip matrix
      (`OcclusionModule.cpp:245-252`); world-space boxes translated with
      `DFSubtractDemote`; draw-bound debug boxes in `T`.
- [ ] `Vortex/ScenePrep/ShownLods.cpp` and `ViewDraws.cpp`: LOD and sort
      distances in translated space, computed in double.
- [ ] **Tests.** G1; a CPU visibility test at 100 km comparing translated and
      double reference culling.

### S4 — Lighting records

Design: LLD §4, §6.

- [ ] `LightEvaluationRecords.cpp`: the place of a light stays absolute, in the
      two parts that it needs to be exact. The record has 12 bytes that nobody
      uses for the second part. The GPU subtracts the camera.
- [ ] `LightGridBuilder.cpp:220`, `SpatialLightGrid.cpp:411-420`,
      `LocalShadowQuality.h:69`, `ShadowEligibility.h:31`: CPU light tests in
      translated space.
- [ ] `LocalLights.hlsli`, which all who shade use, and `SpatialLightGrid.hlsl`
      translate the place of a light.
- [ ] `LightGridPassConstants` and `ForwardLocalLightRecord` move into the
      schema.
- [ ] **Tests.** G1; light record unit tests at 100 km.

### S5 — Shadows

Design: LLD §7.

- [ ] `CascadeShadowSetup.cpp`, `LocalShadowProjection.cpp`: shadow origins and
      matrices in double; cascade snapping in double absolute light space; the
      four texel-phase remainders computed in double into the cascade record.
- [ ] Shadow records carry `shadow_translated_to_clip` and a double-float
      origin; the shadow pass inputs record carries the origin for raster and
      the light position relative to it (`ShadowDepthPass.cpp`,
      `CascadeShadowPass.cpp`).
- [ ] `LocalShadowProjection.cpp`: `HasSameShadowDepth` compares `O_s`, and
      `LightReach` finds lights from it.
- [ ] `DirectionalShadowCommon.hlsli`: cascade, spot and point receivers
      translate with `DFDifferenceDemote`.
- [ ] `ConventionalShadowReceiverAnalysis.hlsl` fits in `T_s` and snaps with the
      texel-phase remainders (LLD §7); `light_space_origin` is removed; the
      fitted `ShadowCascadeBinding` records hold `shadow_translated_to_clip`.
- [ ] **Tests.** G1; cross-view shadow sharing still matches (EX07 tests);
      snapping stability at 100 km for every fit step `k`: the snapped grid
      matches a CPU double reference and does not move under camera motion.

### S6 — Environment

Design: LLD §9.

- [ ] `AtmosphereView.cpp` and its caller `EnvironmentLightingService.cpp`:
      translated planet center and altitude in double; remove the absolute
      planet-center field. Camera aerial perspective takes the camera position
      relative to the planet center.
- [ ] Height fog and volumetric fog: translated fog heights from the CPU.
- [ ] `LocalFogVolumeState.cpp`: translated culling spheres;
      `LocalFogVolumeTiledCullingPass.cpp`: translated frustum planes.
- [ ] Sky capture views use the capture origin (`CapturedSkySource.cpp`,
      `IblGpuProcessor.cpp`, `IblProcessing.hlsl`).
- [ ] `EnvironmentViewData`, local fog instances and `IblSkySnapshot` move into
      the schema.
- [ ] **Tests.** G1; fog and atmosphere unit tests for translated heights at
      high altitude.

### S7 — Materials, editor and debug primitives

Design: LLD §9.

- [ ] Material contract: translated world position by default;
      `GetAbsoluteWorldPosition()` as double-float.
- [ ] `ForwardMaterialEval.hlsli`: `MakeStableGridPlane` with `DFPeriodic`.
- [ ] `GroundGridPass.cpp`, `GroundGrid.hlsl`: double origin, translated
      matrices; `GroundGridPassConstants` moves into the schema.
- [ ] `ViewOverlay`, CPU-built debug geometry: translated per view on the CPU.
      GPU debug primitives (`GpuDebug.hlsli`, `GpuDebugView.hlsli`) are emitted
      in `T`.
- [ ] `ViewPickPass.cpp`: unprojection in double, absolute result.
- [ ] **Tests.** G1; G8; procedural-grid stability test at 100 km.

### S8 — Origin switch and precision gates

Design: LLD §11, §13.

- [ ] Set each view's origin to its eye position.
- [ ] Precision debug view (`frac(T × 1000)`).
- [ ] ARCHITECTURE: the numeric-domain invariant.
- [ ] **Tests.** G2, G3, G4, G5, G6 (schema check).
- [ ] **Owner.** Editor scene at 10 km and 100 km offsets: camera motion,
      shadows, fog and the ground grid are stable.

### S9 — Closeout

- [ ] Owner documents current per LLD §14; `CheckDocumentation.py` passes; the
      roadmap updated.
- [ ] Remove the VX-VIEW-03 line from the roadmap; VX-POST-02 can start.
