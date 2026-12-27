# Benchmark results

These are the accepted measurements of the renderer, and the conditions they
were taken in. How to run a benchmark, and the rules of a fair measurement, are
in the [README](README.md).

The reference machine has an AMD Ryzen 9 9950X, 128 GB of memory and an NVIDIA
RTX 3080 with driver 610.62. All timings are optimized Release builds.

A result stays the reference until the code it measures changes. Compare only
runs of the same kind: a run with Tracy is slower than a run without it, and the
difference is not a change in the renderer.

## Exposure

### Budgets

Keep numerical baseline `6092dc0d6` and its manifests. Use RTX 3080 / Ryzen
9950X as the reference system and record adapter/LUID, driver, clocks, power
settings, compiler/shader options and runtime identities. The primary target is
1080p/60. 4K qualifies scaling. A secondary view is half the main width and
height.

| Metric on frozen workloads                                                    | One 1920x1080 view  | 1920x1080 main + 960x540 secondary | 4K scaling requirement                                                                 |
| ----------------------------------------------------------------------------- | ------------------- | ---------------------------------- | -------------------------------------------------------------------------------------- |
| Native GPU frame, steady p95 / p99                                            | <=14.0 / <=16.67 ms | <=14.0 / <=16.67 ms                | Report both percentiles and maximum; no 60 fps claim required                          |
| Uncapped complete frame interval, steady p99                                  | <=16.67 ms          | <=16.67 ms                         | Report CPU/GPU/presentation limits separately                                          |
| Attributed exposure + precision GPU work, p95 / p99                           | <=0.50 / <=0.75 ms  | <=0.65 / <=1.00 ms                 | p95 <=2.00 / <=2.60 ms respectively, and <=4.5 times corresponding 1080p p95 + 0.05 ms |
| Exposure CPU preparation/submission, p95 / p99                                | <=0.10 / <=0.20 ms  | <=0.15 / <=0.30 ms                 | Active CPU p95 <=1.25 times 1080p + 0.02 ms; report waits separately                   |
| Warm exposure transitions: additional GPU work over matched steady state, p99 | <=1.00 ms           | <=1.30 ms                          | Report scaling and worst transition; preserve event-frame semantics                    |

Attribute metering, qualification, reductions, producer error bookkeeping,
exposure-related copies and CPU preparation to exposure. Report ordinary fog,
base rendering and whole-frame time separately. Compute per-frame interval
unions before percentiles; never add nested scope times or independent
percentiles.

Memory accounting includes live, in-flight, retained and cached allocations,
outputs and reduction scratch. Repeated fixed-descriptor lifecycle cycles must
stabilize, steady-state creation churn must be zero, and matching lifecycle
peaks must not grow by more than 5% without an approved tradeoff. Record
placement bytes and cached-family populations separately. Baseline/candidate
comparisons use the same executed workload and common correctness fixes,
identified by source hashes.

Keep workload quality and numeric targets fixed. An unrelated rendering
bottleneck requires a separate owner decision.

The processor budget is the only one that is not met. The accepted cost is
**0.515 ms** at the 95th percentile and **0.625 ms** at the 99th for two views
at 1080p, against 0.15 and 0.30 ms. The remaining work is
[VX-CPU-01](../../../../ROADMAP.md#vx-cpu-01).

### Recipes

Use these frozen recipes in `production` at 1080p and 4K. Run each cell three
independent times: **16 cells, 48 steady runs**. The
[README](README.md#measuring-exposure) has the warmup and the number of frames.
Every run must meet its cell's targets. Report each run and the aggregate; do
not replace a failed run with a pooled percentile.

| Recipe / `OXYGEN_EXPOSURE_BASELINE_CASE` | Views | Exposure      | Path     | Temporal fog | Existing test entry point / scene                                                                                                  |
| ---------------------------------------- | ----: | ------------- | -------- | ------------ | ---------------------------------------------------------------------------------------------------------------------------------- |
| C01                                      |     2 | Manual EV0    | Deferred | Off          | `ExposureProfilingOverheadTest.DISABLED_ReleaseControlledBaseline`; emissive triangle 0.25, vacuum atmosphere, zero-extinction fog |
| C02                                      |     2 | Manual EV0    | Deferred | On           | Same controlled entry point and scene                                                                                              |
| M01                                      |     1 | Auto          | Deferred | Off          | `ExposureProfilingOverheadTest.DISABLED_ReleaseMixedBaseline`; static MultiView mixed scene                                        |
| M02                                      |     2 | Auto          | Deferred | On           | Same mixed entry point and scene                                                                                                   |
| M03                                      |     2 | Manual EV14.5 | Forward  | Off          | Same mixed entry point and scene                                                                                                   |
| M04                                      |     1 | Auto          | Forward  | On           | Same mixed entry point and scene                                                                                                   |
| I01                                      |     1 | Auto          | Deferred | On           | `ExposureIndoorOutdoorBenchmarkTest.DISABLED_ReleaseIndoorOutdoorBaseline`; mixed scene plus six-piece shadowed enclosure          |
| I02                                      |     2 | Auto          | Forward  | On           | Same indoor/outdoor entry point and scene                                                                                          |

All entries are in
[`ExposurePerformance_bench.cpp`](ExposurePerformance_bench.cpp) and run from
`out/build-ninja/bin/Release/Oxygen.Vortex.Exposure.Benchmarks.exe` with
`--gtest_also_run_disabled_tests --gtest_filter=<entry-point>`.
[`ExposureBaselineSetup.cpp`](ExposureBaselineSetup.cpp) owns the selectors,
view count, path and temporal settings. Set width to 1920 or 3840, precision to
the control, frames to the sample count, and the run to a unique name, with the
[environment variables](README.md#measuring-exposure).

Common controls in [`ExposureBaselineScenario.h`](ExposureBaselineScenario.h):
16,666,667 ns simulation dt, three frame slots, Average metering, key 12.5, None
tone mapper, gamma 1, jitter off, AP width 64/depth 32/range 96 km/two samples
per slice, fog history-miss supersampling 4 and directional shadows on. Other
exposure fields use the existing `scene::ExposureSettings` defaults; the run
manifest records their resolved values. Views/handles are 500 and 501; secondary
dimensions are half the main. Controlled cameras retain aspect 1/FOV 1 radian;
mixed cameras use aspect 16:9/FOV 45 degrees. Caller outputs are FP32. The
indoor fixture enables the shadowing capability; the other two do not.

[`PopulateMixedExposureBenchmarkScene`](../test/Fixtures/ExposureBenchmarkScene.h)
owns procedural asset identities, five opaque/emissive/masked/translucent/ground
surfaces, lights and nonzero atmosphere/fog. I01/I02 add the existing enclosure.
[`ExposureBaselineRendering.cpp`](ExposureBaselineRendering.cpp) owns the
1,200-frame path: 300 exterior hold, 300 smoothstep entry, 300 interior hold,
300 smoothstep exit; secondary phase is +600. Its warmup already enforces 300
frames/10 seconds (whole 1,200-frame cycles for I01/I02). Asset readiness,
draws, actual formats, shadows and temporal history are checked by that harness.
GPU JSON, CPU CSV and the run manifest are emitted once; untimed endpoint images
and placement snapshots are separate from sampled frames.

Append the same bounded event schedule to the three 1080p I02 runs: seed/cut,
Manual/Auto switch, brightness step, sharing/source loss, resize, remove/re-add
and delayed acknowledgement. Record startup and event windows separately from
steady samples. Qualify warm-transition cost against its matched steady window.
The fixed event script is owned by the
[PostProcessService event inventory](../../../../design/vortex/post-process-service.md#slice-51-event-operation-inventory).
It maps public operations and the test-only seam that delays an acknowledgement.
Verify normal 60 Hz presentation once through a presented output.

### Frame times of the recipes

Collected in 48 runs: every recipe at 1080p and 4K, three runs each, 296,100
frames in all.

The following values are the worst per-run GPU frame p95/p99 of three runs, in
milliseconds. They are not pooled percentiles.

| Recipe | 1080p p95 / p99 |    4K p95 / p99 |
| ------ | --------------: | --------------: |
| C01    |   3.799 / 5.011 |   7.214 / 8.386 |
| C02    |   3.826 / 5.061 |   7.236 / 8.773 |
| M01    |   5.903 / 7.461 | 16.937 / 18.339 |
| M02    |  8.474 / 10.181 | 22.568 / 24.690 |
| M03    |   5.919 / 7.181 | 15.267 / 16.668 |
| M04    |   4.405 / 5.275 | 11.669 / 13.712 |
| I01    |   5.977 / 6.946 | 17.379 / 18.765 |
| I02    |   6.411 / 7.779 | 15.163 / 16.990 |

Against the matching recorded pre-policy production baselines, conservative GPU
frame p95 reductions are **54.7% C01/1080p, 55.1% C01/4K, 63.1% C02/1080p and
41.8% I02/1080p**. No before/after improvement is claimed for cells without a
matching recorded baseline. The approved C01 steady-memory increases remain
106/398.625 MiB at 1080p/4K; C02/I02 decrease by 1.125 MiB.

| Acceptance evidence                         | Recorded result                                                                                                                                                                                                                                |
| ------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Whole-frame 1080p targets                   | All 24 runs pass GPU p95/p99 and uncapped wall p99 targets; worst wall p99 is 12.035 ms.                                                                                                                                                       |
| Attributed exposure GPU work and 4K scaling | All 48 runs pass; all 24 corresponding 4K comparisons pass scaling. Exposure status copies are included. Stage-21 ordinary output snapshots are reported separately.                                                                           |
| Warm transitions                            | Three full I02 scripts pass; worst per-operation additional GPU p99, including the entire resolve scope, is 0.392 ms against 1.30 ms. Startup is separate: 60 frames per run.                                                                  |
| Correctness/output                          | All native checks and exports pass. All 64 same-cell endpoint comparisons pass unchanged float and UNorm8 budgets; maximum float difference 7.75e-7, maximum gain difference 9.83e-7 stops.                                                    |
| Resource stability                          | Zero steady texture/buffer creation churn in every run. Placement was recorded.                                                                                                                                                                |
| Presentation                                | One 180-frame VortexBasic launch with target 60 fps and VSync passes. Its captured EV14 output has gain 2^-14 and pre-storage RGB 0.25; replay numerical checks and visual inspection pass. This is not a measured monitor-refresh-rate claim. |

The copies of color and depth in stage 21 are ordinary renderer work. They are
not counted as exposure.

### Half-precision color against full precision

Completed in one qualified Release binary from implementation `5f5aa9e85` on the
reference RTX 3080 / Ryzen 9950X system. Each pair used one common count chosen
from both untimed warmups; every condition exceeded 30 seconds. All 60,000
frames, including slow frames, remain in the native records. No recording was
incomplete, overflowed or cancelled. All 648 frozen identities stayed equal.

| Pair            | Frames / condition | GPU frame p95: production / FP32-only (ms) | FP32-only minus production steady placement (MiB) | Measured decision                                                    |
| --------------- | -----------------: | -----------------------------------------: | ------------------------------------------------: | -------------------------------------------------------------------- |
| D01: C01, 1080p |              9,600 |                              8.385 / 5.322 |                                          +106.000 | Admitted half saves memory but has no frame-time benefit.            |
| D02: C01, 4K    |              5,100 |                             16.084 / 9.444 |                                          +398.625 | Memory saving scales; the time penalty grows to 6.640 ms.            |
| D03: C02, 1080p |              9,300 |                             10.359 / 5.158 |                                            -1.125 | Both stay FP32; reject recurring temporal admission work.            |
| D04: I02, 1080p |              6,000 |                             11.015 / 8.232 |                                            -1.125 | Both stay FP32; remove recurring admission work from this operation. |

GPU metrics are graphics-queue frame spans, not a cross-queue critical path.
Placement is the complete traced steady snapshot, including outputs/cache/
in-flight resources, not heap commitment or a lifecycle peak. The C01 increases
are 13.1% and 13.6% of production's traced placement; the maintainer accepted
this memory cost.

All ten endpoint pairs meet the existing 0.5% + 2e-5 float and one-code-value
image budgets. C01/C02 are byte-identical; I02's largest float delta is
2.742e-6, its largest independent UNorm8 delta is one, and endpoint gain differs
by at most 3.830e-6 stops. All eight runs have zero sampled texture and buffer
creations. Within-run block p95 ranges are separated for every pair, so
variation does not prevent these decisions and no pair is repeated.

**Decision:** FP32 with a pre-exposure of 1 is the production default. Checked
FP16 stays available as an explicit diagnostic. The
[precision policy](../../../../design/vortex/post-process-service.md#agreed-ex051-09-precision-policy)
has the states and their validity.

### Sharing command recording and bindings

**Measured decision (2026-09-21): accept the joint correction.** One new I02
1080p Release run was compared with the existing Tracy baseline: 7,200 steady
frames each, identical controls, logging OFF, GPU timestamps enabled and the
custom CPU observer disabled. All 1,030 candidate input hashes stayed unchanged.
Existing Tracy zones conservatively charge the complete shared view acquisition
and finalization to exposure; nested intervals are counted once. No new runtime
timer or repeated baseline was needed.

| Elapsed CPU/frame metric               | Previous baseline | Joint candidate | Reduction |
| -------------------------------------- | ----------------: | --------------: | --------: |
| Active exposure mean                   |       0.482794 ms |     0.371156 ms |     23.1% |
| Active exposure p95                    |       0.705693 ms |     0.514935 ms |     27.0% |
| Active exposure p99                    |       0.888333 ms |     0.625473 ms |     29.6% |
| Elapsed exposure mean                  |       0.483860 ms |     0.371625 ms |     23.2% |
| Exposure p95                           |       0.708597 ms |     0.515917 ms |     27.2% |
| Exposure p99                           |       0.901528 ms |     0.630422 ms |     30.1% |
| Attributed acquisition p95             |       0.107153 ms |     0.069161 ms |     35.5% |
| Attributed finalization/submission p95 |       0.247008 ms |     0.130787 ms |     47.1% |
| Nested compute binding p95             |       0.070302 ms |     0.061307 ms |     12.8% |
| Whole-frame recording/submission p95   |       5.193100 ms |     3.958400 ms |     23.8% |
| Whole-frame wall p95                   |       7.660300 ms |     7.167600 ms |      6.4% |

Exposure recordings fall from six to two and all render-thread recordings from
40 to 10 in every measured frame. Compute binding calls remain 12 per frame;
reuse reduces work inside those calls. The nested rows are separate attribution
views, not additive percentile savings or isolated A/B experiments. All six
candidate cycle p95 values (0.481372–0.572314 ms) are below all six baseline
values (0.624460–0.764024 ms). GPU frame p95 improves 6.717440 to 6.436864 ms.
GPU phase counts and placement are identical, with zero steady buffer/texture
creation. All four endpoint pairs pass: displayed gain is exact, maximum float
error is 5.9604645e-8 and quantized output is identical.

This closes 13A/B's implementation and measured-benefit decisions. Offline
extraction through Tracy's own file reader and context-switch API now qualifies
active CPU from the same captures, without another engine run. The analysis
intersects each merged zone interval with the native render-thread running
intervals and checks complete coverage of every measured frame. Both active CPU
targets fail: **0.514935/0.625473 ms p95/p99 versus 0.15/0.30 ms**. Scheduler
gaps explain only 0.000982 ms of candidate p95; they are not the remaining cost.

The reference diagnosis is 27.1% native submission, 16.7% acquisition, 7.6%
finalization outside native submission, and 9.8% compute binding. A hypothetical
six-to-two reduction of all acquisition/finalization cost exposes about 34.2% of
the measured total, not a demonstrated saving. No 45–60% prediction is an
acceptance criterion. Budgets and numerical tolerances stay fixed.

### Experiments that were settled

- Reusing the maximum luminance, merging two scans, sharing the depth copy and
  reusing resources between frames were kept. Reusing resources removes 12
  texture and two buffer creations per frame.
- Reducing the publication of bindings was tried, brought nothing and was
  reverted.
- Before the color fallback owned its own memory, it kept a whole family of
  scene textures alive: 302.25 MiB more at 1080p and 1,128.75 MiB at 4K.

### What the recipes allocate

All eight recipes use the same scene/post-process owners. C01/C02 have two
views; M01/M04/I01 have one; M02/M03/I02 have two. Temporal histories
participate in C02/M02/M04/I01/I02. I01/I02 additionally enable actual shadow
rendering. Actual retained generations and placement, rather than a fixed
multiplier per view, determine the total.

| Population / owner                                              | Descriptor-based expectation                                                                                                                                                                                                                   | Existing observation / retirement rule                                                                                                                                                  |
| --------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Live scene attachments / `SceneTextures`                        | FP32 accumulation: 16 bytes/texel; depth, partial depth, four GBuffers and enabled velocity/custom depth retain the formats in section 5.1. Main/secondary dimensions follow the recipe.                                                       | Deduplicate native identities; count placement separately from raw texels. Family cache and leased counts are distinct.                                                                 |
| Resolved color and queued fallback / `ResolveSceneColor`        | 8 bytes/texel for admitted half resolve, 16 for FP32 resolve; a conditional extraction additionally retains original FP32 color and its immutable P/state/report.                                                                              | The fallback owns its own color memory, not a whole family. Queued readers and descriptor retirement remain mandatory and are qualified by its checkpoint.                              |
| Depth extracts / `ExtractSceneDepth`                            | Resolved and previous depth can alias one artifact; count one native allocation, not two logical outputs.                                                                                                                                      | The lifecycle fixture verifies both delayed aliases after source-family reuse.                                                                                                          |
| Environment current products and history / environment passes   | Sky-view dimensions use the existing quality descriptor; AP is 64 x 64 x 32 for steady recipes. Fog dimensions come from the existing viewport/grid resolver. Qualified radiance uses 8 bytes/texel, FP32 uses 16.                             | Temporal recipes retain actual previous fog products, stored P and certificates until their readers/fences finish. Reprojection on does not imply half admission.                       |
| Shared canonical atmosphere cache                               | One shared 256 x 64 and one 32 x 32 RGBA32F table: 136 KiB raw per generation.                                                                                                                                                                 | Count each unique cache generation once across views; include placement alignment and overlapping retired generations.                                                                  |
| Exposure states, reports and reduction scratch / `ExposurePass` | Histogram allocation is `kHistogramWordCount * sizeof(uint32_t)` when metering needs it; frame/state/status/conversion records and structured constant publishers use their declared buffer descriptors. No full-resolution telemetry texture. | Count actual leased generations and cached buffers, including idle allocations. Status readback reuse is bounded by frame slots; a retained consumer can extend its frame/state leases. |
| Caller outputs and fixture transport                            | One full and optional half-size FP32 output; lifecycle fixture also has two 1 x 1 delayed outputs and depth readbacks.                                                                                                                         | Keep named fixture/transport allocations separate from engine placement; diagnostic inspection is excluded from the creation trace.                                                     |
| Other rendering products                                        | Mixed scene assets, HZB and I01/I02 shadow surfaces use their own descriptors and native identities.                                                                                                                                           | Included when observed after trace start; do not attribute ordinary rendering resources to exposure or call a partial trace total device residency.                                     |

`ExposureBaselineScenario::Snapshot` supplies untimed before/after native
texture and buffer placement and creation counts for steady recipes. Zero warm
creation churn is the expectation; snapshots are not lifecycle high-water marks.
`ExposureAllocationScenario` supplies creation-time texture/buffer/combined/
engine/HDR peaks over three cut/resize/remove/re-add cycles, with delayed color
and depth readers. The entry point for 4K without temporal fog is
`ExposureLightingGpuTest.DISABLED_ProductionHdrAllocationAccounting`, with
`OXYGEN_EXPOSURE_TIMING_WIDTH=3840` and precision `production`.

Their trace is queue-drained except for explicit delayed consumers; it is
neither a worst-case concurrency bound nor heap commitment/residency.
Fixed-descriptor populations must stabilize after reader/fence retirement.

## Many lights

### Recipe and sampling

The frozen recipe is revision 2. The primary is 1,024 real scene lights (512
point / 512 spot), gray XY receiver, 100 lm, 3 m support, source radius zero,
60-degree camera at (0,0,24), manual EV0 and 1920x1080 output. It guarantees 576
visible unshadowed contributors. Shadow owners are central and stable during
motion; raised occluders produce actual cast shadows. All variants use the same
scene builder and production renderer.

Static timing warms 120 frames plus 12 following untimed readbacks, then
measures 240 frames; the 1,024 primary measures 480. Moving rows warm one
240-frame cycle plus 12 and measure two complete cycles (480 frames). Motion is
deterministic per frame. Images sample phases 0/60/120/180, and both views where
applicable. Readbacks and memory inventories are outside timing. Every measured
frame, including slow frames, is retained. CPU/GPU sequence coverage is
validated.

Each row compares with the complete-list capacity fallback before timing and
checks its timed image afterward. Budget: 0.5% relative + 2e-5 absolute, finite
radiance, expected size and light publication, P=1, grid completion and
requested shadow maps without quality omission. The fallback still performs
spatial empty-cell rejection; the
[independent reference](../test/Lighting/Reference/README.md) and the boundary
tests remain the separate correctness authority. It is not an independent
lighting oracle.

### Background load

Ordinary Windows desktop activity is allowed; the machine is not required to be
idle. New timing uses five pre-launch samples: CPU mean <=25%, NVIDIA GPU mean
<=50%, and fewer than two samples above CPU 50% or GPU 70%. Heavy contention
delays launch; missing counters reject timing. Early successful checks used a
stricter single-spike rule and also meet the final policy. Raw observations and
thresholds are retained, including normal desktop GPU use. No competing
build/test/GPU capture was launched by this task during measurement. The check
cannot guarantee that another application stays inactive for the whole run.

**Coverage limitation:** the first complete 54-row capture did not record CPU
headroom. **24 rows were repeated with preflight checks**. The remaining **30
timings retain their measured values but have no recorded CPU preflight**. They
are supporting references, not silently relabeled load-controlled measurements.
The tables mark this distinction. All four application runs have accepted
preflight records.

A small performance claim against an unchecked/noisy row requires a targeted
matched baseline/candidate check when that row is used. This explicit limitation
does not invalidate its image qualification, but limits timing conclusions.
Within-capture block variation is recorded for every row; it is not a confidence
interval across independent runs. Do not call differences within observed noise
wins.

**Specific noisy record:** B05-D (33 sparse lights) has a 74.7% range between
60-frame block means. It is not a reliable timing gate for a small regression or
a supposed 32/33-light performance cliff. Repeat it before you use this
boundary.

### First baseline

Measured on 2026-09-24, before the scalability work. The final values follow it.

#### Frame times

All entries below are **mean / p50 / p95 / p99 / maximum in milliseconds**. D =
deferred, F = forward. Load column is the number of these two family rows with
recorded CPU/GPU preflight. All 54 rows are image-qualified and timed.

| IDs     | Preset            | D frame ms                                 | F frame ms                                 | Load checks |
| ------- | ----------------- | ------------------------------------------ | ------------------------------------------ | ----------: |
| B01 D/F | sparse-0          | 1.706 / 1.387 / 2.719 / 2.937 / 3.033      | 1.598 / 1.333 / 2.553 / 2.953 / 3.153      |         2/2 |
| B02 D/F | sparse-1          | 1.935 / 1.695 / 2.958 / 3.210 / 3.397      | 1.904 / 1.650 / 2.900 / 3.318 / 3.549      |         2/2 |
| B03 D/F | sparse-31         | 2.374 / 2.153 / 3.587 / 3.919 / 4.230      | 2.079 / 1.951 / 3.122 / 3.475 / 3.546      |         2/2 |
| B04 D/F | sparse-32         | 2.451 / 2.236 / 3.628 / 4.127 / 4.614      | 2.149 / 2.030 / 3.059 / 3.718 / 4.171      |         2/2 |
| B05 D/F | sparse-33         | 5.014 / 4.217 / 9.255 / 13.272 / 18.933    | 2.015 / 1.882 / 2.970 / 3.283 / 3.679      |         2/2 |
| B06 D/F | sparse-64         | 2.664 / 2.376 / 3.814 / 4.141 / 4.341      | 2.299 / 2.192 / 3.145 / 3.435 / 3.576      |         2/2 |
| B07 D/F | sparse-256        | 4.974 / 4.859 / 6.020 / 6.321 / 6.447      | 3.786 / 3.625 / 4.892 / 5.455 / 5.559      |         2/2 |
| B08 D/F | sparse-1024       | 10.043 / 10.235 / 11.378 / 12.127 / 12.448 | 7.518 / 7.535 / 9.176 / 10.266 / 11.627    |         2/2 |
| B09 D/F | sparse-4096       | 22.077 / 21.985 / 25.032 / 25.680 / 29.648 | 20.341 / 20.524 / 22.921 / 24.239 / 25.441 |         2/2 |
| B10 D/F | dense-33          | 2.451 / 2.232 / 3.543 / 3.696 / 4.204      | 2.200 / 2.074 / 3.139 / 3.396 / 4.099      |         2/2 |
| B11 D/F | dense-64          | 2.583 / 2.193 / 3.818 / 4.010 / 4.263      | 2.391 / 2.255 / 3.258 / 3.521 / 3.664      |         2/2 |
| B12 D/F | dense-256         | 4.820 / 4.792 / 5.996 / 6.268 / 6.444      | 4.584 / 4.550 / 5.456 / 5.883 / 6.731      |         2/2 |
| B13 D/F | irrelevant-1024   | 5.793 / 5.954 / 7.646 / 7.906 / 8.589      | 5.412 / 5.336 / 7.324 / 7.548 / 7.849      |         0/2 |
| B14 D/F | irrelevant-4096   | 19.248 / 19.270 / 22.443 / 23.796 / 24.063 | 17.700 / 17.681 / 21.144 / 22.325 / 23.145 |         0/2 |
| B15 D/F | moving-1024       | 10.295 / 10.306 / 12.307 / 14.249 / 15.864 | 7.466 / 7.417 / 8.868 / 9.321 / 9.751      |         0/2 |
| B16 D/F | moving-4096       | 21.583 / 20.990 / 25.328 / 26.851 / 29.049 | 20.206 / 20.335 / 22.659 / 23.654 / 24.758 |         0/2 |
| B17 D/F | 4k-1024           | 20.052 / 19.974 / 21.712 / 22.548 / 24.688 | 15.415 / 15.231 / 17.421 / 17.944 / 19.504 |         0/2 |
| B18 D/F | 4k-4096           | 33.587 / 33.706 / 36.429 / 36.886 / 37.672 | 28.343 / 28.539 / 31.095 / 32.202 / 32.676 |         0/2 |
| B19 D/F | 4k-dense-256      | 10.283 / 10.210 / 11.427 / 11.769 / 12.507 | 10.511 / 10.431 / 11.637 / 12.103 / 12.450 |         0/2 |
| B20 D/F | two-view-1024     | 16.503 / 16.087 / 19.970 / 21.982 / 22.671 | 11.691 / 11.595 / 14.346 / 15.610 / 15.904 |         0/2 |
| B21 D/F | orthographic-1024 | 10.114 / 10.195 / 11.925 / 12.967 / 13.072 | 7.162 / 7.166 / 8.520 / 8.921 / 9.453      |         0/2 |
| B22 D/F | shadows-1-1       | 10.622 / 10.560 / 12.665 / 13.791 / 14.011 | 7.435 / 7.519 / 8.770 / 9.322 / 10.134     |         0/2 |
| B23 D/F | shadows-4-8       | 10.341 / 10.371 / 12.344 / 13.781 / 14.867 | 7.623 / 7.536 / 9.242 / 10.381 / 11.242    |         0/2 |
| B24 D/F | shadows-5-9       | 10.375 / 10.285 / 12.525 / 13.214 / 14.939 | 7.760 / 7.791 / 9.091 / 9.362 / 9.851      |         0/2 |
| B25 D/F | shadows-moving    | 11.462 / 11.417 / 13.625 / 14.655 / 16.031 | 8.603 / 8.714 / 10.345 / 11.003 / 12.659   |         0/2 |
| B26 D/F | shadows-finite    | 10.560 / 10.542 / 12.977 / 13.705 / 15.029 | 7.684 / 7.782 / 9.028 / 9.388 / 9.902      |         0/2 |
| B27 D/F | shadows-wide      | 11.980 / 11.935 / 13.632 / 14.312 / 15.287 | 8.197 / 8.310 / 9.570 / 10.266 / 10.954    |         0/2 |

#### Stage times and memory

GPU columns are means: spatial-grid / lighting stage (deferred) or base pass
(forward). CPU is the union of lighting scopes in elapsed milliseconds,
including waits where present, not scheduler-derived active CPU. Memory is
lighting-domain allocated MiB; it is a subset of the whole allocator. Full stage
percentiles, local/non-local allocation, block/slack/usage counters, staging
bytes per frame and creation counts are in the versioned JSON for each ID.

Allocated bytes include retained resources. This capture does not expose
separate queued/retired/cached byte histograms; do not infer those categories
from a total allocation counter. Resource admission ceilings are not performance
targets.

| IDs | D GPU grid / lighting ms    | F GPU grid / base ms | CPU D / F ms  | Lighting MiB D / F | New buffers/textures D ; F |
| --- | --------------------------- | -------------------- | ------------- | ------------------ | -------------------------- |
| B01 | not executed / not executed | not executed / 0.294 | 0.011 / 0.011 | 0.195 / 0.195      | 0/0 ; 0/0                  |
| B02 | 0.097 / 0.031               | 0.097 / 0.395        | 0.137 / 0.131 | 2.008 / 1.883      | 0/0 ; 0/0                  |
| B03 | 0.145 / 0.205               | 0.147 / 0.516        | 0.273 / 0.153 | 2.570 / 2.445      | 0/0 ; 0/0                  |
| B04 | 0.146 / 0.200               | 0.150 / 0.514        | 0.291 / 0.169 | 2.570 / 2.445      | 0/0 ; 0/0                  |
| B05 | 0.155 / 0.203               | 0.146 / 0.518        | 0.876 / 0.146 | 2.570 / 2.445      | 0/0 ; 0/0                  |
| B06 | 0.195 / 0.342               | 0.203 / 0.624        | 0.379 / 0.176 | 2.570 / 2.445      | 0/0 ; 0/0                  |
| B07 | 0.724 / 1.295               | 0.795 / 1.205        | 1.136 / 0.271 | 2.695 / 2.445      | 0/0 ; 0/0                  |
| B08 | 3.200 / 3.002               | 2.721 / 2.071        | 2.795 / 0.642 | 3.258 / 2.633      | 0/0 ; 0/0                  |
| B09 | 10.959 / 3.815              | 10.800 / 2.258       | 4.596 / 2.280 | 4.133 / 3.445      | 0/0 ; 0/0                  |
| B10 | 0.150 / 0.211               | 0.150 / 0.560        | 0.287 / 0.170 | 2.570 / 2.445      | 0/0 ; 0/0                  |
| B11 | 0.197 / 0.329               | 0.202 / 0.740        | 0.360 / 0.176 | 2.570 / 2.445      | 0/0 ; 0/0                  |
| B12 | 0.674 / 1.166               | 0.813 / 1.872        | 1.065 / 0.308 | 2.695 / 2.445      | 0/0 ; 0/0                  |
| B13 | 2.803 / 0.383               | 2.671 / 0.635        | 0.793 / 0.559 | 2.758 / 2.633      | 0/0 ; 0/0                  |
| B14 | 11.433 / 0.398              | 11.556 / 0.624       | 2.941 / 2.245 | 3.883 / 3.445      | 0/0 ; 0/0                  |
| B15 | 3.214 / 3.013               | 2.746 / 2.084        | 2.867 / 0.561 | 3.258 / 2.633      | 0/0 ; 0/0                  |
| B16 | 10.866 / 3.855              | 11.101 / 2.280       | 4.592 / 2.029 | 4.133 / 3.445      | 0/0 ; 0/0                  |
| B17 | 3.197 / 9.489               | 3.045 / 7.007        | 2.768 / 0.746 | 9.445 / 8.820      | 0/0 ; 0/0                  |
| B18 | 11.949 / 10.506             | 11.925 / 7.408       | 4.713 / 2.321 | 10.320 / 9.633     | 0/0 ; 0/0                  |
| B19 | 1.000 / 3.896               | 0.971 / 5.574        | 1.242 / 0.350 | 8.883 / 8.633      | 0/0 ; 0/0                  |
| B20 | 5.571 / 3.580               | 5.308 / 2.589        | 4.913 / 0.898 | 5.008 / 4.070      | 0/0 ; 0/0                  |
| B21 | 3.171 / 2.881               | 2.829 / 1.751        | 2.972 / 0.587 | 3.258 / 2.633      | 0/0 ; 0/0                  |
| B22 | 3.068 / 2.986               | 2.703 / 2.094        | 3.330 / 0.682 | 43.258 / 42.633    | 0/0 ; 0/0                  |
| B23 | 2.931 / 3.025               | 2.590 / 2.110        | 3.349 / 1.007 | 43.258 / 42.633    | 0/0 ; 0/0                  |
| B24 | 2.928 / 3.100               | 2.707 / 2.129        | 3.413 / 1.049 | 43.258 / 42.633    | 0/0 ; 0/0                  |
| B25 | 2.776 / 2.972               | 2.844 / 2.159        | 3.830 / 1.422 | 43.258 / 42.633    | 0/0 ; 0/0                  |
| B26 | 3.038 / 3.249               | 2.735 / 2.331        | 3.234 / 0.705 | 43.258 / 42.633    | 0/0 ; 0/0                  |
| B27 | 2.564 / 4.568               | 2.898 / 2.651        | 3.289 / 0.709 | 27.258 / 26.633    | 0/0 ; 0/0                  |

The recorded requests disambiguate distribution, resolution, source radius,
projection and view count. Shadow suffixes specify requested point/spot owners;
a hemispherical spot uses cube coverage, so `shadows-wide` publishes two cube
maps and zero projected maps for its one point plus one spot. Actual map counts,
grid occupancy/fallback and visible-contributor checks are recorded per image.

Primary inspection images use the fixed x/(1+x), gamma-2.2 transform; numerical
comparisons use original floats, not these PNGs.

Deferred primary

Forward primary

#### Applications

Both scenes use RenderScene, conventional directional shadows, 2560x1400,
`--fps 0 --vsync false --debug-layer false`, static saved camera/settings and a
55-second collection. The measurement window is 20–50 seconds after startup,
excluding content loading and PSO warmup. The screenshot is taken afterward. The
archived startup settings and ImGui layout define the replay; `--scene`
overrides the runtime scene without replacing the persisted library selection.
Native logs and inspected screenshots confirm the runtime scene. These are
frozen current views, not claims that historical camera/settings are identical.

Instancing source: `Examples/Content/.cooked/Scenes/InstancingTestScene.oscene`,
1,000 mesh instances, one directional and 49 point lights; 49 source lights cast
shadows, authored ranges 6/7/8/10 m. Sponza source:
`Examples/RenderScene/.cooked/Scenes/NewSponza_Main_glTF_003.oscene`, 115
meshes, one directional and 23 points, all 24 shadow-enabled; point ranges 4,096
m. Preview-sun/environment overrides are frozen in settings. Node/asset counts
are not GPU draw counts; instancing and conservative view rejection still apply.
The current traced Instancing view records 39 point-light draws plus one
directional; Sponza records 23 point-light draws plus one directional per frame.

##### Frame distributions and collection identities

| Baseline            | Frame mean / p50 / p95 / p99 / max ms      | FPS from mean | Complete intervals | Block variation |
| ------------------- | ------------------------------------------ | ------------: | -----------------: | --------------: |
| A-INSTANCING-TRACY  | 36.319 / 36.458 / 37.843 / 38.938 / 42.079 |         27.53 |                825 |           0.50% |
| A-INSTANCING-NATIVE | 27.416 / 27.000 / 29.000 / 30.000 / 31.000 |         36.48 |               1094 |           0.01% |
| A-SPONZA-TRACY      | 63.492 / 63.447 / 64.284 / 64.929 / 65.885 |         15.75 |                472 |           0.11% |
| A-SPONZA-NATIVE     | 62.229 / 62.000 / 64.000 / 66.000 / 68.000 |         16.07 |                481 |           0.27% |

Tracy rows contain GPU intervals; native rows contain CPU scene-completion
intervals quantized to 1 ms. FPS is reciprocal mean interval, not mean
reciprocal FPS. Do not use the difference between the two modes as a renderer
improvement.

##### Tracy stage baselines

| Stage, mean ms                  |   Instancing | New Sponza |
| ------------------------------- | -----------: | ---------: |
| Vortex.Stage3.DepthPrepass      |        0.099 |      0.859 |
| Vortex.Stage6.SpatialLightGrid  |        0.284 |      0.161 |
| Vortex.Stage8.ShadowDepths      |        0.288 |      3.470 |
| Vortex.Stage9.BasePass          |        0.377 |      2.733 |
| Vortex.Stage12.DeferredLighting |       32.413 |     46.309 |
| Vortex.Stage12.PointLight       |       26.433 |     45.288 |
| Vortex.Stage12.DirectionalLight |        0.759 |      0.822 |
| Vortex.Stage18.Translucency     | not executed |      7.726 |

Tracy stage rows above are GPU means. Native application frame results use CPU
scene-completion intervals; the collection modes are distinct and must not be
compared as renderer speedups.

Application memory capture includes process working-set/private bytes and the
device-wide NVIDIA memory sample. These are not per-renderer GPU allocation
inventories. Do not claim scene allocation savings from device-wide usage;
obtain matched allocation snapshots for that. The benchmark rows supply actual
renderer allocation-domain baselines. No long application run was measured.

Visual inspection covered the frozen Instancing and New Sponza views with UI/FPS
overlays; it is not bit-exact HDR validation. Reproduce the camera and settings
when evaluating visual changes.

#### Earlier results

| Control                   | Recorded operating point                                                                                                                                                                                            | Comparison boundary                                                                                                                                                             |
| ------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| H-MULTIVIEW, model 2      | 2560x1440 fullscreen, 600 frames / first 64 excluded; 13.098 -> 7.804 ms mean; p95 13.757 -> 10.760; deferred total 8.427 -> 2.901 ms; BRDF native allocation 4.5 MiB -> 64 KiB.                                    | Three deferred views plus one forward offscreen view, three directionals/point/spot; accepted physical/model-2 control. Not the many-light scene or current Sponza.             |
| H-INSTANCING              | 22.810 ms / 43.84 FPS; p95 25.054; shadow depths 0.237 ms; deferred lighting 19.09 ms.                                                                                                                              | Earlier conventional-shadow static capture; source/camera/implementation differ from current application references. Credit it, do not silently substitute it for A-INSTANCING. |
| H-SPONZA-10M              | Accepted mean 23.351 ms / 42.82 FPS; p95 23.560; shadow depths 3.80 ms; deferred 9.21 ms; translucency 3.33 ms. Earlier matched pre-repair mean was 168.99 ms, shadows 152.71 ms.                                   | The accepted cooked points had 10 m ranges. Current source policy uses 4,096 m. No isolated code-speedup claim across those assets.                                             |
| H-BENCH-TRACY             | Established 1,024: deferred 59.530 ms (p95 67.179), forward 8.311 ms (p95 10.425). Optimized fully traced deferred 24.327 ms (p95 26.621). CPU lighting union 14.278 -> 4.010 ms; GPU lighting 18.125 -> 15.413 ms. | Matched earlier full-Tracy optimization comparison; before the later receiver-footprint correction. Retained history, not current B-row mode.                                   |
| H-BENCH-OPT-NATIVE        | Earlier no-Tracy primary 9.999 ms deferred / 7.230 forward; 4,096 lights 22.001 / 20.718 ms.                                                                                                                        | Earlier stage-timing operating points, before the later shadow correction. Never report 59.530 -> 9.999 as a same-instrumentation speedup.                                      |
| H-SPONZA-4096M-DIAGNOSTIC | Post-fix diagnostic full-Tracy 72.406 ms / 13.81 FPS, p95 76.834; deferred 45.568, point draws 38.609, translucency 14.260 ms. Separate native log sample 65.477 ms / 15.27 FPS.                                    | Diagnostic evidence supporting E priorities; no recorded CPU preflight. Current A-SPONZA rows are the new comparison references.                                                |

The versioned historical JSON retains source values and hashes. The interrupted
original 4,096-light run and pre-lifetime-fix shadow attempts are not admitted
as baselines. The 288.300 ms 4,096-light result was an intermediate
batch-retirement candidate, not a completed original reference.

### Final results

#### Benchmarks without Tracy

Existing `out/build-ninja`, Tracy OFF. All rows pass complete-list image
qualification, CPU/GPU preflight, frozen input checks and zero steady
buffer/texture creation. These are offscreen frame intervals, not application
FPS. Every frame is retained. The final source includes the ownership
diagnostics; snapshots and image readback run outside the timed window.

`shadows-*` retains the existing 1,024-light recipes. The new sharing controls
use 64 lights with four point/eight spot maps, except the two-light small
control with one map of each kind. Matched, offset/partial and half-resolution
layouts are recorded explicitly in each request. These are different lighting
workloads: do not attribute their whole-frame differences solely to adding a
view.

| Workload / path                      | Mean / p95 / p99 ms      | Writers | Shadow-stage GPU ms | Map / backing pins | Lighting MiB | Block spread |
| ------------------------------------ | ------------------------ | ------- | ------------------- | ------------------ | ------------ | ------------ |
| shadow-share-incompatible / deferred | 12.082 / 18.973 / 23.985 | 0.000   | 0.000               | 24 / 4             | 55.070       | 34.88%       |
| shadow-share-moving / deferred       | 5.637 / 7.663 / 8.510    | 12.000  | 0.154               | 24 / 4             | 44.883       | 3.17%        |
| shadow-share-moving / forward        | 4.895 / 6.391 / 6.840    | 12.000  | 0.159               | 24 / 4             | 44.695       | 1.32%        |
| shadow-share-partial / deferred      | 10.080 / 11.382 / 12.047 | 0.000   | 0.000               | 23 / 4             | 46.008       | 1.92%        |
| shadow-share-small / deferred        | 3.601 / 4.942 / 5.316    | 0.000   | 0.000               | 4 / 4              | 44.070       | 2.87%        |
| shadow-share-static / deferred       | 5.021 / 6.780 / 7.288    | 0.000   | 0.000               | 24 / 4             | 44.883       | 1.83%        |
| shadow-share-static / forward        | 4.366 / 6.321 / 7.712    | 0.000   | 0.000               | 24 / 4             | 44.695       | 19.91%       |
| shadows-1-1 / deferred               | 6.467 / 8.153 / 9.187    | 0.000   | 0.000               | 2 / 2              | 43.258       | 11.49%       |
| shadows-4-8 / deferred               | 5.056 / 5.423 / 5.877    | 0.000   | 0.000               | 12 / 2             | 43.258       | 2.13%        |
| shadows-moving / deferred            | 6.525 / 7.803 / 8.576    | 12.000  | 0.145               | 12 / 2             | 43.258       | 2.68%        |
| sparse-1 / deferred                  | 1.993 / 2.984 / 3.383    | 0.000   | 0.000               | 0 / 0              | 2.008        | 5.51%        |
| sparse-4096 / deferred               | 9.558 / 11.446 / 12.755  | 0.000   | 0.000               | 0 / 0              | 4.133        | 3.20%        |
| sparse-4096 / forward                | 6.959 / 8.667 / 10.177   | 0.000   | 0.000               | 0 / 0              | 3.445        | 5.16%        |

Compatible warm views record zero shadow writers. The moving matched pair
records 12 writers for 24 view-local map uses; four backing pins represent two
deduplicated registrations in each of the two reader recordings. Partial overlap
has 23 uses; incompatible resolutions remain separate. No historical timed
counterpart exists for the new sharing recipes, so no isolated FPS-saving
percentage is invented for them.

#### Against the first baseline

Only matching recipes are compared. The change is the sum of the shadow filter
and the work on the grid, the shaders and the processor.

| Workload / path           | First mean ms | Final mean ms | Change  |
| ------------------------- | ------------- | ------------- | ------- |
| shadows-1-1 / deferred    | 10.622        | 6.467         | -39.12% |
| shadows-4-8 / deferred    | 10.341        | 5.056         | -51.11% |
| shadows-moving / deferred | 11.462        | 6.525         | -43.07% |
| sparse-1 / deferred       | 1.935         | 1.993         | +3.01%  |
| sparse-4096 / deferred    | 22.077        | 9.558         | -56.71% |
| sparse-4096 / forward     | 20.341        | 6.959         | -65.79% |

The closest controls before shadow sharing are **1.896 ms** (one light) and
**9.245 ms** (4,096 lights), from `e824c97a7`. The first 4,096-light run with
sharing was 10.742 ms with 9.30% block spread while unrelated build activity
later tripped the preflight gate. One bounded repeat after that build finished
measured **9.741 ms** (+5.37%) with **6.68%** spread; CPU lighting union was
**2.334 ms** versus **2.295 ms** (+1.68%). The one-light repeat was **1.934 ms**
(+1.97%) with **6.62%** spread. These residual differences do not establish an
isolated code regression at that precision. Original runs remain in the durable
record. The final results above come from a later version of the code.

| Native deferred endpoint | Before sharing, mean ms | Final mean ms | Change | Before / final CPU lighting union ms |
| ------------------------ | ----------------------- | ------------- | ------ | ------------------------------------ |
| sparse-1                 | 1.896                   | 1.993         | +5.09% | 0.136 / 0.155                        |
| sparse-4096              | 9.245                   | 9.558         | +3.39% | 2.295 / 2.161                        |

#### Benchmarks with Tracy

Existing `out/build-tracy-ninja`, Tracy ON. Treat these as attribution captures,
not native throughput or the expected cost of a non-Tracy release. Nested
CPU/GPU scopes are inclusive and must not be added together.

| Workload                  | Mean / p95 / p99 ms      | Preparation ms | Queue lock wait / held ms | Registry pin lock wait / held ms | Block spread |
| ------------------------- | ------------------------ | -------------- | ------------------------- | -------------------------------- | ------------ |
| shadow-share-incompatible | 32.705 / 35.875 / 36.421 | 0.120          | 0.002 / 0.101             | 0.002 / 0.003                    | 3.17%        |
| shadow-share-moving       | 8.653 / 10.417 / 10.946  | 0.038          | 0.009 / 0.291             | 0.010 / 0.009                    | 1.14%        |
| shadow-share-partial      | 30.781 / 33.324 / 35.726 | 0.115          | 0.002 / 0.098             | 0.002 / 0.002                    | 3.58%        |
| shadow-share-small        | 4.134 / 5.853 / 6.278    | 0.010          | 0.001 / 0.062             | 0.002 / 0.002                    | 4.90%        |
| shadow-share-static       | 7.935 / 10.119 / 10.966  | 0.042          | 0.002 / 0.084             | 0.002 / 0.002                    | 14.40%       |
| shadows-4-8               | 16.516 / 21.691 / 25.260 | 0.066          | 0.001 / 0.063             | 0.001 / 0.001                    | 35.57%       |
| shadows-moving            | 19.865 / 24.565 / 26.524 | 0.069          | 0.008 / 0.346             | 0.009 / 0.009                    | 14.36%       |
| sparse-1                  | 2.148 / 3.302 / 3.633    | 0.002          | 0.001 / 0.041             | 0.001 / 0.001                    | 4.66%        |
| sparse-4096               | 24.172 / 27.163 / 28.615 | 0.165          | 0.001 / 0.069             | 0.001 / 0.001                    | 1.84%        |

Lock values are accumulated per frame, including native queue submission inside
the queue critical section. They are not all mutex contention. The numeric
records retain full per-stage GPU and CPU distributions, staging traffic,
allocator committed/slack bytes and process device-memory observations.

#### Memory and submissions of shared shadows

Each unique native resource is counted once from D3D12 allocation information.
Pending-retirement bytes are a subset of native bytes, never an extra total.
Spare capacity excludes closing chunks and layers still held by retiring slots.
The table samples the end of each timed window; budget peaks are separately
retained in the numeric records.

| Workload / path                      | Shadow native / spare / pending MiB | Aliases / live versions | Canonical records / bytes | Version / prepared payload bytes |
| ------------------------------------ | ----------------------------------- | ----------------------- | ------------------------- | -------------------------------- |
| shadow-share-incompatible / deferred | 50.000 / 45.625 / 0.000             | 24 / 24                 | 13 / 2704                 | 16192 / 28528                    |
| shadow-share-moving / deferred       | 40.000 / 36.500 / 0.000             | 24 / 12                 | 13 / 2704                 | 8112 / 28912                     |
| shadow-share-moving / forward        | 40.000 / 36.500 / 0.000             | 24 / 12                 | 13 / 2704                 | 8112 / 28912                     |
| shadow-share-partial / deferred      | 40.000 / 36.500 / 0.000             | 23 / 12                 | 13 / 2704                 | 8096 / 28384                     |
| shadow-share-small / deferred        | 40.000 / 39.375 / 0.000             | 4 / 2                   | 3 / 624                   | 1296 / 4208                      |
| shadow-share-static / deferred       | 40.000 / 36.500 / 0.000             | 24 / 12                 | 13 / 2704                 | 8096 / 28528                     |
| shadow-share-static / forward        | 40.000 / 36.500 / 0.000             | 24 / 12                 | 13 / 2704                 | 8096 / 28528                     |
| shadows-1-1 / deferred               | 40.000 / 39.375 / 0.000             | 2 / 2                   | 3 / 624                   | 1296 / 2104                      |
| shadows-4-8 / deferred               | 40.000 / 36.500 / 0.000             | 12 / 12                 | 13 / 2704                 | 8096 / 14264                     |
| shadows-moving / deferred            | 40.000 / 36.500 / 0.000             | 12 / 12                 | 13 / 2704                 | 8144 / 14480                     |

The 4-point/8-spot one-view case and the compatible two-view sharing case use
the same **40 MiB** of physical shadow chunks. Twelve maps occupy **3.5 MiB** of
layers, leaving **36.5 MiB** spare under the unchanged chunk policy. A second
view at incompatible half resolution adds **10 MiB**, giving **50 MiB** total.
This is allocation evidence; warm cached maps do not imply a raster-time saving.

The native tight-budget test rejects spare capacity, admits exactly six cube
layers, removes the light and advances five frames. It then observes **6,291,456
closing native bytes** retained by a diagnostic texture reference; the charge
and observed backing disappear after the last reference is released. The
retained-content test also reads the original depth after five frame-slot
rollovers and distinguishes it from updated content. Debug-layer tests cover the
cold, warm, reordered, incompatible, deferred, forward and translucent paths.

The forced copy-on-write native case holds an unsubmitted retained readback
while advancing five frame slots and changing the caster. It measures exactly
**two versions/two chunks, 128 MiB**, then returns to **one version/one chunk,
64 MiB** after releasing the retained content and advancing five more frames.
The old depth remains readable and differs from the new depth; one additional
reader-blocked copy-on-write decision is recorded. This is a bounded peak and
release measurement, separate from the warm moving-light in-place results.

CPU payload columns include actual canonical record objects, immutable version
objects and vector capacities; they exclude allocator/control-block/node
overhead. They are not whole-heap totals. Debug allocation diagnostics include
iterator support and count shared-CRT allocations on the rendering thread only;
per-mode warm counts are recorded in the test JSON and summarized below.

| Selected native deferred row | Lighting live / peak MiB | Lighting / shared staging KiB per frame |
| ---------------------------- | ------------------------ | --------------------------------------- |
| shadow-share-moving          | 44.883 / 45.133          | 70.214 / 53.135                         |
| shadow-share-static          | 44.883 / 45.133          | 62.245 / 53.135                         |
| sparse-4096                  | 4.133 / 6.383            | 590.351 / 18.880                        |

Whole-allocator inventory for the final 4,096-light deferred row (not
lighting-only storage):

| D3D12 segment | Allocation / committed / spare block MiB |
| ------------- | ---------------------------------------- |
| local         | 652.949 / 652.949 / 0.000                |
| non_local     | 32.250 / 128.375 / 96.125                |

| Debug warm two-view path | Allocations/frame range | Requested bytes/frame range |
| ------------------------ | ----------------------- | --------------------------- |
| Deferred                 | 11078–11548             | 554546–601740               |
| Forward                  | 9420–9488               | 484086–486166               |
| Translucent              | 9424–9485               | 497042–500338               |

Cumulative counters below are differenced across the timed window and divided by
its frame count. Queue counters describe successfully accepted graphics-queue
work, including non-shadow passes; private receipt markers exclude existing
legacy/frame-end signals. Uncertain submissions are tested separately and are
not reported as successful work. Cache misses are acquisition decisions and can
precede a failed producer; these qualified rows have no such failures.

| Workload / path                      | Hits / misses per frame | In-place / COW per frame | Accepted batches / private signals / dependency waits |
| ------------------------------------ | ----------------------- | ------------------------ | ----------------------------------------------------- |
| shadow-share-incompatible / deferred | 24.000 / 0.000          | 0.000 / 0.000            | 6.000 / 4.000 / 0.000                                 |
| shadow-share-moving / deferred       | 12.000 / 12.000         | 12.000 / 0.000           | 18.000 / 16.000 / 0.000                               |
| shadow-share-moving / forward        | 12.000 / 12.000         | 12.000 / 0.000           | 18.000 / 16.000 / 0.000                               |
| shadow-share-partial / deferred      | 23.000 / 0.000          | 0.000 / 0.000            | 6.000 / 4.000 / 0.000                                 |
| shadow-share-small / deferred        | 4.000 / 0.000           | 0.000 / 0.000            | 6.000 / 4.000 / 0.000                                 |
| shadow-share-static / deferred       | 24.000 / 0.000          | 0.000 / 0.000            | 6.000 / 4.000 / 0.000                                 |
| shadow-share-static / forward        | 24.000 / 0.000          | 0.000 / 0.000            | 6.000 / 4.000 / 0.000                                 |
| shadows-1-1 / deferred               | 2.000 / 0.000           | 0.000 / 0.000            | 4.000 / 2.000 / 0.000                                 |
| shadows-4-8 / deferred               | 12.000 / 0.000          | 0.000 / 0.000            | 4.000 / 2.000 / 0.000                                 |
| shadows-moving / deferred            | 0.000 / 12.000          | 12.000 / 0.000           | 16.000 / 14.000 / 0.000                               |

#### Application scenes

Captured implementation in the existing Ninja Release builds; 2560x1400,
uncapped, VSync/debug layer off, the settings of the first baseline/camera,
20–50 s of each 55 s capture. Native intervals use the 1 ms CPU scene-completion
log method; Tracy intervals use GPU frame markers. Compare within each mode. All
four final runs verify binary/input hashes before and after, retain slow frames,
and close normally with exit code 0.

| Scene / mode        | First mean ms | Final mean / p95 / p99 ms | Final FPS | Change  | Block spread |
| ------------------- | ------------- | ------------------------- | --------- | ------- | ------------ |
| Sponza / native     | 62.229        | 29.451 / 31.000 / 32.000  | 33.95     | -52.67% | 0.70%        |
| Sponza / tracy      | 63.492        | 29.975 / 30.607 / 31.169  | 33.36     | -52.79% | 0.45%        |
| Instancing / native | 27.416        | 14.606 / 16.000 / 17.000  | 68.46     | -46.72% | 0.29%        |
| Instancing / tracy  | 36.319        | 15.346 / 15.895 / 16.297  | 65.16     | -57.74% | 0.17%        |

| Scene      | GPU stage                       | First mean ms | Final mean ms |
| ---------- | ------------------------------- | ------------- | ------------- |
| Sponza     | Vortex.Stage8.ShadowDepths      | 3.470         | 3.861         |
| Sponza     | Vortex.Stage12.DeferredLighting | 46.309        | 17.651        |
| Sponza     | Vortex.Stage18.Translucency     | 7.726         | 3.420         |
| Instancing | Vortex.Stage8.ShadowDepths      | 0.288         | 0.207         |
| Instancing | Vortex.Stage12.DeferredLighting | 32.413        | 13.481        |

The earlier accepted matrix-access checkpoint was cheaper: Sponza native
**23.735 ms**, Tracy **24.327 ms**; Instancing native **13.677 ms**, Tracy
**14.634 ms**. The later coherent hardware-PCF implementation uses the approved
Low/Medium/High/Ultra **1/5/29/29** comparison mapping. The closest Sponza Tracy
run before shadow sharing was **36.519 ms**. An earlier run with sharing was
native **29.366 ms** and Tracy **29.753 ms** for Sponza, and **16.434 / 15.347
ms** for Instancing.

### What each change brought

#### Lighting from clusters

[One pass that lights from cells](../../../../design/vortex/gpu-scene/lighting-from-clusters.md)
replaced one volume for each light. GPU time of the whole frame, median of three
runs of 240 frames each, or 480 for sparse-1024, native Release on a Radeon RX
9070 XT, on the same day and machine. The volumes are those of commit
`15455627e`.

| Recipe            |  Volumes | Clusters | Change |
| ----------------- | -------: | -------: | -----: |
| sparse-64         | 0.711 ms | 0.746 ms |    +5% |
| dense-64          | 0.720 ms | 0.731 ms |    +2% |
| sparse-256        | 0.994 ms | 0.844 ms |   -15% |
| dense-256         | 0.977 ms | 0.938 ms |    -4% |
| sparse-1024       | 1.532 ms | 1.054 ms |   -31% |
| sparse-4096       | 2.006 ms | 1.193 ms |   -41% |
| orthographic-1024 | 1.455 ms | 1.001 ms |   -31% |
| shadows-4-8       | 1.536 ms | 1.065 ms |   -31% |
| 4k-1024           | 5.344 ms | 4.028 ms |   -25% |
| 4k-4096           | 5.921 ms | 4.178 ms |   -29% |

- **With 64 lights** the frame is 0.01 to 0.04 ms slower: the pass goes over all
  pixels, also where no light reaches.
- **The picture** of three of the recipes was compared with that of the same
  pass without cells, which gives each pixel all lights. It is the same, bit for
  bit. That of the volumes was off by more than 0.5% in 110 to 208 of 2 million
  pixels.
- **New Sponza** in RenderScene went from 71 frames per second to between 70
  and 80. Its work on the GPU takes 12 to 13 ms, of which lighting is 5.2 to 5.7
  ms. What swings is the time that the GPU waits between frames.

#### Shadow maps of local lights in one job

[One job for the maps of all local lights](../../../../design/vortex/gpu-scene/shadow-maps.md)
replaced a command list for each local light and a culling for each side. In the
player at 2560 × 1440, native Release on a Radeon RX 9070 XT. Median of two runs
of 5 seconds for each build, in turn, each begun with less than 7% load on the
CPU and 3% on the GPU. The build before is that of commit `a5e34b41d`. In the
city, a box moves beside each local light, so every map is drawn in every frame.

| Scene                  | Maps of local lights before | Maps of local lights now | Frames per second |
| ---------------------- | --------------------------: | -----------------------: | ----------------- |
| City, no local light   |                           - |                        - | 92 before, 91 now |
| City, 16 local lights  |                      8.3 ms |                  0.20 ms | 18 before, 92 now |
| City, 64 local lights  |                     30.3 ms |                  0.69 ms | 3 before, 82 now  |
| City, 144 local lights |            The program ends |                  1.32 ms | 81 now            |
| `LampQuay`, 144        |            The program ends |                  0.78 ms | 116 now           |

- **Before** there was one time for the maps of the sun and of the local lights.
  The 1.47 ms of the sun in the city are taken off here.
- **The picture** of the city without local lights is the same, bit for bit.

#### Still maps of local lights

What never moved is
[drawn once and then copied](../../../../design/vortex/gpu-scene/shadow-maps.md#when-a-light-has-two-maps),
and only the sides that something touches are worked on. Both scenes have 144
local lights with something that moves beside each. In the player at 2560 ×
1440, Release with Tracy on a Radeon RX 9070 XT, with less than 4% load on the
CPU before each run. Mean of a frame, from two runs of 5 seconds that differ by
less than 3%:

| GPU, all maps of local lights | Without still maps | With still maps |
| ----------------------------- | -----------------: | --------------: |
| `LampQuay`                    |            0.48 ms |         0.22 ms |
| City                          |            0.44 ms |         0.15 ms |

**On the CPU**, `LampQuay` needs 0.46 to 0.51 ms in the median frame, and 0.49
to 0.55 ms in the mean, from thirteen runs. Of this, 0.05 ms find what is
outdated and choose the maps. About half of the rest are the copies, some 600 of
them: each moving thing also reaches the lights beside its own.

**The memory of all lighting and shadows**, of the 4 GiB that are allowed:

| Scene                                   | Without still maps | With still maps |
| --------------------------------------- | -----------------: | --------------: |
| City, no local light                    |            126 MiB |         126 MiB |
| City, 144 local lights                  |            391 MiB |         649 MiB |
| `LampQuay`, 144 local lights            |            204 MiB |         402 MiB |
| Harbour, 1,000 lights, everything moves |            175 MiB |         175 MiB |

In the harbour the lights move themselves, so nothing is copied.

#### Reading the shadow matrices from the buffer

The shader copied the six matrices of a cube shadow to a local array. It now
reads the one it needs from the buffer. Matched pair, same libraries, only the
shader archive differs: New Sponza goes from 65.277 to 23.735 ms per frame,
**64% less**.

| Stage, mean ms    | New Sponza       | Instancing       |
| ----------------- | ---------------- | ---------------- |
| Point lights      | 45.288 to 11.593 | 26.433 to 9.920  |
| Deferred lighting | 46.309 to 12.580 | 32.413 to 10.986 |
| Translucency      | 7.726 to 1.940   | not executed     |

#### The better point-shadow filter costs time

[Cube hardware filtering](../../../../design/vortex/point-shadow-filtering.md)
replaced nine manual comparisons. At High it makes 29 comparisons. The
maintainer accepted the cost for the quality.

| New Sponza with Tracy, 2560x1400 | Nine comparisons | 29 comparisons |
| -------------------------------- | ---------------: | -------------: |
| Frame                            |        24.125 ms |      31.606 ms |
| Point lights                     |        11.561 ms |      17.430 ms |
| Translucency                     |         1.928 ms |       3.380 ms |
| Shadow depth                     |         3.673 ms |       3.724 ms |

#### A smaller shader for point lights without a size

A light with a source radius of exactly zero uses a shader of 20,664 bytes
instead of 25,484. Point-light work falls from 17.317 to 16.223 ms in New
Sponza. No gain on the whole frame was established: the control run varied by
9%.

#### Fewer allocations and pipeline switches

Labels no longer allocate for each light, scratch memory is reused, and lights
are grouped by pipeline state: 704 light draws need 2 pipeline switches.
Gathering reuses the world positions that the scene already computed. Spot
directions keep their chain of rotations, because a matrix with scale or shear
would change them.

| 4,096 lights, deferred, without Tracy | Before    | Submission changes | And gathering changes |
| ------------------------------------- | --------- | ------------------ | --------------------- |
| Lighting processor time               | 4.708 ms  | 2.494 ms           | 2.295 ms              |
| Recording deferred lights             | 2.620 ms  | 0.378 ms           | 0.492 ms              |
| Gathering lights                      | 1.163 ms  | 1.154 ms           | 0.894 ms              |
| Frame                                 | 10.669 ms | 9.822 ms           | 9.245 ms              |

The first column is a noisy run (14%), so the frame times show no isolated gain.

## Sky lighting

### Captured sky

Measured on 2026-09-27: 120 warmup + 1,800 frames at 60 Hz. All cost, latency
and population gates pass. Isolated runs use stable base core clocks (1,440 MHz;
observed memory 9,501 MHz); 1920×1080 scene runs use default power. Formats,
samples and limits follow
[the performance contract](../../../../design/vortex/captured-sky-ibl.md#43-performance-and-latency-gates).

| Workload           | IBL GPU p95 / p99 (ms) | Whole-frame GPU p95 / p99 (ms) | First-use wall / IBL GPU (ms) |
| ------------------ | ---------------------: | -----------------------------: | ----------------------------: |
| Isolated authoring |          0.430 / 0.656 |                              — |                39.813 / 0.444 |
| Isolated runtime   |          0.172 / 0.175 |                              — |                30.258 / 0.454 |
| Static scene       |                  0 / 0 |                  8.581 / 9.726 |                88.156 / 0.376 |
| Runtime scene      |          0.228 / 0.242 |                  8.739 / 9.652 |                88.871 / 0.330 |
| Authoring scene    |          0.419 / 0.778 |                  8.858 / 9.994 |                89.606 / 0.377 |

CPU recording p95 is 0.966/0.951 ms for isolated authoring/runtime. Whole-scene
CPU p95 is 5.477/5.963/6.134 ms for static/runtime/authoring. First-use wall
time includes initialization; scene geometry uploads may still be pending
afterward. Runtime completes within three submitted frames with source age at
most four; all 1,800 authoring updates publish in their submitted frame. Static
work remains zero. Product memory/registrations remain constant: 9,125,888 bytes
/ 140 for static, and 18,235,392 bytes / 152 for either changing scene, with at
most two product slots.

The same-binary authoring control measures 4.653/11.876 ms p95/p99 under dynamic
power versus 0.430/0.656 ms at stable base clocks. This establishes the isolated
workload's power-state sensitivity; it does not change production power policy.
The benchmark restores normal power at exit and records `stable_power` in its
result. Its summary command returns failure when a cost or latency gate fails.

Reproduce isolated authoring/runtime with `OXYGEN_IBL_STABLE_POWER=1` and the
existing benchmark commands. For default-power scenes run
`IblSceneBenchmark.DISABLED_Static`, `DISABLED_Runtime` and `DISABLED_Authoring`
separately, then `tools/vortex/SummarizeIblScene.py <run-directory>`. Use a
fresh ignored output directory per run.

### Size of a specified cubemap

Specified-cubemap scaling uses four serial native Release runs on the reference
RTX 3080. Each measures **1,800 immediate updates at 60 Hz after 120 warmup
frames**. No new timing threshold applies to these sizes; the gates apply to the
128-face captured sky above.

| Face size | Producer GPU mean / p95 / p99 | Retained product placement |
| --------- | ----------------------------- | -------------------------- |
| 64        | 0.232 / 0.338 / 0.352 ms      | 5.00 MB                    |
| 128       | 0.605 / 1.266 / 1.568 ms      | 17.19 MB                   |
| 256       | 1.902 / 5.545 / 6.501 ms      | 65.95 MB                   |
| 512       | 3.823 / 4.988 / 5.699 ms      | 260.59 MB                  |

Storage includes two processing slots, scratch and the shared BRDF; source and
upload buffers are excluded. Each run holds **two allocations and 21
registrations** through the warm window and validates complete finite GPU
metadata afterward. These are direct-producer scaling runs, not the budgeted
scene scheduler.

### Atmosphere and fog

Seven corrections of the atmosphere and the fog cost almost nothing. Measured at
1920×1080 with default power. M01 records 12,000 warmed frames; the IBL
authoring scene records 1,800 at 60 Hz.

| Workload / affected GPU scope    | Before mean / p95 (ms) | After mean / p95 (ms) |
| -------------------------------- | ---------------------: | --------------------: |
| M01 / volumetric fog             |          0.133 / 0.131 |         0.130 / 0.130 |
| M01 / AP volume                  |          0.105 / 0.101 |         0.099 / 0.101 |
| M01 / AP composition             |          0.200 / 0.201 |         0.200 / 0.201 |
| M01 / fog composition            |          0.212 / 0.218 |         0.201 / 0.201 |
| M01 / sky                        |          0.007 / 0.011 |         0.007 / 0.008 |
| Authoring / distant sky          |          0.014 / 0.014 |         0.016 / 0.017 |
| Authoring / captured distant sky |          0.012 / 0.014 |         0.015 / 0.017 |
| Authoring / AP volume            |          0.190 / 0.202 |         0.191 / 0.208 |
| Authoring / AP composition       |          0.214 / 0.243 |         0.230 / 0.253 |
| Authoring / fog composition      |          0.232 / 0.373 |         0.233 / 0.252 |
| Authoring / sky                  |          0.007 / 0.011 |         0.006 / 0.008 |

All frames have valid timestamps; no samples are trimmed. The largest mean
increase is **0.0165 ms** in authoring AP composition. The two distant-sky
passes each add about **0.002–0.003 ms**; these costs do not warrant additional
complexity or reduced quality. The authoring workload passes its existing IBL
gates: update GPU union **p95 0.459 / p99 0.770 ms**, 1,800 same-frame
publications, source age zero, two unchanged product slots and stable product
allocation bytes. M01 completes its 12,000-frame measurement window.

## Scene preparation

What the CPU needs for the shapes of a scene in one frame. Each shape has three
draws, and all of them cast shadows. The GPU is a fake, so the time of a driver
is not in it. `Oxygen.Vortex.ScenePrep.Benchmarks` ran each case five times. The
mean of the still cases varied by less than 2%, and that of the moving ones by
less than 4%. The rest of the machine used less than 5% of the processor.

| Case                                          |    Time |
| --------------------------------------------- | ------: |
| 4,000 shapes, nothing changes, one view       |  8.9 µs |
| 4,000 shapes, nothing changes, two views      | 17.6 µs |
| 100,000 shapes, nothing changes, one view     |  215 µs |
| 4,000 shapes, all of them move, one view      |  446 µs |
| 4,000 shapes, only the choice of their LODs   |  6.0 µs |
| 100,000 shapes, only the choice of their LODs |  157 µs |

The row in which all shapes move was measured again when shadows no longer
needed a hash of all casters. It is the median of three runs. The update of the
scene itself is not measured here.

### Shadow maps of local lights

What the CPU needs in one frame to find the shadow maps that are outdated and to
choose the maps of one view. Drawing them is not in it. Each case ran three
times, and the median is given. The rest of the machine used about 1% of the
processor.

| Case                                                |   Time |
| --------------------------------------------------- | -----: |
| 144 local lights, 4,000 shapes, nothing changes     | 2.1 µs |
| 144 local lights, 4,000 shapes, one of them moves   | 2.2 µs |
| 144 local lights, 4,000 shapes, all of them move    | 162 µs |
| 1,000 local lights, 10,000 shapes, all of them move | 692 µs |

With hashes of all casters, the case in which 4,000 shapes move took 540 µs.

### Point and spot lights

What the CPU needs in one frame to find the local lights that changed, make
their rows and send them, once for all views. It was measured in the same way,
with half of the local lights as spot lights. The mean varied by less than 1.5%.

| Case                                   |   Time |
| -------------------------------------- | -----: |
| 1,000 local lights, nothing changes    | 0.1 µs |
| 10,000 local lights, nothing changes   | 0.1 µs |
| 1,000 local lights, one of them moves  | 9.5 µs |
| 10,000 local lights, one of them moves |  70 µs |
| 1,000 local lights, all of them move   | 176 µs |
| 10,000 local lights, all of them move  | 2.2 ms |

When one local light changed, the revisions of all are compared.

### The harbour in the player

The mean time of the CPU in one frame, for 4,000 crates and 1,000 local lights,
half of them spot lights. 144 of the lights have shadows. The player showed them
in 2560 × 1440 with one view, in a Release build with Tracy, which recorded
1,350 to 2,350 frames of each case. The rest of the machine used less than 3% of
the processor. A second run differed by less than 5%, and by 3 µs where nothing
moves.

| What                               | Nothing moves | One crate with its light moves | Everything moves |
| ---------------------------------- | ------------: | -----------------------------: | ---------------: |
| Shapes and draws                   |         21 µs |                         120 µs |           596 µs |
| Local lights                       |        0.3 µs |                          14 µs |           204 µs |
| Shadow maps and their references   |          8 µs |                          29 µs |           197 µs |
| **Together**                       |     **29 µs** |                     **163 µs** |       **996 µs** |
| Not in it: the places in the scene |          3 µs |                           6 µs |           690 µs |

Drawing is not in it: to record the passes and to send them to the GPU.

With still maps, it was measured again. When everything moves, it takes 0.83 to
0.94 ms together: when all lights are others, nobody has to search for the
shapes near them.

**The scene color is used again** from frame to frame in scenes with a sky
light. Before, the pass for it kept the texture of the last frame, so a new one
of 59 MB was made in each frame. In the harbour with nothing moving, the player
now draws 3,640 to 3,750 frames in 5 seconds, and not 1,920 to 1,990.
