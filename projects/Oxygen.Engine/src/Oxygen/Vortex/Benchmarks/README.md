# Vortex benchmarks

Programs that measure the speed and the memory of the renderer. The accepted
values are in [results.md](results.md).

## Rules of a fair measurement

- Measure optimized Release builds only. Debug, the debug layer and RenderDoc
  are for correctness.
- Turn VSync, frame caps and logging off. Run one GPU workload at a time.
- Warm up until assets, pipelines and capacities are ready, and say how many
  frames were left out. A moving scene is measured over whole cycles.
- Keep the slow frames. Reject a recording that is incomplete or overflowed.
- Compare two versions with the same scene, quality, camera and time step. Do
  not change them to make a result look better.
- Do not add nested scopes, and do not add percentiles of different scopes.
- Measure the noise too. A change within the noise proves nothing. Repeat a pair
  once; if it is still unclear, record that no gain was shown.
- Allocated, waiting to be freed, cached and unused memory are different
  numbers. The 4 GiB lighting ceiling is a limit, not a target.
- For several views, use MultiView with
  `--resolution 2560x1440 --fps 0 --vsync false --directional-array-proof true --offscreen-proof-layout true --pip-wireframe false -v=-1`,
  and check the real size in the trace.
- For an image, let the exposure settle first. An early frame is not exposed
  right.

## Measuring exposure

Five variables select a run:

| Variable                             | Value                                                                       |
| ------------------------------------ | --------------------------------------------------------------------------- |
| `OXYGEN_EXPOSURE_BASELINE_CASE`      | A [recipe](results.md#recipes), such as `I02`                               |
| `OXYGEN_EXPOSURE_TIMING_WIDTH`       | `1920` or `3840`                                                            |
| `OXYGEN_EXPOSURE_BASELINE_PRECISION` | One of the controls below                                                   |
| `OXYGEN_EXPOSURE_BASELINE_FRAMES`    | A number of frames, or `warmup` to run the warmup alone and write its speed |
| `OXYGEN_EXPOSURE_BASELINE_RUN`       | A name that was not used before                                             |

| Selector     | Behavior                                                                                                                                                                                                                              | Use                                                                                                      |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| `production` | The default: FP32/P1, normal exposure and current range protection; no automatic half admission.                                                                                                                                      | What the engine does. The results D01 to D04 used an earlier policy that chose the format while running. |
| `fp32`       | Existing format-only diagnostic control; qualified P and certification remain enabled.                                                                                                                                                | Existing numerical/format diagnostics.                                                                   |
| `fp32-only`  | Qualified all-FP32 path with P=1. Preserve metering, adaptation, events, source sharing, temporal rendering and current-frame range checks. Omit FP16 candidate scans, FP16-only error certificates and eligibility-only status jobs. | Performance and memory reference.                                                                        |
| `qualified`  | Existing checked FP16/FP32 qualification selected explicitly for diagnostics. Two actual eligible frames and all current checks remain required.                                                                                      | Preserves certified producer/consumer coverage; not automatic production policy.                         |

A change of control resets the precision only. It keeps the exposure and the
authored transitions that are waiting.

Warm up for at least 300 frames and 10 seconds, and for a whole cycle of 1,200
frames in I01 and I02. Then measure at least 1,800 frames and 30 seconds. When
you compare two controls, take one frame count for both, from the warmup of the
faster one.

`OXYGEN_EXPOSURE_BASELINE_CPU=1` records when the exposure scopes run.
`tools/vortex/AnalyzeExposureCpu.py` crosses them with the Windows scheduler to
separate work from waiting. `OXYGEN_EXPOSURE_BASELINE_CPU_DETAIL=1` adds the
nested scopes, to find a cause. Run with `-v=OFF`: the log costs measurable
time.

## Many-light qualification and timing

`Oxygen.Vortex.Lighting.Benchmarks` owns the deterministic many-light presets,
complete-list image reference and separate Release timing runs. The accepted
values are in the [results](results.md#many-lights). They stay valid until the
code or the inputs change.

When a relevant implementation/input change actually requires qualification, run
from the engine root using the existing selected Ninja tree:

```powershell
cmake --build --preset oxygen-ninja-release --target Oxygen.Vortex.Lighting.Benchmarks --parallel 8
python tools/vortex/RunManyLightBaseline.py --build-tree build-ninja --output out/analysis/many-light-candidate --cases sparse-1024 --families deferred forward --qualify-only
```

Omitting `--qualify-only` also collects timing after the runner's CPU/GPU load
preflight. Use a new output directory when identities change. `--resume` reuses
only matching frozen binaries, shaders and recipes. `--qualified-from` requires
the same identities and collects new timing; it is not a general evidence-reuse
option. Prerequisites are Python with numpy, Pillow and jsonschema.

Native throughput uses `build-ninja` Release (Tracy OFF). Attribution uses
`build-tracy-ninja` Release (Tracy ON), with a matching `--tracy-capture`
executable when a trace is required. Keep these measurements separate; do not
use Debug timing or create another build tree. Run GPU jobs serially and allow
ordinary desktop use. New baseline acceptance still requires the user's visual
approval.

## Exposure benchmarks

`Oxygen.Vortex.Exposure.Benchmarks` contains the eight existing GoogleTest-based
performance and memory experiments. It is available on Windows when
`OXYGEN_BUILD_TESTS` is enabled, following the module's test/benchmark
convention. Workload names, filters, environment controls and output formats are
unchanged; all eight cases retain their `DISABLED_` prefix and require explicit
selection.

## Layout

- `*_bench.cpp` files register the workloads.
- `ExposureBaseline*` and `ExposureBenchmarkFixture.*` own the baseline recipes,
  rendering, events and results.
- `test/Support/CpuTimingCapture.*` owns the shared bounded CPU observer. The
  `oxygen::vortex-test-support` module compiles it once per configuration; both
  correctness tests and benchmarks depend on this test infrastructure.
  Production targets do not link it.
- `PreparedScene_bench.cpp`, `ChooseLods_bench.cpp`,
  `SceneLocalLights_bench.cpp` and `SceneLocalShadows_bench.cpp` are
  `Oxygen.Vortex.ScenePrep.Benchmarks`, made with Google Benchmark. They need no
  GPU. The accepted values are in the [results](results.md#scene-preparation).
- `ExposureAllocation*` owns allocation setup, measurement and lifecycle checks.
- The shared `oxygen-vortex-exposure-test-support` library supplies the native
  fixtures from `Test/Exposure/Fixtures`; fixture sources are compiled once per
  configuration. The correctness executable is `Oxygen.Vortex.Exposure.Tests`.

## Running

Build and inspect the available workload names from the engine directory:

```powershell
cmake --build out/build-ninja --config Release --target Oxygen.Vortex.Exposure.Benchmarks --parallel 12
./out/build-ninja/bin/Release/Oxygen.Vortex.Exposure.Benchmarks.exe --gtest_list_tests
```

Set the environment controls required by the selected recipe, then run exactly
that workload:

```powershell
./out/build-ninja/bin/Release/Oxygen.Vortex.Exposure.Benchmarks.exe -v=OFF --gtest_also_run_disabled_tests --gtest_filter=ExposureIndoorOutdoorBenchmarkTest.DISABLED_ReleaseIndoorOutdoorBaseline
```

[Measuring exposure](#measuring-exposure) has the controls and what a
measurement needs. Run GPU workloads serially. Do not enable every disabled
workload as an ordinary test suite or rerun timing experiments merely to
validate a directory/target split. The benchmark targets build only in Release:
ll skips them in any other configuration, which also refuses to link them.
Existing historical evidence keeps the executable/source paths used when it was
collected.
