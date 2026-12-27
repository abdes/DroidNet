# Vortex RenderDoc Toolkit

This directory contains Vortex-specific capture analysis and probe scripts.

`AnalyzeRenderDocIblProducts.py` checks the constant-cube producer fixture:
dispatch order, six faces/eight mips, SH and final metadata.
`-PassName IblSurface` checks the shared evaluator and BRDF lookup in its
controlled native material fixture. The
[sky lighting checks](#sky-lighting-checks) have the capture and replay
commands.

`SummarizeIblUpdate.py <run-directory>` checks matching CPU/GPU sample windows
and reports atmosphere LUT plus IBL producer interval unions. Use
`IblUpdateBenchmark.DISABLED_ScheduledSunUpdates` for incremental runtime
updates or `DISABLED_AuthoringSunUpdates` for immediate authoring. The summary
checks their cost/latency gates and reports first-use wall time, producer GPU
work (including BRDF upload), and GPU queue span separately. The original
`DISABLED_CapturedSunUpdates` remains a direct-producer diagnostic. Set
`OXYGEN_IBL_TIMING_OUTPUT` to a new absolute directory and enable disabled
tests. These isolated workloads use the existing timing helpers; matched scene
runs qualify integrated performance.

`DISABLED_SpecifiedCubeUpdates` reports size scaling through the same benchmark
and summary tool. Set `OXYGEN_IBL_FACE_SIZE` to 64, 128, 256 or 512 and use a
new output directory per process. Each run measures 1,800 immediate updates
after 120 warmup frames at 60 Hz, with product storage snapshots and final GPU
metadata validation. It reports size/cost scaling; the capture performance gates
remain at the specified 128-face reference.

## Exposure checks

Run them from `projects/Oxygen.Engine`. The arithmetic and format audit needs no
GPU:

```powershell
python tools/vortex/audit_exposure_contract.py --output out/build-ninja/analysis/vortex/exposure-lightbench/contract-audit
```

The independent reference, then the real exposure pass on known inputs:

```powershell
python tools/vortex/exposure_reference.py
./out/build-ninja/bin/Debug/Oxygen.Vortex.Exposure.Tests.exe
```

A capture of the meter with a locked exposure, and its analysis:

```powershell
./out/build-ninja/bin/Debug/Oxygen.Examples.VortexBasic.exe --validation-scene exposure-locked --validation-exposure-ev=160 --frames 20 --fps 10 --vsync false --debug-layer true --capture-provider renderdoc --capture-load search --capture-from-frame 10 --capture-frame-count 1 --capture-output out/build-ninja/analysis/vortex/exposure-lightbench/metering/locked-meter -v=-1
./tools/shadows/Invoke-RenderDocUiAnalysis.ps1 -CapturePath out/build-ninja/analysis/vortex/exposure-lightbench/metering/locked-meter_capture.rdc -UiScriptPath tools/vortex/AnalyzeRenderDocExposureMeter.py -PassName Auto160 -ReportPath out/build-ninja/analysis/vortex/exposure-lightbench/metering/locked-meter-analysis.txt -AnalysisTimeoutSeconds 60
```

Several views at once:

```powershell
./tools/vortex/Run-VortexMultiViewValidation.ps1 -Output out/build-ninja/analysis/vortex/exposure-lightbench/multiview -Frame 5 -RunFrames 65 -Fps 30 -BuildJobs 4
```

## Sky lighting checks

### Lookup textures

From the engine directory in a Visual Studio developer shell, build and run
`Oxygen.Vortex.UploadCoordinator.Tests`, `Oxygen.Vortex.UploadPlanner.Tests`,
`Oxygen.Vortex.LightingService.Tests`, `Oxygen.Vortex.Exposure.Tests` and
`Oxygen.Vortex.LightingGpuAbi.Tests` in Debug and Release with the normal
`cmake --build out/build-ninja --config <configuration> --target <targets>`. Run
the first three suites in full; Exposure filter `ExposureGpuTest.Immutable*Lut*`
covers the six native checks. LightingGpuAbi filters `IblBrdfLookupTest.*`,
`IblConvolutionGpuTest.BrdfLookupIsSharedAndRequiredByGenerations`,
`IblConvolutionGpuTest.SurfaceRecordingRetainsBrdfAfterCacheAndProductRelease`
and `LightingGpuAbiTest.IblBrdfNativeUnormSamplingHasNoSecondRemap` cover the
four consumer checks (join with `:`).

For exact-texel captures, put RenderDoc on `PATH`, set `OXYGEN_EXPOSURE_CAPTURE`
to an absolute prefix under `out/`, and run Exposure filter
`ExposureGpuTest.ImmutableIblLutPreservesEveryTexelAfterOwnerRelease` or
`ExposureGpuTest.ImmutableEnergyLutPreservesEveryBitAfterServiceRelease`. The
same capture hook with
`IblSurfaceGpuTest.ImagesAgreeAcrossPublishedAndOffscreenPaths` runs the
144-case image matrix. Replay captures serially with
`tools/shadows/Invoke-RenderDocUiAnalysis.ps1`,
`-UiScriptPath tools/vortex/AnalyzeRenderDocImmutableLut.py` and the matching
`-PassName` documented in that analyzer. Supply absolute capture/report paths;
keep generated output under ignored `out/`. Native readback checks texel
contents; use production deferred, forward and translucent modes to inspect
consumer reads.

### Products, captures and timing

For specified-size scaling, use
`IblUpdateBenchmark.DISABLED_SpecifiedCubeUpdates` with `OXYGEN_IBL_FACE_SIZE`
set to 64, 128, 256 or 512 and a fresh `OXYGEN_IBL_TIMING_OUTPUT` directory per
process. Use the same summary tool below, and run the four one after the other.

For the isolated timing workload, build `Oxygen.Vortex.Exposure.Benchmarks` in
Release. Set `OXYGEN_IBL_STABLE_POWER=1` (Windows Developer Mode required) and
`OXYGEN_IBL_TIMING_OUTPUT` to a new directory, then run the binary with
`--gtest_also_run_disabled_tests`
`--gtest_filter=IblUpdateBenchmark.DISABLED_CapturedSunUpdates -v=-1`. Run
`tools/vortex/SummarizeIblUpdate.py <run-directory>` for CPU/GPU window checks
and update interval unions. For Tracy attribution use the same target in
`out/build-tracy-ninja`, activate its generated Release Conan runtime
environment, and start `tracy-capture -a 127.0.0.1 -o <trace>` before the
binary. `tracy-csvexport -g <trace>` exports the per-dispatch GPU events.

Use `--gtest_filter=IblUpdateBenchmark.DISABLED_ScheduledSunUpdates` for the
automatic runtime workload. Its CSV also records source age, candidate
completion and feedback sample count; the summary reports the unchanged
cost/latency gates. Use a fresh output directory for each measurement.

From the repository root in a Visual Studio developer shell:

```powershell
cmake --build projects/Oxygen.Engine/out/build-ninja --config Release --target Oxygen.Vortex.LightingGpuAbi.Tests Oxygen.Vortex.EnvironmentLightingService.Tests --parallel 8
& projects/Oxygen.Engine/out/build-ninja/bin/Release/Oxygen.Vortex.LightingGpuAbi.Tests.exe '--gtest_filter=*Ibl*'
& projects/Oxygen.Engine/out/build-ninja/bin/Release/Oxygen.Vortex.EnvironmentLightingService.Tests.exe
```

For fog and sky, also build `Oxygen.Vortex.Exposure.Tests` and run its
`--gtest_filter=*Fog*:*Sky*` subset. Run LightingGpuAbi with
`--gtest_filter=*Ibl*:*HeightFog*`. To reproduce the visible-fog capture, set
`OXYGEN_EXPOSURE_CAPTURE` to an absolute capture prefix and run
`--gtest_filter=*FogOnlySky*`; replay with the existing wrapper and
`tools/vortex/AnalyzeRenderDocSkyHeightFog.py`, pass name `SkyHeightFog`.

For the capture adapter, run LightingGpuAbi test filter `*CapturedFogProduces*`
with `OXYGEN_IBL_CAPTURE` set. Replay that capture with
`tools/vortex/AnalyzeRenderDocIblProducts.py`, pass name `IblFogCapture`.

For the atmosphere source, run Exposure test filter `*CapturedAtmosphereUses*`
with `OXYGEN_EXPOSURE_CAPTURE` set. Replay with
`tools/vortex/AnalyzeRenderDocCapturedSky.py`, pass name `CapturedSky`.

To capture and replay the constant-cube producer test:

```powershell
$env:OXYGEN_IBL_CAPTURE = 'H:/projects/DroidNet/projects/Oxygen.Engine/out/build-ninja/ibl-capture/constant'
& projects/Oxygen.Engine/out/build-ninja/bin/Release/Oxygen.Vortex.LightingGpuAbi.Tests.exe '--gtest_filter=IblConvolutionGpuTest.ConstantCubePreservesEveryFaceAndMip'
Remove-Item Env:OXYGEN_IBL_CAPTURE
& projects/Oxygen.Engine/tools/shadows/Invoke-RenderDocUiAnalysis.ps1 -CapturePath out/build-ninja/ibl-capture/constant_capture.rdc -UiScriptPath tools/vortex/AnalyzeRenderDocIblProducts.py -PassName IblProducts -ReportPath out/build-ninja/ibl-capture/products.txt
```

For the surface capture, use the same commands with test filter
`IblConvolutionGpuTest.SurfaceEvaluationMatchesDiffuseAndSplitSumReference` and
analyzer `-PassName IblSurface`. Set `OXYGEN_IBL_IMAGE` to an absolute `.pfm`
path when running
`IblConvolutionGpuTest.OffscreenDielectricAndMetalRoughnessImage` to export the
linear samples.

### Capture and editor checks

Run the capture checks with Release tests
`ExposureGpuTest.CapturedAtmosphereUsesGlobalAnchorAndIgnoresViewExposure`
(`OXYGEN_EXPOSURE_CAPTURE`) and
`IblConvolutionGpuTest.MultiFrameJobPublishesOnlyCompleteProducts`
(`OXYGEN_IBL_CAPTURE`). Set each variable to an absolute prefix under ignored
`out/`, then replay with `tools/shadows/Invoke-RenderDocUiAnalysis.ps1` and
`AnalyzeRenderDocCapturedSky.py` / `AnalyzeRenderDocIblJobs.py` respectively.
For the editor, build the app, Interop native tests and WorldEditor UI tests
with `MSBuild.exe /m`; run `EnvironmentCommandCliTests` and the UI cases
`CapturedSkyInspectorHistoryReopenAndViewRecreationUseCurrentProducts` and
`PublicationPauseThenViewportDestructionKeepsNativeFrameAlive` using VS VSTest.
DemoShell uses `OXYGEN_UI_TEST_FILTER` and `OXYGEN_UI_TEST_SETTINGS` to select
the widget case and isolated settings. Captures, logs and test results stay in
`out/`.

### Cubemap geometry

Reproduce geometry with LightingGpuAbi filter
`LightingGpuAbiTest.CubemapGeometry*`; product filters are
`IblConvolutionGpuTest.ConstantCubePreservesEveryFaceAndMip`,
`IblConvolutionGpuTest.DirectionalCubeMatchesAnalyticDiffuseInOxygenAxes`,
`*Rotation*` and `*Hemisphere*`. Run Exposure filter
`IblSurfaceGpuTest.ImagesAgreeAcrossPublishedAndOffscreenPaths` for images. For
shader identity, compare the `DXIL` chunks in ShaderBake's per-request module
artifacts from normal Release builds of the baseline and this extraction. Keep
generated artifacts in ignored `out/`.

### Atmosphere and fog

Reproduce correctness with Exposure filter
`*Fog*:ExposureGpuTest.VolumetricPhaseScattersTowardEachAtmosphereLight`. For
timing, run `ExposureProfilingOverheadTest.DISABLED_ReleaseMixedBaseline` with
`OXYGEN_EXPOSURE_BASELINE_CASE=M01`, `OXYGEN_EXPOSURE_BASELINE_FRAMES=12000` and
a fresh `OXYGEN_EXPOSURE_BASELINE_RUN`; then run
`IblSceneBenchmark.DISABLED_Authoring` with a fresh `OXYGEN_IBL_TIMING_OUTPUT`.
Both use the Release Exposure.Benchmarks executable and
`--gtest_also_run_disabled_tests`. Keep generated files under ignored `out/`.

## Proof Automation Contract

Vortex proof wrappers must fail fast and must not claim proof from a failed
baseline stage. Use `VortexProofCommon.ps1` for M05A-owned or touched wrappers:

- `Invoke-VortexProofStep` propagates native command exit codes as terminating
  errors.
- `Invoke-VortexPowerShellProofScript` runs dependent PowerShell proof stages
  sequentially and stops on the first failure.
- `Invoke-VortexRenderDocAnalysis` routes RenderDoc UI replay through
  `tools/shadows/Invoke-RenderDocUiAnalysis.ps1`, preserving the shared
  RenderDoc UI automation lock and explicit `analysis_result=success` report
  check.
- `Read-VortexProofReportMap`, `Assert-VortexProofReportStatus`, and
  `Assert-VortexProofReportValues` provide small schema-like checks for
  key/value proof reports.

The diagnostics capture manifest emitted by the runtime is the stable handoff
artifact for newer diagnostics-aware tools. Analyzer scripts may consume it as
context, but wrappers must still verify analyzer report verdicts before
recording proof.

## Durable VortexBasic Validation Path

- `Run-VortexBasicRuntimeValidation.ps1`
  - supported one-command VortexBasic validation entrypoint
  - builds `oxygen-vortex`, `oxygen-graphics-direct3d12`, and
    `oxygen-examples-vortexbasic` in the standard `out/build-ninja` tree
  - runs a debugger-backed no-capture audit under `cdb.exe` with the D3D12 debug
    layer enabled before any RenderDoc capture is attempted
  - launches VortexBasic once with RenderDoc capture enabled
  - runs the environment proof with `--aerial-start-depth 0` and
    `--aerial-scattering-strength 1` so main-view AP changes Stage-15 atmosphere
    output in the captured frame
  - discovers the newly produced capture and feeds it into the existing proof
    wrapper

- `Assert-VortexBasicDebugLayerAudit.ps1`
  - asserts the debugger-backed no-capture D3D12 audit from the `cdb.exe`
    transcript
  - accepts `-RuntimeLogPath` for validation runs, such as RenderScene, where
    application stdout/stderr is redirected outside the debugger transcript
  - fails on breakpoint exceptions, D3D12/DXGI errors, or untriaged warnings
  - explicitly documents the shutdown `DXGI WARNING: Live IDXGIFactory ...` line
    as normal and accepted for this audit surface

- `Verify-VortexBasicRuntimeProof.ps1`
  - lower-level VortexBasic-only wrapper for existing capture + runtime log
    validation
  - the runtime log must come from a run with `-v=2`: the per-frame
    draw-metadata counts it checks are trace-level lines
  - now also requires the debugger-backed audit report from the no-capture run
  - runs both:
    - `AnalyzeRenderDocVortexBasicCapture.py` for structural/action-count checks
    - `AnalyzeRenderDocVortexBasicProducts.py` for product-correctness checks
  - then gates the combined result in `Assert-VortexBasicRuntimeProof.ps1`
  - the VTX-M04D.5 proof requires:
    - runtime CLI proof for atmosphere, height fog, local fog, volumetric fog,
      and AP controls
    - environment product publication truth for transmittance, multi-scattering,
      distant SkyLight, sky-view, camera AP, and integrated scattering
    - authored SkyLight unavailable state plus volumetric SkyLight injection
    - `stage15_sky_scene_color_changed=true`
    - `stage15_atmosphere_scene_color_changed=true`
    - `stage15_fog_scene_color_changed=true`

- `AnalyzeRenderDocVortexBasicCapture.py`
  - structural analyzer for the current VortexBasic scene/runtime shape
  - verifies Stage 3 / 9 / 12 / 15 / compositing scopes and action counts
  - `04-08` requires:
    - `stage15_sky_draw_count_match=true`
    - `stage15_atmosphere_draw_count_match=true`
    - `stage15_fog_draw_count_match=true`

- `AnalyzeRenderDocVortexBasicProducts.py`
  - product analyzer for the current VortexBasic scene/runtime shape
  - verifies that Stage 3, Stage 9, point/spot/directional Stage 12 SceneColor
    accumulation, Stage 15 sky/atmosphere/fog `SceneColor` deltas, and final
    present produce the expected non-broken outputs

## Current Local-Light Gate

The durable wrapper currently treats point/spot local lights as:

- structurally gated by `AnalyzeRenderDocVortexBasicCapture.py`
  - scope counts
  - draw counts
  - zero stencil-clear counts for the current one-pass local-light path
- product-gated in `AnalyzeRenderDocVortexBasicProducts.py`
  - `stage12_spot_scene_color_nonzero=true`
  - `stage12_point_scene_color_nonzero=true`

For the current VortexBasic scene, point and spot now use the truthful one-pass
bounded-volume Stage 12 path:

- one local-light draw per point/spot light
- zero stencil clears for those lights
- nonzero Stage 12 point/spot `SceneColor` RGB is part of the durable gate

## Stage 15 Blocker-Closing Gate

The `04-08` validator closes the environment blocker only when Stage 15 is
proven to be real instead of merely live:

- structural gate in `AnalyzeRenderDocVortexBasicCapture.py`
  - one Stage 15 scope each for sky / atmosphere / fog
  - one draw each for sky / atmosphere / fog
  - ordered Stage 15 execution between Stage 12 and compositing
- product gate in `AnalyzeRenderDocVortexBasicProducts.py`
  - `stage15_sky_scene_color_changed=true`
  - `stage15_atmosphere_scene_color_changed=true`
  - `stage15_fog_scene_color_changed=true`

If any Stage 15 pass disappears or stops changing `SceneColor`, the validator
must fail.

## Current D3D12 Debug-Layer Gate

The one-command validator now owns a distinct debugger-backed audit stage before
RenderDoc capture:

- VortexBasic is launched once under `cdb.exe` with `--capture-provider off`
- the audit fails on:
  - breakpoint exceptions
  - `D3D12 ERROR:` / `D3D12 CORRUPTION:`
  - `DXGI ERROR:`
  - any `D3D12 WARNING:` / `DXGI WARNING:` that is not explicitly triaged
- the shutdown `DXGI WARNING: Live IDXGIFactory ...` line is documented as
  normal and accepted for this audit surface

This keeps the debugger-only D3D12 validation surface real instead of pretending
that the RenderDoc capture run can own it.

## Auxiliary Probe Scripts

These scripts are intentionally preserved because they were useful for live
forensics during the Phase 03 runtime bring-up. They are not the primary
approval path, but they remain valuable microscope tools:

- `DumpRenderDocActions.py`
- `InspectRenderDocApi.py`
- `ProbeRenderDocConstantBlocks.py`
- `ProbeRenderDocDrawAction.py`
- `ProbeRenderDocPixelHistory.py`
- `ProbeRenderDocStage3DepthHistory.py`
- `ProbeRenderDocStage9ColorHistory.py`
- `ProbeRenderDocStage9State.py`
- `ProbeRenderDocTextureSampling.py`

Use `Run-VortexBasicRuntimeValidation.ps1` for the normal end-to-end validation
flow. Use `Verify-VortexBasicRuntimeProof.ps1` only when you already have a
capture and runtime log that need replay. Use the probes when a bug needs
focused inspection that the durable analyzers do not already explain.

The normal VortexBasic validation combines runtime logs, action-scope counts,
and products analysis. Capture-only product fields that RenderDoc cannot observe
reliably in this path, such as bindless SRV consumption, cached LUT dispatches,
and zero-delta Stage-15 atmosphere/local-fog samples, are emitted with
`diagnostic_products_` prefixes in the final validation report.

## Focused Volumetric Fog Proof

- `Verify-VortexBasicVolumetricProof.ps1`
  - focused VTX-M04D.4 wrapper for an existing VortexBasic capture and runtime
    log
  - runs `AnalyzeRenderDocVortexBasicVolumetric.py`
  - asserts runtime `volumetric_fog_executed=true` and
    `integrated_light_scattering_valid=true`
  - asserts the capture contains one `Vortex.Stage14.VolumetricFog` dispatch,
    one later `Vortex.Stage15.Fog` draw, and a named
    `Vortex.Environment.IntegratedLightScattering` resource bound as the
    Stage-14 compute UAV
  - asserts the Stage-15 fog draw has a captured 672-byte
    `EnvironmentStaticData` payload with a valid
    `volumetric_fog.integrated_light_scattering_srv`, enabled/valid volumetric
    flags, nonzero grid dimensions, and valid log-depth grid parameters
  - samples the captured `Vortex.Environment.IntegratedLightScattering` 3D
    resource on representative z slices and requires nonzero RGB with
    transmittance alpha in range

The broader `Run-VortexBasicRuntimeValidation.ps1` wrapper now reflects the
VTX-M04D.4 local-fog ownership split: Stage 14 local-fog tiled culling still
runs, local fog is injected into volumetric fog, and the old Stage 15 local-fog
compose draw is expected to be absent for the volumetric proof path.
`Oxygen.Examples.VortexBasic.exe` also exposes narrow proof controls for
term-variant captures: `--volumetric-local-fog false` disables local-fog
injection into the volumetric product, and `--sky-light-volumetric-scattering 0`
disables the SkyLight volumetric ambient term while preserving the rest of the
validation scene. `--volumetric-directional-shadows false` disables only the
directional shadow-map visibility multiplier inside volumetric fog so paired
captures can prove the shadow term separately from surface projected shadows.
Focused proof runs can also use `--volumetric-temporal-reprojection false` to
compare the UE-shaped temporal jitter/reprojection/history-miss path against
centered single-sample volumetric fog. Additive terms can be amplified or
isolated with `--local-fog-volumetric-max-density`,
`--local-fog-emissive-scale`, and `--volumetric-fog-emissive-scale`. The local
fog clamp defaults to 1 per metre so VortexBasic's small volume reads through
volumetric fog; pass a lower value to reproduce the engine's 0.01 default.
`Compare-VortexBasicVolumetricTermReports.ps1` compares paired reports and
requires both the runtime term gates and the expected sampled
integrated-scattering delta: positive enabled-minus-disabled increase for
additive terms, and positive disabled-minus-enabled decrease for the
`directional-shadow` term. The `temporal` term uses an absolute sampled-volume
delta because temporal reprojection is not an additive lighting contribution.

Current limitation: RenderDoc does not expose the bindless Stage-15 pixel shader
SRV read for `IntegratedLightScattering` through this analyzer, so the focused
validation report leaves `integrated_light_scattering_consumed_by_fog=false` as
a diagnostic instead of treating it as a closure gate. The accepted focused
proof for Stage-15 wiring is the captured static payload plus the fog shader
contract that samples
`ResourceDescriptorHeap[volumetric_fog.integrated_light_scattering_srv]`.

## Focused Height Fog Proof

- `Verify-VortexHeightFogProof.ps1`
  - focused VTX-M04D.2 wrapper for an existing VortexBasic or RenderScene
    capture
  - runs `AnalyzeRenderDocVortexHeightFog.py`
  - asserts one `Vortex.Stage15.Fog` draw for enabled height fog, captured
    672-byte `EnvironmentStaticData`, enabled/render-in-main-pass flags,
    positive density, valid max-opacity/min-transmittance, explicit cubemap
    unavailable state, and a nonzero Stage-15 `SceneColor` delta
  - supports `-ExpectDisabled` to assert the disabled fast path removes the
    Stage-15 fog scope/draw
  - supports `-SkipRuntimeCliCheck` for RenderScene captures that do not use the
    VortexBasic `Parsed with-height-fog option = ...` log line

The VTX-M04D.2 closure path uses paired VortexBasic enabled/disabled captures to
prove isolated height-fog pass behavior and the city-scale RenderScene capture
to prove `CityEnvironmentValidation` carries an enabled height-fog payload with
measurable Stage-15 fog contribution. Height-fog cubemap inscattering remains
explicitly deferred: the analyzer requires `CubemapUsable=false` for the current
validated path rather than treating a missing cubemap resource path as bound.

## Focused Aerial Perspective Proof

- `Verify-VortexAerialPerspectiveProof.ps1`
  - focused VTX-M04D.6 wrapper for an existing VortexBasic or RenderScene
    capture
  - runs `AnalyzeRenderDocVortexAerialPerspective.py`
  - asserts the `Vortex.Environment.AtmosphereCameraAerialPerspective` compute
    dispatch, sampled nonzero `64x64x32` camera AP volume, Stage-15 atmosphere
    draw ordering, captured `EnvironmentViewData`/`EnvironmentStaticData`, valid
    atmosphere camera-volume SRV, bindless camera-volume consumption, and
    nonzero Stage-15 atmosphere `SceneColor` delta
  - supports `-ExpectDisabled` for strength-zero paired captures where the AP
    volume still exists but Stage-15 atmosphere must not change `SceneColor`
  - supports expected AP strength/start-depth checks and runtime CLI log checks
    for VortexBasic proof runs

The VTX-M04D.6 closure path uses paired VortexBasic captures with
`--aerial-start-depth 0` and `--aerial-scattering-strength 1|0` to prove the
enabled/disabled main-view AP gate. It also uses a city-scale
`CityEnvironmentValidation` RenderScene frame-90 capture to prove authored scene
AP values (`distance_scale=1`, `start_depth=40m`, strength `1`) bind and affect
Stage-15 output. Reflection/360-view AP remains deferred to the future
reflection-capture resource path and is not part of this focused proof.

## Durable Async Validation Path

- `Run-AsyncRuntimeValidation.ps1`
  - one-command Async validation entrypoint
  - builds `oxygen-vortex`, `oxygen-graphics-direct3d12`, and
    `oxygen-examples-async` in the standard `out/build-ninja` tree
  - captures the current Vortex Async runtime into a `current/` artifact root
  - invokes `Verify-AsyncRuntimeProof.ps1` for current-capture structure and
    product validation

- `Verify-AsyncRuntimeProof.ps1`
  - lower-level Async capture validation wrapper
  - runs both:
    - `AnalyzeRenderDocAsyncCapture.py` for structural/stage-ordering checks
    - `AnalyzeRenderDocAsyncProducts.py` for product-correctness checks
  - gates the combined result in `Assert-AsyncRuntimeProof.ps1`
  - exports the inspected color/depth products and writes `async_behaviors.md`

- `AnalyzeRenderDocAsyncCapture.py`
  - structural analyzer for the Async runtime capture
  - verifies stage scopes (3, 8, 12 directional/spot, 15 sky/atmosphere/fog, 22
    tonemap), the ImGui surface layer, compositing, and stage ordering

- `AnalyzeRenderDocAsyncProducts.py`
  - product analyzer for the Async runtime capture
  - verifies nonzero depth, shadow depth, direct-light SceneColor (directional
    and spot), sky/atmosphere/fog SceneColor deltas, tonemap output, exposure
    clipping, overlay composition, and final present
  - `stage12_directional_scene_color_nonzero` and
    `stage12_spot_scene_color_nonzero` are blocking verdict keys

- `Assert-AsyncRuntimeProof.ps1`
  - final assertion gate for the Async proof
  - gates on all structural capture checks, all product checks including
    direct-light nonzero keys, exported color/depth product existence, and Stage
    22 input-bundle source contract

### Current Vortex Proof Flow

```powershell
powershell -NoProfile -File tools/vortex/Run-AsyncRuntimeValidation.ps1 `
  -Output build/artifacts/vortex/phase-4/async/current
```

`SummarizeIblScene.py <run-directory>` checks the matched 1080p scene windows
from `IblSceneBenchmark.DISABLED_Static`, `DISABLED_Runtime` and
`DISABLED_Authoring`. Use the same output environment variable and disabled-test
flag as the isolated workload. It checks every frame, capture-only GPU unions,
publication latency, static reuse and warmed product storage, then reports
whole-frame timings. HDR pixels are saved after timing; geometry residency is
required before the measured window. First-use timing describes the first
submitted IBL-ready frame.
