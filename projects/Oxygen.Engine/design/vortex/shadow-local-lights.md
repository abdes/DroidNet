# Shadows of local lights

**Phase:** 5D — Conventional Shadow Parity And Expansion **Deliverable:**
`VTX-M05D` **Status:** M05D baseline validated; EX07 production extension
validated

## EX07 production contract

Projected-spot receiver offsets use the texel footprint at the receiver's
positive axial depth, not at the projection far plane. The published
`world_texel_size` is the far-plane footprint; multiply it by receiver depth
divided by `far_plane_m`, using unbiased clip W. Authored normal bias remains in
metres and separate from this projection-derived footprint. This correction
retains long-range light and off-screen caster contributions.

A texel of a perspective map with half-angle `theta` and resolution `N` spans
`2*z*tan(theta)/N` at depth `z`. The record stores the span at the far distance
`R`, so the receiver uses `published * z/R`. Without it, a 4,096 m light with a
1,024 map would move a receiver by several metres, through a wall or past the
light.

EX07E04 replaces the old cube linear-depth/3x3 path with unbiased projected
reversed-Z depth, cube-array hardware comparison and receiver-side depth bias.
Point lights and hemispherical spots share this cube contract. Native cube
sampling uses the receiver-to-light vector; physical face views therefore look
along the negative cube axes. The approved Low/Medium/High/Ultra comparison
counts are 1/5/29/29. Authored normal displacement remains separate, and the old
automatic cube texel offsets are removed. The
[implementation contract](point-shadow-filtering.md) owns the current UE5.7
source comparison, units and qualification gates. The
[results](../../src/Oxygen/Vortex/Benchmarks/results.md#the-better-point-shadow-filter-costs-time)
have the difference in cost.

The baseline evidence below remains historical. EX07 supersedes its bounded
arrays and Stage-18 deferral with the
[indexed shadow-family ABI](lighting-gpu-abi.md#shadow-association-and-deferred-draws),
[analytic source and center-support model](physically-based-rendering.md#production-local-lighting-and-brdf-model-2)
and
[resource/failure contract](lighting-service.md#4-capacity-failure-and-recovery).
Every required point/spot shadow is consumed by both surface families. Use
projected records for ordinary spots, including nonzero source radius. Only
90-degree soft cones use the existing conventional cube/multiple-face technique.
Preserve FP32 reversed depth, per-light quality and typed identity. Ordinary
projected spots retain 3x3 PCF; cube maps use the EX07E04 contract above.
[Shadow memory](shadow-memory.md) explains why conventional targets have no
stencil: they use D32 with R32 SRVs. Scene/custom stencil and VSM resources are
unaffected. Retain unchanged conventional local depth contents across frames in
per-light resolution buckets. Re-evaluate current caster membership so newly
entering and leaving casters invalidate the map. Recorded contents remain
pending until successful submission; retain the producer queue/fence dependency
for every consumer. Failed/discarded recordings never establish reusable
contents. A camera move alone does not invalidate a complete light-space local
map. Light, projection, resolution, geometry bindings/transforms and
depth-affecting material changes invalidate affected maps. Each caster has a
record of what decides about its shadow, and its hash: the revisions of its
place and of its mesh, its LOD, part and raster state, and the revision of its
material when it has holes. Re-select these dependencies from all current shadow
casters against each light volume. Unrelated transforms and texture uploads must
not invalidate that light. `GeometryResidency` gives a mesh another revision
when it has arrived, also when it takes the place of another one under the same
handle. A caster whose mesh is not there is not drawn, so there is always a
revision. This also invalidates a retained map after the light returns to camera
coverage following an unseen geometry update. The conventional depth shader
currently consumes undeformed geometry; adding deformation to that shader must
extend these dependencies with its per-caster inputs. Directional cascades
remain view-dependent. Implementation and focused tests are complete. The user
visually approved the conventional-shadow changes and quality policy on
2026-09-24. Remove the 4/8 cutoffs and float-encoded layers. Allocation pressure
is explicit failure/recovery, never automatic unshadowing or a resolution
reduction.

### Which maps are drawn

`ShadowService` gives all sides that are not right to `ShadowSidesPass`, in one
command list for the view that is rendered:

1. **A side that a moving caster changed is copied** from a second map of the
   light, which has only the casters that never moved. Then only the moving
   casters are drawn. The side of the second map is drawn when it is needed for
   the first time.
2. **Any other side is cleared**, and gets all casters.

To draw, one dispatch for each texture and pipeline finds the pairs of a caster
and a side on which it can be seen. A group takes one map and 64 casters. Then
one `ExecuteIndirect` for each texture and pipeline draws them. The vertex
shader reads its pair, and says into which layer of the texture the triangle
goes.

So the CPU gives the same few commands for 8 local lights and for 144, and a
clear or a copy for each side. A map can give at most one pair for each caster
and side, and the buffer of pairs has room for all of them: when 1 million are
not enough, the maps are done in several rounds. No caster is tested for being
hidden behind another one, which costs more than to draw it.

These sides are drawn in the same frame: those on which something else is seen,
those of a light that has no map yet, and those of a map whose limit became
lower. Only another resolution, and casters at another LOD, can wait. In each
frame, up to 12 sides are drawn for them: two point lights, or twelve spots. The
one whose resolution is most wrong comes first, then the one that waits longest.
When all sides have to be drawn for another reason, the map gets the right
resolution with it.

These can be set in the console while the game runs:

| Variable                                    | What it sets                                                   | Default          |
| ------------------------------------------- | -------------------------------------------------------------- | ---------------- |
| `vtx.lighting.memory_limit_mib`             | The most memory for all lighting and shadows                   | That of the host |
| `vtx.local_shadows.max_resolution`          | The largest side of a map, down to the next power of two       | 2048             |
| `vtx.local_shadows.refined_sides_per_frame` | Sides that are drawn in a frame for a better resolution or LOD | 12               |
| `vtx.local_shadows.still_maps`              | Whether lights can have the second map                         | On               |

The reasons are in
[the design of the GPU scene](../proposals/gpu-scene/shadow-maps.md#decisions).

### Conventional local quality and allocation

Treat the authored resolution hint and renderer tier as the maximum resolution.
For a camera outside the light volume, derive a conservative projected radius
from the resolved viewport/projection and the light's near-side view depth. Use
1.27324 texels per pixel for cube projections and twice that for ordinary spots.
For perspective views, a camera inside the volume requests the authored/tier
ceiling. Orthographic views always use projected size, including when the camera
enters the volume; translation along the viewing axis does not change quality.
Choose power-of-two resolutions; retain the previous bucket until demand falls
below 75% of it or reaches the next doubled bucket. An authored ceiling
reduction takes effect immediately. Another change of the resolution can wait,
since the map that is there still shows each shadow at its place.
[At most 12 sides](#which-maps-are-drawn) are drawn in a frame for it. The next
unchanged frame reuses the result. Growing back to a previously used resolution
must not resurrect stale cached contents.

Fade map visibility smoothly from zero at 32 desired texels to full strength at
64 desired texels. A zero-strength request publishes `QualityOmitted` without a
map. Other local records publish `shadow_strength`; both shading families apply
it once as `lerp(1, map_visibility, shadow_strength)`. This is the normal
selected quality policy, not a response to memory exhaustion. Manual visual
approval of the implemented policy was received on 2026-09-24.

A view keeps its map of each light at the `LocalLightIndex`. Views share a map
when they want the same resolution and show each shape near the light at the
same LOD, as
[the GPU scene](../proposals/gpu-scene/README.md#what-shadows-do-with-it) says.
A change of the light or of a shape near it has the map drawn again. Each
physical slot identifies one resolution bucket, chunk and layer range. Adding,
removing or reordering unrelated lights cannot reinterpret its content. A view
that is not drawn with its scene lets go of its maps. While the scene is not
drawn at all, they stay, and they go when it ends. Other views and submitted
users continue to retain their allocations.

`IndexReuse<ShadowSlotIndex>` and retirement tickets separate generation
invalidation from safe reuse. A version owns its slot and shared backing;
recording/GPU uses pin both. Removing the final allocation owner starts
retirement, but finalization waits for all uses. Closing a view cannot
unregister descriptors still owned by another view, retained content or
submitted work. Stable weak return targets avoid callbacks into a destroyed
allocator.

Content becomes reusable only after successful producer submission. Consumers
attach through managed uses and order against actual completion receipts;
unsubmitted/retained readers can force copy-on-write. See the
[shared ownership contract](shadow-service.md#compatible-local-map-ownership)
for publication expiry, retained reads and backing-wide hazards.

Store each resolution bucket in appendable array chunks targeting 64 MiB, with
at most 64 lights per chunk and at least one complete projection. This limits
allocation replacement peaks when the visible light count grows. It does not
limit scene light count. Keep existing chunks when adding another, and retry
without unused spare layers if that spare capacity alone exceeds the budget.
Retire unused chunks through the existing deferred fence mechanism. Failure to
allocate the required layers remains an explicit preparation failure.

## 1. Scope and Context

### 1.1 What This Covers

This document captures the ShadowService local-light expansion that follows the
VTX-M05D directional CSM parity/stability gate:

- spot-light conventional shadows
- explicit point-light conventional shadow strategy
- per-view publication of local-light shadow products without freezing a VSM ABI

### 1.2 Why This Exists

M05D delivered and validated spot/point conventional shadows. EX07 completed the
production extension described above, including forward/translucent consumption,
local-map caching and compatible cross-view sharing.

The corrected Phase 4C contract published **directional** conventional shadow
data only. VTX-M05D first audits and stabilizes that directional CSM baseline,
then extends `ShadowFrameBindings` without pretending that Phase 4 already
shipped spot-light or point-light conventional shadow payloads.

The M05D CSM audit/remediation gate was satisfied before local-light delivery;
it is not an outstanding blocker.

### 1.3 Architectural Authority

- [architecture.md §8](architecture.md) — `ShadowService` ownership
- [shadow-service.md](shadow-service.md) — Phase 4C directional-first baseline

## 2. Interface Contracts

### 2.1 Service Boundary

No new top-level service is introduced. This is an internal ShadowService
expansion.

### 2.2 Published Payload Contract

`ShadowFrameBindings` remains the canonical GPU-facing publication seam.
VTX-M05D may extend it with local-light-specific fields, but it must not bake
today's conventional storage choice into the long-lived binding ABI.

VTX-M05D therefore inherits these rules from the remediated directional
baseline:

1. directional conventional shadow publication passed the M05D parity/stability
   gate
2. M05D added local-light conventional shadow publication; EX07 extended its
   indexed ABI, lifetime and consumers
3. the public binding seam stays consumer-oriented and does not freeze one
   internal storage layout

### 2.3 Explicit Non-Goals For 5G

The first local-light conventional expansion does **not** include:

- VSM activation or VSM projection logic
- translucent shadow-map targets
- cached preshadow families
- mobile-specific shadow paths

Those remain separate because mixing them into the first local-light expansion
would blur the line between conventional-shadow completion and later
ShadowService upgrades.

## 3. Data Flow and Dependencies

### 3.1 Inputs

| Source                 | Data                        | Purpose                                 |
| ---------------------- | --------------------------- | --------------------------------------- |
| Scene                  | Spot-light data             | Spot-light shadow setup                 |
| Scene                  | Point-light data            | Point-light shadow setup                |
| Views                  | Per-view frusta / relevance | View-scoped publication                 |
| ShadowService baseline | Directional cascade path    | Existing conventional-shadow foundation |

### 3.2 Outputs

| Product                         | Consumer                                                                                | Delivery                                          |
| ------------------------------- | --------------------------------------------------------------------------------------- | ------------------------------------------------- |
| Spot-light shadow publications  | LightingService Stage 12 and forward/Stage 18 translucent consumers; qualified by EX07. | `ShadowFrameBindings` through `ViewFrameBindings` |
| Point-light shadow publications | LightingService Stage 12 and forward/Stage 18 translucent consumers; qualified by EX07. | `ShadowFrameBindings` through `ViewFrameBindings` |

## 4. Resource Management

### 4.1 Point-Light Decision Matrix

The design explicitly chose the first point-light conventional storage strategy
for M05D. The baseline options were:

| Option                                             | Pros                                                                                                                                      | Cons                                                                                                                           | Vortex Verdict                                                     |
| -------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------ |
| One-pass cubemap depth targets                     | Closest to UE conventional point-light handling, clean omnidirectional coverage, hardware comparison / filtering story is straightforward | Requires a GPU that takes the layer from the vertex shader                                                                     | **Used today**                                                     |
| Cube-array six-face conventional targets           | Uses the same cube-family storage shape                                                                                                   | Six face draws instead of UE's one-pass path; deterministic `Texture2DArray` sampling instead of texture-cube compare sampling | M05D baseline, replaced                                            |
| Atlased six-face conventional targets              | Reuses atlas infrastructure, may simplify allocation bookkeeping                                                                          | Harder to keep clean face ownership, still effectively a cubemap family with more packing complexity                           | Deferred unless it clearly improves Oxygen resource management     |
| Dual-paraboloid or other compressed representation | Lower target count in some cases                                                                                                          | Projection / filtering complexity, less aligned with UE reference path, higher risk of bespoke artifact handling               | Rejected unless a future profiling / platform constraint forces it |

M05D chose cube arrays and drew their faces one by one. The arrays stay. All
faces of all lights are now drawn [in one job](#which-maps-are-drawn).

That choice remains an internal storage decision, not the definition of the
published shadow-binding ABI.

### 4.2 VSM Coexistence Rules

The local-light conventional design must stay compatible with the later VSM
upgrade:

- `ShadowFrameBindings` may expose a technique selector or capability flags, but
  must not hardwire consumers to one conventional storage ABI
- conventional point-light storage and future VSM payloads must coexist behind
  the same published shadow-binding seam
- the 5G choice must not force 7C to keep a cubemap-shaped public contract if
  VSM needs a different internal representation

## 5. Stage Integration

- Work remains under stage 8 and under `ShadowService`.
- Stage 12 and stage 18 continue to consume only published shadow bindings.
- VSM remains a separate later ShadowService upgrade and must not be conflated
  with the conventional local-light expansion.

### 5.1 Chosen First Activation Order

1. Spot-light conventional shadows
2. Six-face cube-array point-light shadows
3. Validation that both flow through the same published binding seam

This order is intentional. Spot lights are cheaper to land and validate first,
but the document now also gives point lights a concrete target rather than
leaving them as an abstract future choice.

### 5.2 Slice E Spot-Light Conventional Contract

Slice E adds the first local-light conventional payload to
`ShadowFrameBindings`. It follows the local UE5.7 spot whole-scene shadow path:

- one projected shadow per shadow-casting spot light;
- light-space projection derived from light position, light forward direction,
  outer cone angle, `MinLightW = 0.1`, and authored range;
- UE-style whole-scene spot depth-bias scaling before the shadow-depth draw;
- perspective spot depth uses a UE-style separation between raster projection
  and biased shadow depth: Stage 8 clips/rasterizes with the projected cone but
  writes biased linear reversed depth along the spot axis, and Stage 12 compares
  receivers against the same spot-axis depth convention;
- Stage-8 depth rendering through the existing Vortex shadow-caster draw path;
- Stage-12 spot deferred lighting multiplies local-light attenuation by the
  sampled spot shadow visibility.
- Stage-18 translucent surfaces read the spot shadows.

Current scope:

- local-map caching, spatial caster selection and screen-radius resolution/fade
  policy are implemented and qualified under EX07;
- no UE shadow border emulation for the dedicated `Texture2DArray` storage;
- point-light cubemap payloads are implemented and qualified; Slice F records
  their initial validation and EX07 owns the current indexed contract.

Slice E implementation evidence:

- `ShadowFrameBindings` now carries a conventional spot shadow surface handle,
  spot count, and per-spot bindings.
- `PrepareSpotProjection` builds one projected shadow binding per shadow-casting
  spot light from authored light position, direction, cone angle, range, and
  UE-shaped whole-scene spot bias scaling.
- Stage 8 draws them [with those of point lights](#which-maps-are-drawn).
- Stage 12 spot deferred lighting samples the conventional spot shadow array and
  multiplies local-light attenuation by shadow visibility.
- `SpotShadowValidation` is the focused no-sun/no-atmosphere validation scene.
  On 2026-04-27 manual checks confirmed visible spot shadows and then confirmed
  the shadows were perfect after the authored spot shadow bias was set to `0.0`
  and the scene was recooked.
- Fresh post-review RenderDoc proof
  `spot-shadow-validation.bias0.final.spot-shadow-probe.txt` shows Stage 8 spot
  draws `168,171`, non-clear `Vortex.SpotShadowSurface` depth
  (`max=0.463512063`, center `0.447184265`), Stage 12 spot draw `248`, and Stage
  12 spot-light binding of `Vortex.SpotShadowSurface`.
- Focused tests/shader validation passed: ShadowService `8/8`,
  SceneRendererDeferredCore `41/41`, LightingService `4/4`, and
  ShaderBakeCatalog `4/4`.
- CDB/D3D12 audit `spot-shadow-validation.bias0.final.debug-layer.report.txt`
  passed with runtime exit `0`, no debugger break, `0` D3D12/DXGI errors, and no
  blocking warnings.

### 5.3 Slice F Point-Light Conventional Contract

Slice F adds the point-light conventional payload to the same
`ShadowFrameBindings` publication seam:

- one conventional point-shadow binding per shadow-casting point light;
- six 90-degree reversed-Z face matrices per point light;
- cube-array shadow storage allocated by `ConventionalShadowTargetAllocator`;
- Stage 8 draws the six faces [with all others](#which-maps-are-drawn);
- each face carries the point-light position, inverse range, face direction, and
  authored bias parameters into the shared shadow-depth shader;
- Stage 12 point deferred lighting selects the face from the receiver vector,
  samples the published point shadow surface, and compares the same reversed
  axial depth convention written by Stage 8.

Slice F implementation evidence:

- `PreparePointProjection` builds point bindings from shadow-casting point
  lights.
- `ShadowService` publishes point-shadow surface/count/bindings alongside the
  existing directional and spot conventional products.
- `LightingService` and `DeferredLightPass` consume the point-shadow product for
  Stage 12 point lights.
- `DirectionalShadowCommon.hlsli` implements point face selection, 3x3 PCF over
  the point shadow surface, and receiver-depth comparison in the same axial
  reversed-depth convention as the point depth pass.

- `PointShadowValidation` is the focused no-sun validation scene, and
  `ProbeRenderDocPointShadow.py` proves Stage 8/Stage 12 point-shadow bindings
  and SceneColor contribution in a capture.
- On 2026-04-27 the user visually confirmed the point-light shell bug and the
  point-shadow cube artifact were both fixed.

## 6. Design Decision

The hard requirement is not “implement point-light shadows somehow.” It is “make
the storage choice explicit, bind it through the existing publication seam, and
preserve a clean upgrade path to VSM later.”

The decision is a cube array for point lights. How its faces are drawn can
change without any effect on those who read it, and has changed since: M05D drew
them one by one.

## 7. Testability Approach

1. Spot-light conventional shadows render correctly in deferred lighting.
2. Point-light conventional shadows render correctly from the cube arrays.
3. `ShadowFrameBindings` remains valid for both directional and local-light
   consumers.
4. The same consuming shader path remains compatible with later VSM activation
   through capability / technique selection rather than ABI replacement.

## 8. Follow-ups

What stands still can be copied and not drawn again, as in
[the design of the GPU scene](../proposals/gpu-scene/shadow-maps.md).

Virtual shadow maps have
[their plan](../../plan/VX-SHADOW-01-virtual-shadow-maps.md).
