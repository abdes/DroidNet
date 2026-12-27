# Lighting service

**Status:** built. This design owns data, execution, publication and failure
semantics. The reasons and the source evidence are in the
[lighting decisions](lighting-decisions.md), the layouts in the
[GPU ABI contract](lighting-gpu-abi.md), and every authored field in the
[property inventory](lighting-properties.md).

## 1. Scope and responsibility

LightingService owns shared lighting preparation, per-view light access and
deferred direct-light evaluation. EX07 owns review, repair, optimization and
validation of this complete path, including pre-existing defects and necessary
dependencies in scene/editor input, shaders, shadows and resource lifetime. Both
correctness and performance must pass; an existing limitation is repair work.

| Stage/consumer | Responsibility                                                                                                                                                                      |
| -------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Stage 6        | Prepare shared immutable light records and record/publish per-view culling products before their first consumer.                                                                    |
| Stage 12       | Evaluate deferred direct lighting into SceneColor from the canonical frame-light selection. One pass [reads the clusters](../proposals/gpu-scene/lighting-from-clusters.md) for it. |
| Forward        | Consume the same physical records, relevant per-view lists and matching shadows, including supported translucent receivers.                                                         |
| Stage 13       | Indirect/IBL ownership stays under its [own contract](captured-sky-ibl.md#1-ownership-and-scope). Stage 12 records direct lighting only; the ambient bridge is removed.             |

Use existing renderer, LightingService, ShadowService, publication, allocator,
recorder and fence-retirement owners. The service does not own scene light
objects or elect another sun. No legacy renderer, compatibility payload, hidden
preview light or separate lighting framework is introduced. Qualification uses
opt-in tests/benchmarks observing the production paths.

The [architecture](architecture.md),
[directional/shadow authoring contract](editor-rendering.md#3-independent-directional-array-and-atmosphere-assignments)
and [PBR specification](physically-based-rendering.md) remain authoritative.
Ground UE5.7 parity comparisons in the matching local `PrepareForwardLightData`,
`ComputeLightGrid` and `RenderLights` source/shader families under
`F:/Epic Games/UE_5.7/Engine`; record exact references with the implementation.
Compilation, historical sketches and prior milestone evidence do not close EX07.
A parity/quality gap remains open unless its changed scope is explicitly
accepted; routine corrections remain EX07 responsibility.

## Exposure-package light calibration

The
[physical equations](physically-based-rendering.md#physical-light-conversion)
remain directional lux, point flux divided by 4*pi, spot flux divided by the
integrated squared cone profile, inverse-square attenuation with quartic range
fade, the 1 mm numerical guard and zero contribution at zero separation. Reject
zero-solid-angle spots and preserve the equal-angle hard-cone limit.

Keep authored lux/lumens and per-light compensation in the canonical CPU
selection. Apply validated compensation and physical conversion once at the
shared evaluation-data boundary. Both shading families use the same resolved
values, receiver cosine and production BRDF convention. Keep source radius
separate from the numerical guard. Packed albedo/normal/roughness/specular,
working color space and tint energy enter the independent reference; roughness
does not remove dielectric specular. Light records never contain view exposure.
Apply frame-pinned P once at HDR writes and preserve the
[HDR contract](scene-textures.md#exposure-hdr-domain-and-format-inventory).

Approved EX07A D2 removes the local attenuation-model selector and custom decay
exponent across all APIs, persistence, tools and consumers. There is one
physical punctual-light model; do not retain artistic alternatives or an ignored
selector. Local source radius controls analytic diffuse horizon and specular
highlight response. Range and spot attenuation use the source center. Both
shading families share correlated GGX, Schlick Fresnel, view-dependent energy
compensation and normalized diffuse with specular energy preservation. The
[PBR specification](physically-based-rendering.md#production-local-lighting-and-brdf-model-2)
owns the source/BRDF equations and measurement conventions. Directional CSM's
independent distribution exponent remains supported.

Shared family preparation captures source identity/properties before environment
or per-view work. Resolve compensated physical sources once; atmosphere consumes
those values and returns derived transmittance metadata for the same identities.
Publishing that metadata must not create a second intensity/selection authority.
Do not let the first view's shading/capability variant mark preparation complete
for a later lit view without publishing its required products.

## 2. Canonical data and interfaces

### 2.1 Owners

C++ paths are under `src/Oxygen/Vortex/`; shaders are under
`src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/`.

| Owner                                                                                      | Responsibility                                                                         |
| ------------------------------------------------------------------------------------------ | -------------------------------------------------------------------------------------- |
| `SceneRenderer/SceneRenderer.*`, `Types/FrameLightSelection.h`                             | Select the directional lights of the frame.                                            |
| `Lighting/Internal/{SceneLights,LightStages,LightRows,ActiveLights,PreparedLights}.*`      | Keep the point and spot lights of a scene, and send what changed.                      |
| `Lighting/LightingService.*`, `Lighting/Types/FrameLightingInputs.h`                       | Prepare shared data, schedule per-view GPU work and expose valid publications/results. |
| `Lighting/Internal/LightGridBuilder.*`                                                     | Derive grid metadata and conservative assignment inputs; own no scene state.           |
| `Lighting/Internal/ForwardLightPublisher.*`, `Types/LightingFrameBindings.h`               | Own light/list allocations and per-view binding publication.                           |
| `Lighting/Types/{DirectionalLightForwardData,ForwardLocalLightRecord,LightGridMetadata}.h` | Canonical records/grid semantics and matching CPU/HLSL ABI.                            |
| `Lighting/Passes/DeferredLightPass.*`                                                      | Light all opaque surfaces of a view from the records and the cells.                    |
| `Shadows/`, `Shadows/Types/Generated.ShadowContracts.h`                                    | Indexed per-light shadow products, status and lifetime.                                |
| `Contracts/Lighting/`, `Services/Lighting/`                                                | Matching decoders, culling, physical evaluation and shader entry points.               |

Extend these owners in place; add a service-owned grid-recording pass where
needed for actual GPU work. There is no second public forward-light package
layered over `LightingFrameBindings`.

### 2.2 Frame selection and identity

`FrameLightSelection` contains the ordered directional lights, the scene
generation and the selection revision, which is another one when any light is
different. Point and spot lights stay on the GPU in
[LightRows](../proposals/gpu-scene/README.md#lightrows): each has an index that
it keeps as long as it lives, and only what changed is sent. The active ones are
in a list. Both kinds retain `scene::NodeHandle source_node`, including its node
generation, for CPU mutation, errors and shadow association. Use integer fields
for indices, flags and enums rather than encoding them as floats.

Resolve effective node visibility and `affects_world` before selection. Gather
directional lights, and bring the rows of the others up to date, once for the
whole active-view family, including auxiliary/offscreen views; main-view
visibility cannot discard another view's lights. Per-view culling derives lists
without modifying selection. Shadow caster eligibility is separate and includes
contributing off-screen casters. Resolve geometry cast/receive rules
independently of light eligibility.

Inputs include each resolved camera/projection, content rectangle, near/far
conventions and view lifetime. Transform, hierarchy, effective visibility,
participation, parameter and role edits invalidate the correct products. Scene
replacement cannot reuse old identities or assume transform edits will repair
otherwise missing invalidation.

### 2.3 Directional-light authority

Publish all eligible directionals in an explicitly counted array. None/Primary/
Secondary is optional atmospheric assignment, not a direct-light eligibility
filter. Two explicit sources support dual suns or sun-and-moon. A lone Secondary
keeps its slot. Validate assignment conflicts across stored components,
including inactive ones, before accepting a revision.

Each record carries direction-to-source, resolved physical intensity, linear
color, flags and explicit atmosphere/transmittance metadata. Shadow association
references source identity, not atmosphere slot or draw order. Both rendering
families evaluate every eligible record. Count zero is valid with no usable
directional-array binding; it does not invalidate local lights.

Only explicitly requested demo actions infer assignments or inject preview scene
lights. They respect authored assignments and ordinary scene lifetime.
Production selection and shaders never silently elect or manufacture a sun.

### 2.4 One local-light GPU contract

The [wire tables](lighting-gpu-abi.md) specify local/directional records,
bindings, metadata, ranges, status and complete dynamic shadow-family offsets.
Those tables own the implemented layouts, assertions and GPU sentinel checks;
the A checkpoint records their validation. There is no second shipping payload.

`ForwardLocalLightRecord` and its HLSL counterpart own one canonical point/spot
evaluation record. Culling decodes it or an explicitly derived typed bounds
buffer with a one-to-one index mapping. A compact bounds buffer is derived data,
not another authored-light authority.

| Semantic group | Required meaning                                                                                       |
| -------------- | ------------------------------------------------------------------------------------------------------ |
| Influence      | World position, effective range and derived inverse range where consumed.                              |
| Direction/cone | Defined emitted-ray direction, stable `sin²(theta/2)` cone parameters and point/spot kind.             |
| Evaluation     | Linear color, resolved physical intensity, supported attenuation parameters and source-radius meaning. |
| Association    | Typed flags and the index of the light; view-specific shadow lookup is separate from physical data.    |

The incompatible historical 96-byte payloads and disconnected culler are
retired. The active local evaluation record is 80 bytes, with integer kind,
flags and light index. Same-size assertions or pointer casts do not prove ABI
compatibility; retain no alternate legacy payload/consumer.

EX07A freezes each record/binding's field types, units, offsets, stride,
alignment, reserved-zero bytes and invalid sentinels. C++ size/offset assertions
and a GPU sentinel decode test cover both local kinds, directionals and integer
flags/indices before consumer changes. Update writers/readers,
catalog/reflection tests and affected SDK consumers together. The frozen table
is the wire authority; no historical struct sketch or guessed final byte size is
normative.

### 2.5 Per-view publication

One `LightingFrameBindings` product routes through `ViewFrameBindings` and
identifies:

- Frame/selection and view-lifetime generations plus preparation/publication
  status.
- Shared directional/local SRVs, the list of active lights and explicit counts.
- Per-view cluster `(offset, count)` ranges and the complete local-index list.
- Grid dimensions, viewport-relative origin/extent and depth-slice parameters.
- Per-view light-to-shadow mapping and corresponding shadow publication.
- Validity/capacity data required for bounded reads and failure handling.

Use checked integer arithmetic before narrowing sizes/offsets to GPU fields.
Empty, disabled, pending and failed are distinct. Empty frames clear old
bindings. Counts and descriptors identify the executed product and its retained
generation. Reject nonempty selections without a scene lifetime identity,
invalid view IDs and duplicate IDs in the active-view family before publishing
any candidate. View ID zero is valid; only the typed invalid sentinel is
rejected. A scene-less empty publication remains valid and clears prior light
data. Directionals bypass local spatial culling. Lists are conservative for
every declared consumer; opaque-depth/normal rejection cannot silently exclude
valid translucent, two-sided or normal-mapped receivers.

Stage 12 may reuse validated spatial products as derived data. Canonical
selection and Stage 12 retain authority; Stage 6 does not become a second
deferred renderer. Stage 12 consumes the matching published GBuffer
material/normal/base-color/custom products, scene depth, view reconstruction and
shadow bindings. Preserve prior SceneColor contributions such as emissive: the
pass reads it, adds the sum of all lights once, and writes it back. Missing
required inputs fail the view instead of producing successful black output.

### 2.6 Operation and API boundaries

These operations define responsibilities; evolve existing entry points in place:

| Operation                | Contract                                                                                                                                            |
| ------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------- |
| Prepare frame            | Bring the rows of lights up to date and send what changed, validate selection and views, allocate view products; return structured success/failure. |
| Record view grid         | Receive the owning recorder and resolved view explicitly; record complete culling/list work and resource dependencies.                              |
| Publish for consumption  | Route a generation-qualified product with its recorded dependencies; CPU submission is not GPU completion.                                          |
| Record deferred lighting | Consume current view, selection and matching shadows; accumulate each direct contribution once.                                                     |
| Inspect status           | Return owned bounded diagnostics with pending/applied/failed generation and reason; expose no internal renderer headers or GPU ownership.           |

Keep editor-facing headers C++20-compatible and preserve native ownership. Use
established Result, logging and enum `to_string` conventions. Normal
preparation/evaluation introduces no blocking GPU readback.

## 3. GPU execution and synchronization

Stage 6 has shared CPU preparation and per-view GPU execution. Record culling
before the first forward/deferred consumer that needs its result, using
finalized view constants. Uploading CPU vectors alone does not establish spatial
culling.

1. Validate selection/views, reserve checked capacities and record source
   uploads.
2. Record per-view grid/list work on the existing graphics queue initially.
   Reset grid/status outputs or publish valid empty zero-count bindings without
   dispatch when no local lights require a grid. Two dispatches fill the cells,
   with explicit UAV ordering between them.
3. Transition outputs to first-consumer states. Establish producer fence/waits
   for cross-queue uploads. Async compute is a measured optimization with
   explicit ownership/dependencies, not an assumed free overlap.
4. ShadowService records shadow production. List construction need not wait for
   shadow texel writes; lighting sampling does. Keep selection/view generations
   consistent across light and shadow products. ShadowService builds dense
   reference arrays from the lights that the actual projection records name;
   LightingService must not predict indices with per-kind counters. After the
   shadow header/arrays publish successfully, attach these descriptors through a
   new immutable lighting header for that view. Validate the scene, selection,
   frame, view and build-status identities before attachment. Invalidate the CPU
   route on a failed replacement; previously recorded readers keep their own
   allocations until their fences retire. Missing required projections reject
   publication, including requests beyond an allocator's current capacity.
5. Forward and Stage 12 consume immutable data; output/composition and
   diagnostics accept only the corresponding valid view result.
6. Existing callbacks resolve submission/discard. Retain buffers, constants and
   descriptors until the final consumer fence completes.

Share source records, not view lists/projections/shadow mappings merely because
dimensions match. Grid lookup uses content-relative pixels and matching
projection-specific view depth. Test viewport offsets, partial tiles, reverse-Z,
orthographic projection and near/far boundaries.

The grid is built from the frustum and the lights alone. It never reads the
scene's depth or HZB, as in Unreal: a cluster then has the same lights whatever
is drawn, and translucent surfaces, fog and probes can use it as well as opaque
ones.

## 4. Capacity, failure and recovery

The [A capacity decision](lighting-decisions.md#d1--admission-capacities)
records approved D1/D6: a configurable **4 GiB** renderer-wide allocation
ceiling and **128 MiB** aggregate compact-index sublimit included within it.
These are uint64 byte ceilings, not preallocations; backend/driver availability
is an additional admission check. Original per-view/count proposals remain
withdrawn. The [shadow-memory design](shadow-memory.md) reduces unused storage
and duplication without changing these ceilings. Parent allocator admission
accounts for other engine commitments, pending growth and explicit headroom
(configurable `lighting_driver_headroom_bytes`, default **256 MiB** below the
driver-reported budget); the lighting ceiling is not a reservation. Record
unique resource requirements, committed heap/slack and process-local DXGI usage
separately. The backend adds D3D12MA's `WITHIN_BUDGET` hard-failure flag only to
allocations with an explicit budget owner. Untagged material textures and other
resources retain their requested allocator flags; the lighting admission policy
must not silently change their driver-residency behavior. Account across all
views, in-flight allocations and caches; do not retain fixed
four-point/eight-spot cutoffs. The complete-list range sentinel preserves every
light when compact indices exhaust their budget; invalid input/allocation/build
failures retain the failure behavior below. Its memory bound cannot be presented
as measured performance evidence.

Profile quantities are 4,294,967,296 and 134,217,728 bytes. The index ceiling
includes live, cached and retired index allocations, not one allowance per view
or frame. It may be configured to zero to use complete-list encoding; total
budget must be positive and index budget must not exceed it. Capacity is a
ceiling, not an instruction to allocate the full amount. Reserve complete
required records/bindings/status/shadow/contact products before optional
compact-list growth. Keep existing valid view leases; admit additional requests
in a stable family order independent of command-recording order, and fail only
affected views unless a shared product fails. Unused cached allocations are
reclaimable only after their fences permit it.

[Two dispatches](../proposals/gpu-scene/lighting-from-clusters.md#filling-the-cells)
fill the cells. `LightBoundsCS` writes the sphere of each light, seen from the
camera and made larger by the error of the computation. `LightBlocksCS` has one
group for a block of 4 x 4 x 4 cells: it finds the lights that touch the block,
tests them against each cell, and takes the memory for its lists from one
counter. Cells that have all lights of the block share one list. Point and spot
lights are spheres for the cells; perspective uses logarithmic depth slices and
orthographic uses signed linear slices.

Memory is given out in pages of 64 entries, to a block as a whole. A block whose
lists do not fit writes none of them: its cells use the complete-list sentinel,
and no list is ever partial. The counter goes on past the end, so it says how
much was needed. Completed GPU status readbacks drive subsequent growth with 25%
headroom, from a start of up to four indices per cell and a page per block;
allocation is capped by a fair share across active views and frame slots, actual
demand, available aggregate budget and the wire limit. Oversized storage is
retired through the existing reclaimer. Never reserve the full
`cluster_count * local_count` product as the cold allocation. Readbacks use the
existing manager and do not stall the CPU for sizing.

All counts/byte products/offsets are checked in uint64 before GPU narrowing. The
uint32 index sentinel reserves 0xffffffff: valid element indices are at most
0xfffffffe and a counted array has at most 0xffffffff elements, further limited
by its actual backend allocation/descriptor capacity. These are representation
bounds, not a claim that a memory-admitted arbitrary light count meets a timing
target. The plan's 1,024/4,096/dense/multiview workloads retain their measured
performance gates. Bound dispatch dimensions and per-workgroup work; do not
introduce unchecked count-dependent execution or silently truncate it.

Declare total-light, directional, per-view index-memory and shadow capacities
separately. They must accommodate the required qualification envelope. Existing
32-entry cells and four-point/eight-spot shadow arrays are audit inputs, not
automatic approval of final limits. EX07A publishes supported limits/reasons to
callers and freezes them before consumer implementation.

In-envelope inputs require complete lists using conservative sizing, compact
allocation and/or bounded overflow storage. A per-cell cap cannot authorize
discarding contributions. The chosen algorithm must satisfy this failure
contract:

| Failure point                                                              | Caller-visible behavior                                                                                                                     | Recovery/retained state                                                                                                        |
| -------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| Invalid edit/assignment, unsupported value or known hard scene-count limit | Reject the whole candidate through common ingress, identifying the light/field, reason and requested/allowed value.                         | Accepted scene/settings revision remains unchanged; corrected input is a new request.                                          |
| Cook/load validation                                                       | Reject the asset/candidate; never reinterpret fields or truncate lights silently.                                                           | Preserve the active scene if a replacement fails.                                                                              |
| CPU frame/view preparation or allocation                                   | Return failure for the affected view generation; publish no valid partial package. Include required/available capacity and failing stage.   | Keep authored data, invalidate stale bindings and retry on scheduled preparation when resources/capacity/input change.         |
| GPU-discovered overflow/build error                                        | Publish GPU invalid status in the same dependency chain; lighting/output reject incomplete data, with bounded asynchronous CPU diagnostics. | Rebuild within the supported capacity or report continuing failure; no synchronous readback stall or successful partial frame. |
| Recorder discard/device loss                                               | Discard pending publication and report failure; retire resources through submission/device lifetime.                                        | Rebuild through existing recovery with fresh view/resource generations.                                                        |

A failed view receives explicit failure presentation while application UI and
independently valid panes remain usable. GPU failure status must reach that
presentation decision in the same submission; later CPU readback is diagnostic.
A last-valid image is allowed only as an explicitly stale presentation
placeholder, never current HDR input, metering evidence or a successful
benchmark sample. Missing contributions cannot be presented as a normal current
image.

Default failure presentation is an explicit display-space error tile, with a
brief application-owned status label and details in normal diagnostics. Reuse
the output/compositor path; failure indication must not require another large
allocation or enter HDR metering. Offscreen results carry Failed and a reason,
never a successful capture of placeholder pixels. Stale-image presentation is
opt-in and visibly labelled; it is not the default recovery behavior.

Validity is sticky within a generation. Commit Valid only after every required
producer is complete in the dependency chain; grid completion alone is not
shadow/BRDF readiness. A later failure cannot be reset by another pass. Pending
history writes remain uncommitted until final validity; failed generations
cannot replace the last valid history. Submitted cross-queue uploads retain
their producer fences even if the consuming recorder is discarded. Recovery uses
the existing exposure/history discontinuity policy with fresh resource
generations, without fabricated samples or a synchronous diagnostic readback.

Shadow exhaustion never silently clears requested shadows. Reject a known
invalid candidate or fail view preparation as above. Dynamic camera/culling
changes must not introduce undocumented brightest-N selection or automatic
quality reduction.

Log transitions into failure with view/selection generation and cause at the
appropriate warning/error level; update when the cause changes and report
recovery once. Keep structured status/counts available without per-frame log
spam. Optional disabled lighting is valid absence. Fault tests verify the
application-visible outcome and recovery, not only the presence of an error
string.

### Supported limits

- 1,024 mixed lights is the primary qualification workload; 4,096 lights, dense
  overlap, 4K and multiple views are scaling cases, not a universal 60 FPS
  promise. The
  [results](../../src/Oxygen/Vortex/Benchmarks/results.md#many-lights) say what
  was measured.
- The configurable 4 GiB renderer allocation ceiling includes the 128 MiB
  aggregate index sublimit. Actual driver/resource availability also limits
  admission. These are ceilings, not allocations or throughput guarantees.
- Point/spot shadow counts are budget-driven; four/eight are benchmark subsets,
  not hard product limits. Explicit budget failure cannot silently drop shadows.
- Sharing requires identical local depth content and compatible allocation
  properties. Directional/contact products remain view-specific. Unsubmitted
  readers can require copy-on-write; backing-wide hazards can serialize work.
- Whole-process/device usage, native allocations, spare capacity and CPU payload
  bytes are distinct quantities. Debug CRT allocation counts are not Release
  heap totals. No long application run was measured.
- Noisy historical rows and differences below observed variability remain
  inconclusive. Full per-light Tracy overhead is not non-Tracy Release cost.

## 5. Authored-property coverage

The [LP01-LP32 inventory](lighting-properties.md) maps current native, script,
source/packed and editor ingress to target consumers, invalidation and owning
tests. Missing transport/consumers are explicitly identified. D2 approves
physical-only local attenuation and removal of the selector/custom exponent;
LP16/LP17 now track that strict migration. D3 approves physical local source
extent; D4 approves the common correlated-GGX/compensation model. Their detailed
equations and bounds are in the PBR owner; the
[reference tests](../../src/Oxygen/Vortex/test/Lighting/Reference/README.md)
measure how far the production model is from them. D5 retains hemispherical soft
spots; the inventory also freezes strict scene-v7 records and atomic ingress
obligations. Directional authority is already settled.

EX07A records every retained field's scene definition, editor/script ingress
where exposed, source/packed representation, default/domain, selection/GPU
member, consumer, mutation invalidation and positive/negative/round-trip tests.
A missing consumer or transport is a defect to repair, not a newly deferred
feature.

| Field family                                                         | Required verification                                                                                                                                                  |
| -------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Lux/lumens, linear color, per-light exposure compensation            | Finite domain, zero light, tint energy and exactly-once `2^EV` compensation; camera exposure does not alter authored light intensity.                                  |
| Removed local attenuation selector/exponent                          | D2-approved strict API/source/packed/tooling removal; reject obsolete fields/layouts and qualify the single physical model.                                            |
| Range, position/direction                                            | Valid bounds, coordinate/sign convention, normalization, parent transforms, matching culling/evaluation support and immediate invalidation.                            |
| Inner/outer cone                                                     | Finite domain, ordering, zero-solid-angle rejection and equal-angle limit; validate paired edits atomically.                                                           |
| Source radius/angular diameter                                       | Preserve supported meanings; source radius is not the numerical distance floor. Directional disk diameter retains its declared atmosphere-only meaning.                |
| Visibility, affects-world, mobility, atmospheric assignment          | Effective eligibility, stable identity/conflicts, supported runtime models and rejection of unsupported authored choices.                                              |
| Cast/receive, shadow resolution/bias/normal bias/contact, CSM fields | Separate light/caster/receiver roles, supported shadow consumers and correct per-light association; use existing shadow/contact contracts and eliminate dead settings. |

Declared exclusions remain under the
[capability contract](../../ROADMAP.md#to-decide); this audit does not add new
baking or finite-source directional shading. Distinguish those explicit
exclusions from ignored retained settings. No silent removal or legacy
compatibility route is permitted. Validate complete candidates atomically so
nonfinite values, invalid enums, overflow and unsupported input do not reach
shaders. Cover current-format save/cook/load/PAK and live native/editor/script
mutations as each field is implemented, not only during final package
validation.

## 6. Resources, shaders and capabilities

LightingService's publisher owns one immutable model-2 GGX energy texture for
all views. `BrdfEnergyData` verifies the compiled revision and payload hash;
`BrdfEnergyResources` publishes a single 32x32 RG32Float directional
albedo/Schlick texture. Its 8 KiB payload uses a square-root view coordinate and
hardware bilinear filtering. Direct and existing indirect consumers share the
same view-dependent compensation and diffuse energy preservation. The numerical
integrators and previous model data remain under Test, outside shipping code.

Preparation submits the one-time upload on the graphics queue before publishing
light headers. Later recordings consume the queue-ordered copy without a CPU
wait. Upload buffers retire through the graphics reclaimer, including their
known resource states; texture and descriptor retire together.
Missing/mismatched data or failed required allocation prevents complete lighting
publication.

`tools/vortex/BuildGgxEnergyData.py generate` resamples the independently
qualified Test reference into `Lighting/Data/GgxEnergy.bin` and its
measured-error manifest. Its `embed` command generates the private build header.
Never edit generated bytes. The common evaluator returns cosine-weighted lobes.
Finite-source response is analytic; cone/range masks are evaluated once from the
center. Ordinary spots use projected shadows, while hemispheres retain
multi-face coverage. Current equations and the approved quality/performance
policy are in the PBR owner.

Records and per-view grids/maps/constants use existing upload/frame allocators,
immutable in-flight generations and fence retirement. Growth cannot overwrite an
older frame or unregister a live descriptor. Retain PSO caches. Cache derived
data only with complete light/view/ scene invalidation. Account for live,
in-flight, retired and cached memory and require stable warmed allocation
behavior.

Register actual culling/lighting entry points, profiles and ABI with
`EngineShaderCatalog`/ShaderBake. Update existing culling, forward and deferred
owners together. Verify recorded dispatches and decoded outputs, not catalog
presence alone. Shared helpers own physical conversion/attenuation; each family
retains material acquisition and stage routing. Debug views describe actual
lists/status and preserve exposure history.

Lighting-data capability governs preparation and forward consumers; deferred
shading additionally governs Stage 12 and shadow capability governs shadow work.
Review existing feature combinations and repair their gating. Intentional
absence of lighting preserves prior contributions such as emissive. Missing
required publication in an enabled path is failure, not that null-safe case. No
lights means valid empty products and zero direct-light draws.

## 7. Implementation and validation gates

Before consumer changes, freeze the property inventory, canonical ABI and
execution/ capacity contracts with their tests. CPU/HLSL/SDK changes land
together; obsolete single-light/positional routes are removed rather than
maintained in parallel.

Qualify independent physical references and packed materials; GPU ABI; complete
lists versus receiver and unculled-image references; both atmosphere
assignments; supported property mutations; shadow/capacity/failure/recovery;
per-view isolation; editor-authored input; and queued/discarded resource
lifetime. Use production paths and owning tests, never a historical renderer as
the acceptance reference. Inspect native output and required GPU products, with
relevant shader catalog, numerical, integration and debug-layer checks.

Only correctness-qualified workloads become timing baselines. Report measured
CPU/GPU/memory use, image quality, approximation differences and noise
treatment. The user decides whether the resulting operating point is acceptable.
Use Tracy for Release cost attribution and distinguish it from uninstrumented
throughput. RenderDoc and debug-layer validation run separately. The
[benchmarks README](../../src/Oxygen/Vortex/Benchmarks/README.md) has the rules
of a measurement. Both correctness and performance evidence are required.

### Workloads that must be covered

Use scenes made from a seed, with fixed camera and light paths. Record how much
the lights overlap before you optimize, and do not change it to improve a
result.

| Family                            | Required cases                                                                                                                                                                                                                     | Purpose                                                                                                                   |
| --------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| Calibration and list boundaries   | 0/1 lights; directional None/Primary/Secondary/both; 31/32/33 and 64 lights contributing to one region.                                                                                                                            | Physical response, complete lists, zero-light clearing and additive contribution.                                         |
| Sparse indoor/city distribution   | 64, 256, 1,024 and 4,096 local lights, mixed point/spot; static and moving.                                                                                                                                                        | Separate total count from visible count and local overlap; primary target is 1,024.                                       |
| Mostly irrelevant lights          | Fixed visible subset, with the remainder off-frustum or outside all receiver influence; include off-screen lights whose volumes do reach receivers.                                                                                | Culling removes irrelevant work without rejecting valid off-screen sources.                                               |
| Dense overlap                     | At least 33, 64 and 256 relevant lights in the same region, narrow/wide cones and large ranges.                                                                                                                                    | Correctness when spatial culling cannot reduce real lighting work; stress, not a blanket 60-fps promise.                  |
| Projection and receiving surfaces | Perspective/orthographic; near-plane/camera-inside volumes; viewport offsets, partial tiles, reverse-Z and depth-slice edges; opaque, masked, two-sided/normal-mapped and translucent receivers.                                   | Conservative bounds and valid shader lookups for every supported consumer.                                                |
| Multiple views and lifecycle      | 1080p main plus 960x540 secondary; conflicting visibility, reordered views, resize/hide/recreate, scene replacement, moving/disabled/deleted lights and in-flight frames.                                                          | Per-view isolation, identity, update invalidation and resource retirement.                                                |
| Shadowed subset                   | In a 1,024-light scene: 0/1/4 point and 0/1/8 spot shadows; 5th/9th requests must work when budget permits. Include finite and 90-degree soft spots, isolated/combined directionals, and deliberate actual-byte-budget exhaustion. | Shadow cost and stable mapping, removal of inherited 4/8 limits, explicit failure/recovery at the real resource boundary. |

Both active forward and deferred paths require correctness coverage. Use
1920x1080 as the primary timing resolution and 3840x2160 for scaling. Execute
the full light count sweep at 1080p; restrict 4K to the primary and stress
endpoints. The two-view case and shadowed subset are selected interaction rows,
not a Cartesian product of every feature/count/resolution. The 4,096-light and
dense-overlap cases remain required correctness/scaling evidence, with measured
throughput rather than an unqualified 60-fps claim.

The primary case has equal point/spot populations and at least 256 local lights
with nonzero contribution to visible receiver samples in each timed frame.
Record projected influence area and overlap as well as that count. A scene with
almost all lights off-screen cannot substitute for this case. The separate
irrelevant- light workload measures that optimization explicitly.

### What must be proven

1. **Independent reference.** Verify selected receiver samples with
   double-precision CPU physical/BRDF calculations. Compare production images
   against a small, opt-in unculled or serially accumulated reference using all
   eligible lights. That reference may reuse shading to isolate culling errors;
   it cannot replace the independent photometric oracle. Keep it in
   qualification targets, not a second shipping renderer. Match material
   decoding, P, output transform and time.
   `tools/vortex/AssertLightingPhysicalProbe.py <native-results.json>` checks
   report completeness, schema and model revision. Native implementation checks
   must pass; independent numerical differences quantify model-2 approximation
   quality rather than enforce the former reciprocal/integrated-source model.
2. **No false negatives.** Check that every light with a nonzero supported
   contribution at a sampled receiver is present exactly once. Conservative
   false positives are acceptable and measured. Test tangencies, spot-axis/sign
   conventions, near/far depth, off-screen source volumes and origin offsets. Do
   not use opaque-depth or normal rejection for translucent/two-sided/normal-
   mapped receivers unless its conservativeness is independently established.
3. **No truncation.** Size/scan/allocate complete lists or implement another
   correctness-preserving overflow path. Do not keep only the first/brightest N,
   silently clamp counts, or claim fixed capacity implies unsupported
   illumination. Follow the LLD's atomic input rejection and invalid-view
   publication contract for overflow or allocation failure; verify caller
   diagnostics, presentation and recovery. Partial lighting cannot be reported
   as success; diagnostics do not spam frames.
4. **Image and accumulation.** Report model-2 differences from independent
   predictions. Apply the 0.5% relative + 2e-5 absolute float-product budget to
   matched culled/unculled results using the same shading model. Check
   light-order permutations, HDR accumulation, finite outputs and exactly-once
   pre-exposure. No disappearance/pop when crossing cells or culling boundaries.
   Freeze any summation-specific bound before results.
5. **Visibility and mutation.** Node visibility, affects-world, range/cone,
   intensity/color, transform and assignment edits invalidate the proper
   selection and view products. Light removal cannot reuse another light's
   shadow/index. Zero-light frames clear prior lists; recreated scenes/views
   inherit no stale state.
6. **Shadow semantics.** Direct-light admission and shadow-map capacity are
   separate. Preserve light-to-shadow identity after reordering/culling. Test
   supported local shadows in both consuming families, off-screen casters and
   moving receivers. Over-capacity requests must be explicit; silently rendering
   requested shadows as unshadowed is not a passing result. Do not imply
   thousands of fully shadowed lights from a thousands-of-unshadowed-lights
   result.
7. **Lifetime and editor input.** Use immutable per-frame/view light products
   and fence-safe retirement for growing/reused buffers, descriptors and
   constants. Exercise failed submissions/readback delay under the D3D12 debug
   layer. Load a deterministic editor-authored fixture through
   source/cook/PAK/runtime and compare its resolved inputs with the native case;
   check live supported light mutations. Keep the public headers usable from
   C++20, and the formats strict.
