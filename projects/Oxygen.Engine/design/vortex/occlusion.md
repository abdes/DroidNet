# Occlusion

**Phase:** 5C - Remaining Services **Deliverable:** D.16 **Status:** `validated`

## Summary

Vortex culls occluded draws on the GPU in the same frame, with two phases per
view (§4):

- Phase 1 draws the depth of last frame's visible draws.
- Their furthest HZB then tests every draw.
- Phase 2 draws the newly visible ones.

The same machinery runs for the camera view and for each cascade of a
directional light (§6.4). The maps of point and spot lights
[do without it](shadow-local-lights.md#which-maps-are-drawn). Every pass draws
its visibility through GPU-compacted `ExecuteIndirect` lists (§5).

The draws of a camera view are those of
[the GPU scene](../proposals/gpu-scene/README.md#drawbins): rows that all views
share, in one bin for each pipeline. **Shadow views still cull the draw metadata
of the view**, in the order that the CPU gives it for each view and frame. What
is only for them is marked so below.

Correctness never depends on history:

- A stale or missing history only moves work between the two phases.
- A draw that is visible this frame is drawn this frame.

The culling unit is a mesh view. The cooker splits large submeshes into
spatially coherent mesh views, so large meshes are culled in parts (§2.1).
Cluster culling and a mesh-shader raster path are the documented next steps
(§10).

This design replaces the CPU-readback tester (§9). That design culled from
results one or more frames old and had no recovery for a wrong cull.

## 1. Scope And Context

### 1.1 What This Covers

`OcclusionModule` owns per-view visibility for the prepared draws of camera and
shadow views:

- per-draw culling records and their per-view visibility history
- GPU frustum, coverage and HZB occlusion tests for opaque, masked, translucent
  and shadow-caster draws
- GPU construction of the indirect draw lists that depth, base, translucency and
  shadow passes consume
- fallback, invalidation and diagnostics for that visibility

It does not own:

- HZB construction, owned by `ScreenHzbModule` ([hzb.md](hzb.md))
- mesh-view splitting and bounds, owned by geometry cooking
  ([splitting](../cooking/model-meshes.md#from-corners-to-vertices),
  [views](../content/geometry-asset.md#levels-submeshes-and-views))

### 1.2 Stage Position

Occlusion splits the depth prepass in two:

| Order | Work                         | Owner                | Product                            |
| ----- | ---------------------------- | -------------------- | ---------------------------------- |
| 3.1   | Phase 1 cull and list build  | `OcclusionModule`    | Phase 1 depth lists                |
| 3.2   | Phase 1 depth draws          | `DepthPrepassModule` | Partial `SceneDepth`               |
| 3.3   | Occlusion pyramid            | `ScreenHzbModule`    | Transient furthest pyramid         |
| 3.4   | Phase 2 cull, history update | `OcclusionModule`    | Phase 2 depth lists, final bits    |
| 3.5   | Phase 2 depth draws          | `DepthPrepassModule` | Complete `SceneDepth`              |
| 5     | Screen HZB                   | `ScreenHzbModule`    | Published HZB from complete depth  |
| 8     | Per cascade: steps 3.1-3.5   | `ShadowService`      | Complete shadow depth (§6.4)       |
| 9     | Base pass list build, draws  | `BasePassModule`     | GBuffer from the final visible set |
| 18    | Translucent cull and draws   | `TranslucencyModule` | Back-to-front translucent lists    |

`PartialDepth` is copied after 3.5, so `DepthPrePassCompleteness` stays
complete.

### 1.3 References

The algorithm follows the two-pass occlusion of GPU-driven pipelines: Haar and
Aaltonen, "GPU-Driven Rendering Pipelines" (SIGGRAPH 2015); UE5.7 Nanite main
and post culling passes (`Renderer/Private/Nanite/NaniteCullRaster.cpp`). The
box-against-HZB test keeps the shape of UE5.7 `Shaders/Private/HZBOcclusion.usf`
with the corrections in §4.5.

### 1.4 Rejected Alternatives

| Alternative                                  | Why rejected                                                                                                                                                                                                                    |
| -------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| CPU readback of HZB results (previous model) | Culls from 1-3 frame old results: disocclusion pops in late. The prepass drew draws the base pass skipped, leaving depth with no GBuffer.                                                                                       |
| Same-frame predication of base-pass draws    | Culls the base pass only; the prepass and shadows still draw everything. The graphics layer has no predication API.                                                                                                             |
| Phase 1 against reprojected previous HZB     | Reprojection leaves holes and needs a depth-reprojection pass. It only saves overdraw during fast camera motion. Two phases test against real current depth instead.                                                            |
| Atomic-append compaction                     | Nondeterministic order: equal-depth surfaces flicker. Loses the back-to-front order of translucent draws.                                                                                                                       |
| Per-instance culling inside batches          | Batches never span scene nodes (`DrawMetadataEmitter` batching key includes the node), so their bounds are tight. `SV_InstanceID` ignores `StartInstanceLocation`.                                                              |
| Compute triangle culling                     | Fixed-function rasterization already discards back-facing and zero-area triangles. Compute culling pays off only for very high triangle counts with expensive vertex work; cluster cone culling (§10.1) covers the useful part. |

## 2. Data Model

### 2.1 Culling Units And Records

A draw is one mesh view of one submesh, so the mesh view is the culling unit.
Geometry cooking splits large submeshes into spatially coherent mesh views and
stores each view's local bounds. A large mesh is therefore culled in parts
without a second culling level.

**A camera view** reads the box of a draw from its `DrawRow`: the bounds of its
mesh view relative to the shape. The cull kernel transforms the 8 corners by the
world matrix of the `ShapeRow` that the row names. The result is an oriented
box, up to √3 tighter per axis than a world AABB of a rotated mesh, at the same
cost.

- **Runs.** A view's draws come as runs, each in a list of draw indices: the
  bins of the scene, and then the transparent draws of the view. One thread goes
  over each entry, as if all runs were one list. So draws that are hidden or
  gone cost nothing, though they still have rows.
- **LODs.** The bins have every LOD that some view has shown. The kernel first
  reads which LOD this view shows of the shape, one byte in a buffer of the
  view, and leaves out all others before it moves the box.
- **Deformed meshes.** Skinned and morphed draws use their bind-pose bounds.
  Their bounds under animation are a deformation-runtime concern
  ([VX-MOTION-01](../../ROADMAP.md#vx-motion-01)).
- **Bad bounds.** A draw without usable bounds is marked in its row and is never
  culled.

The CPU tests nothing for a camera view: which draws are in sight changes with
each step of the camera, and the lists of the scene would have to change with
it.

**For shadows**, `DrawMetadataEmitter` uploads one `DrawCullRecord` per draw, in
draw-metadata order:

```cpp
struct DrawCullRecord {        // 32 bytes, std430-compatible
  glm::vec3 box_center;        // local space, or world (kWorldSpaceBox)
  std::uint32_t _pad0;
  glm::vec3 box_extent;        // half size, >= 0
  std::uint32_t flags;         // DrawCullFlags
};
```

An instanced batch stores the world AABB union of its instances and sets
`kWorldSpaceBox`. The record is published through `DrawFrameBindings`
(`cull_records_slot`).

### 2.2 Visibility History

History is advisory: it decides which phase draws a draw, never whether it is
drawn.

**A camera view** keeps it at the draw index, which a draw has as long as it is
there. When a draw goes and another gets its index, what the history says is of
the first one. That is only a wrong guess: phase 2 tests every draw, so the new
one is drawn in the same frame when it is visible. Each LOD has draws of its
own, so after a LOD switch the history is that of the last time this LOD was
shown.

**For shadows**, draw indices change every frame, because they follow the order
of the draw metadata. `HistorySlotAllocator` gives each draw a slot by its scene
node, `data::LodIndex`, `data::SubmeshIndex` and `data::MeshViewIndex`:

1. A draw seen last frame keeps its slot.
2. A new one gets a fresh slot. Its history reads as not visible.
3. The slots of draws that are absent this frame are freed.
4. Draws with the same identity get no slot, and are tested in phase 2 every
   frame.

The shadow view uploads one slot word per draw: the slot, with bit 31 set when
the slot is fresh, or `0xFFFFFFFF` without a slot.

The GPU history buffer is one `uint` per slot: 1 if the draw was visible after
the last phase 2. Growth copies the existing slots, so history survives.

### 2.3 Per-Frame Visibility State

Each culling view owns a per-frame `uint` at each draw index, written by the
cull kernels. It is zero for a draw at another LOD:

| Bit            | Meaning                                                   |
| -------------- | --------------------------------------------------------- |
| `kInFrustum`   | box intersects the view frustum and covers a pixel center |
| `kPhase1Drawn` | in frustum and visible last frame (or history reset)      |
| `kPhase2Drawn` | in frustum, not phase 1, passes the occlusion test        |
| `kVisible`     | in frustum and passes the occlusion test (next history)   |

The final drawn set is `kPhase1Drawn | kPhase2Drawn`. All opaque consumers draw
exactly this set.

## 3. Indirect Lists

### 3.1 Command Layout

All mesh passes use vertex pulling with non-indexed draws and follow the mesh
draw index contract (ARCHITECTURE §10.3): the draw index travels in
`StartInstanceLocation` and shaders read it as `SV_StartInstanceLocation`. One
indirect command is therefore a plain draw record:

```cpp
struct IndirectDrawCommand {   // 16 bytes, D3D12_DRAW_ARGUMENTS
  std::uint32_t vertex_count_per_instance;
  std::uint32_t instance_count;
  std::uint32_t start_vertex_location;    // 0
  std::uint32_t start_instance_location;  // the draw index
};
```

The command signature is the backend's plain `DRAW` signature. It changes no
root arguments, so it needs no root signature and serves every pipeline; root
constant 1 (pass constants) is set by the CPU before each `ExecuteIndirect`.

### 3.2 Lists, Buckets and Order

A list is made of runs of draws and a visibility predicate:

- A run has draws that need the same pipeline: the same `MeshRasterState`
  (masked, double-sided, reverse winding). Depth and base pass take the bins of
  the scene, at most 8, those without holes first. They are
  [not sorted by distance](../proposals/gpu-scene/README.md#drawbins), since
  what is hidden is already left out.
- Translucent draws are sorted back to front by the CPU for each view, and cut
  wherever the next one needs another pipeline. So their order holds across
  runs.
- Shadows cut their casters the same way, in the order of the draw metadata.
- A pass that writes a per-draw stencil value (the depth prepass's
  shadow-receiver bit,
  [virtual-shadow-maps.md §1.2.1](../proposals/virtual-shadow-maps/README.md#121-receiver-demand-contract))
  adds that value to the key of a bin and sets the stencil reference per run.
- The CPU uploads only the table of runs: where each has its draws, and how
  many. The indices of the draws stay on the GPU.

The GPU keeps the draws that satisfy the list's predicate, in their order. It
takes the vertex count of each from its row, and writes the commands and one
count per run. The CPU issues one `ExecuteIndirect` per run, with the draws of
the run as the maximum and the GPU count as the count, so nothing overflows.

### 3.3 Order-Preserving Compaction

Compaction is one stream compaction over all runs of a list:

1. Find the run of each entry, and evaluate the predicate for its draw.
2. Scan the 0/1 flags, each workgroup over 256 draws.
3. Scan the workgroup totals. One extra level covers lists above 65,536 draws.
4. Scatter each kept command to its run's first command plus its rank in the
   run, and write each run's count.

No step depends on scheduling order, so lists are deterministic and keep the
order of the runs. Decoupled look-back is not used, because D3D12 does not
guarantee forward progress between workgroups.

## 4. Two-Phase Algorithm

This section uses the camera view. Shadow views run the same steps with the
differences in §6.4.

### 4.1 Phase 1

`OcclusionModule::BuildPhase1(ctx, view)` dispatches one thread per draw:

```text
if row.lod != shown_lod[row.shape_index]: not visible, and nothing more
box        = OrientedBox(row, world_matrix)
in_frustum = kAlwaysVisible
             || (FrustumIntersects(view, box) && CoversPixelCenter(view, box))
prev       = history_valid && history[draw]                 (§2.2)
phase1     = in_frustum && (prev || history_reset || !occlusion_enabled)
```

`CoversPixelCenter` is exact:

- It rejects a box whose projected rectangle, clamped to the view rect, contains
  no pixel center. The rasterizer would produce nothing for it.
- A box crossing the near plane always passes.

It then compacts the depth prepass lists with predicate `kPhase1Drawn`.
`DepthPrepassModule` draws them into `SceneDepth`, runs without holes before
those with holes.

### 4.2 History Reset

Each of these resets a culling view's history:

- `history_discontinuity`, which covers a camera cut
- an unjittered projection or view-rect change
- view recreation
- a frame whose phase 2 did not run, such as one with occlusion off

After a reset every in-frustum draw is phase 1 for one frame. That frame renders
like occlusion disabled, and seeds the history.

### 4.3 Occlusion Pyramid

`ScreenHzbModule` builds a furthest-only pyramid from the phase 1 depth into a
per-view transient texture ([hzb.md §4.5](hzb.md#45-occlusion-pyramid)). It is
never published as the frame's Screen HZB and never becomes HZB history.

### 4.4 Phase 2

`OcclusionModule::BuildPhase2(ctx, view)` dispatches one thread per in-frustum
draw. It tests every in-frustum draw, including phase 1 draws:

```text
visible = kAlwaysVisible || !occlusion_enabled
          || !OccludedByHzb(occlusion_pyramid, box)
phase2  = in_frustum && !phase1 && visible
history[draw] = in_frustum && visible
```

- It compacts the depth prepass lists with predicate `kPhase2Drawn`.
- `DepthPrepassModule` draws them, which completes `SceneDepth`.
- Stage 5 then builds the published Screen HZB from complete depth.

A phase 1 draw can fail its own test only behind other phase 1 depth; the test
is conservative against its own surface (§4.5). It is still drawn this frame.
Next frame it moves to phase 2.

Phase 2 catches disocclusion in the same frame. A draw whose occluder moved away
is not covered by phase 1 depth at its current position, so it passes and is
drawn now.

### 4.5 Box Test

`OccludedByHzb` is conservative at every step:

1. Project the 8 oriented-box corners with the view-projection the rasterizer
   used, jitter included, so the rectangle matches the phase 1 depth texels.
2. If any corner has `w <= near_epsilon` or `z >= w`, the box crosses the near
   plane: visible.
3. Take the pixel centers inside the projected rectangle and the view rect. If
   any lies outside the pyramid's source rect, there is no depth for it:
   visible.
4. Take the box's nearest device depth as the maximum corner depth (reversed-Z).
5. Map the pixel range to mip-0 texels (texel `t` reduces pixels `2t` and
   `2t + 1`) and climb mips until the range spans at most 2 x 2 texels. The last
   mip is at most 2 texels wide, so the climb always ends.
6. Load those texels, at most 2 x 2, and keep the furthest. Use `Load`, not
   filtered sampling.
7. Convert both depths to linear view depth with the projection's z and w rows.
   The box is occluded when its nearest view depth exceeds the furthest occluder
   view depth by more than `depth_bias` × occluder depth. Comparisons with NaN
   or infinite depths never cull.

This fixes the three test defects of the previous shader:

- Near-plane boxes were read as far, and so could be culled.
- Axis offsets underestimated the projected extent of a sphere.
- `floor(log2)` mips sampled only 5 of up to 9 texels.

The bias is relative and in linear depth, never a fixed device-depth epsilon,
because reversed-Z precision is not uniform. The pyramid's coverage of every
source texel is an [hzb.md gate](hzb.md#91-unit--integration-proof).

### 4.6 Rasterization Invariance

The base pass tests `GreaterOrEqual` against prepass depth. Both passes must
produce bit-identical positions for the same draw, so `DepthPrepass.hlsl` and
`BasePassGBuffer.hlsl` compute clip position through the same function, declared
`precise`.

## 5. Consumers

| Consumer                          | List predicate                             | Notes                                                                   |
| --------------------------------- | ------------------------------------------ | ----------------------------------------------------------------------- |
| Depth prepass phase 1 / phase 2   | `kPhase1Drawn` / `kPhase2Drawn`            | Runs without holes, then those with holes.                              |
| Base pass (all modes)             | `kPhase1Drawn \| kPhase2Drawn`             | Deferred, forward, radiance replay and wireframe all draw the same set. |
| Base pass velocity auxiliary pass | final set and the draw's velocity-aux flag | Subset of the base pass set.                                            |
| Contact-shadow caster depth       | in the frustum                             | The casters of the draw metadata.                                       |
| Translucency                      | `kVisible`                                 | Phase 2's test against phase 1 depth; keeps back-to-front order.        |
| Picking                           | `kInFrustum`                               | Has a depth buffer of its own.                                          |
| Shadow depth phase 1 / phase 2    | caster and the shadow view's phase bit     | Shadow-view culling only (§6.4).                                        |

The selection outline draws the draws of the selected nodes directly, at the
LODs that the view shows. No consumer reads visibility on the CPU. A pass never
draws a draw the depth prepass skipped, and the prepass never draws one the base
pass skips.

Translucent draws are tested by phase 2 like every other draw. Phase 1 depth is
a subset of complete depth, so a draw it occludes is occluded by complete depth
too; testing against the Screen HZB instead would cull a little more for another
dispatch.

## 6. Policies

### 6.1 Enablement

`vtx.occlusion.enable` turns the occlusion test on or off for camera and shadow
views, and defaults to `true`. A camera view culls by occlusion only when it
runs the depth prepass, whose phase 1 depth phase 2 tests against, and uses
reversed-Z depth.

With occlusion off:

- Phase 1 draws every in-frustum draw.
- Phase 2 lists are empty and no occlusion pyramid is built.

Every pass still draws through the GPU lists, so one draw path serves both
settings.

### 6.2 Fallbacks

| Condition                     | Behavior                              |
| ----------------------------- | ------------------------------------- |
| Occlusion disabled            | Frustum-only phase 1; no phase 2.     |
| History reset (§4.2)          | All in-frustum draws in phase 1.      |
| Occlusion pyramid unavailable | Phase 2 treats every draw as visible. |
| Shadow draw without a slot    | Tested in phase 2 every frame.        |
| No usable bounds              | Always visible.                       |
| Near-plane-crossing box       | Visible (§4.5).                       |

No fallback can drop a draw.

### 6.3 Multiple Views

Everything in §2-§4 is per culling view. Camera views are keyed by `ViewId`,
shadow views by their shadow-view identity (§6.4). Each culling view has its
own:

- history, and for a shadow view its slots
- visibility state
- lists and pyramids

Views never share visibility. `SceneRenderer::RemoveViewState` releases a camera
view's occlusion state; a shadow view's state is released with its shadow map. A
camera view without a view-state handle keeps nothing across frames: it has no
history, so it culls by frustum only, records no counters and leaves no state
behind.

### 6.4 Shadow Views

Camera visibility never culls shadow casters, because a caster hidden from the
camera can still cast a visible shadow. Each cascade of a directional light
culls its own casters with §4. It is a shadow view.

Shadow-view occlusion is exact. A caster hidden from the light by another caster
casts a shadow entirely inside that occluder's shadow, so not drawing it changes
no shadow-map texel.

Differences from the camera view:

- **Identity.** History is keyed by the shadow view's identity: its surface and
  slice, the light, and the generation of the map allocation. It is not reset
  when the light's projection moves: cascades follow the camera every frame, and
  a stale history only moves work between phases.
- **Draws.** All shadow casters of the draw metadata are tested; the GPU frustum
  and coverage test of phase 1 removes those outside the light view.
- **Receiver mask.** A directional cascade fitted to the camera's receivers
  ([shadow service §5.4](shadow-service.md#54-receiver-analysis-and-receiver-mask-caster-culling))
  reads its matrix from the GPU cascade record, and phase 1 also removes casters
  whose light-space footprint covers no receiver tile: their shadow lands on
  nothing the camera sees.
- **Pyramid.** The occlusion pyramid is built from the slice of phase 1 shadow
  depth through the same `HzbPyramidBuilder`, which reads one array slice.
  Pyramids are transient: the shadow depth pass keeps one per extent and reuses
  it slice after slice.
- **Depth.** Cascades store orthographic reversed-Z device depth. Linear depth
  is the distance from the near plane, `1 - z` (`DrawCullDepth`).
- **Bias.** The shadow depth shader only moves written depth away from the light
  (constant and slope bias). A caster culled because its nearest depth lies
  behind the furthest written occluder depth would have written depth further
  still, so culling it changes no texel; the camera's relative bias suffices.

## 7. Diagnostics

The cull and list kernels accumulate per-culling-view counters in a GPU stats
buffer:

- draws at the LODs that the view shows, in frustum, coverage-culled, and with a
  history
- phase 1 drawn, phase 2 drawn, and occluded
- translucent culled

The stats are read back asynchronously for `DiagnosticsService` and capture
manifests (`Vortex.OcclusionFrameResults`). They are diagnostics only: rendering
never reads them back. Camera views count; shadow slices do not count yet.

Pass markers, inside `Vortex.Stage3.DepthPrepass`:

- `Vortex.Stage3.Occlusion.Phase1`
- `Vortex.Stage3.DepthPrepass.Phase1`
- `Vortex.Occlusion.PyramidBuild`
- `Vortex.Stage3.Occlusion.Phase2`
- `Vortex.Stage3.DepthPrepass.Phase2`
- `Vortex.Stage8.ShadowDepths.Occlusion.Phase1` / `Phase2`, per shadow slice
- `<Pass>.Lists`, one per list build, such as `Vortex.Stage9.BasePass.Lists`

## 8. Validation Gates

1. CPU tests:
   - `HistorySlotAllocator` keeps slots for persistent keys and frees absent
     ones.
   - Fresh slots read as not visible.
   - LOD changes produce new keys.
   - Duplicate keys get no slot.
   - Growth preserves history.
2. CPU tests:
   - each pass sets each pipeline once at most, gives one command for it, and
     draws those with holes last
   - cull records carry mesh-view local bounds; instanced batches carry world
     AABBs
3. GPU tests, one test process at a time:
   - a hidden box without visible history is culled in the frame it is tested;
     one drawn last frame is drawn in phase 1 once more and culled the next
     frame
   - an occluder moved away reveals its occludee in the same frame
   - a box straddling the near plane is drawn
   - a rotated thin mesh near an occluder edge is kept or culled per its
     oriented box
   - a draw covering no pixel center is culled; one covering a single center is
     drawn
   - masked occluders with holes do not cull through the holes
   - a LOD switch and a camera cut never drop a visible draw
   - a visible draw that gets the index of a hidden one is drawn in that frame
4. GPU tests:
   - prepass, base pass and velocity lists contain exactly the final set
   - two runs of the same input produce identical lists
   - translucent lists keep back-to-front order
5. GPU tests, shadow views:
   - camera occlusion never removes a caster
   - a caster hidden from the light behind another caster is culled, and the
     shadow map is texel-identical to occlusion disabled
6. GPU test: a large chunked mesh partly behind an occluder draws only its
   unoccluded mesh views.
7. Multi-view test: two views with different occluders keep independent
   visibility.
8. The shaders are in the Direct3D12 shader catalog and pass ShaderBake. The
   D3D12 debug layer reports nothing for the occlusion path.
9. A capture of a controlled scene shows fewer base-pass and shadow draws with
   occlusion enabled, and an image identical to occlusion disabled.

## 9. Superseded Design

The CPU-readback `HzbOcclusionTester` and `OcclusionFrameResults`
(`visible_by_draw` bytes) are removed:

- The base pass stops reading `ctx.current_view.occlusion_results`.
- The unused shadow culling shaders `VsmInstanceCulling.hlsl` and
  `ConventionalShadowCasterCulling.hlsl` are replaced by the shared list
  builder.

Documents updated with the implementation:

- ARCHITECTURE stage table rows 3, 5 and 8
- [depth-prepass.md](depth-prepass.md) (two phases)
- [base-pass.md](base-pass.md) (indirect lists)
- [translucency.md](translucency.md)
- [shadow-service.md](shadow-service.md) (two-phase caster lists)

[roadmap](../../ROADMAP.md#to-decide):

- VX-OCC-01 (shadow reuse of camera visibility) is resolved by §6.4: no reuse.
- VX-OCC-02 (AABB candidates) is resolved by §2.1.

- VX-OCC-05 and VX-OCC-06 track §10.
- VX-CULL-01 (popping at the edge of the picture) is gone for camera views: the
  CPU no longer rejects what they draw.

## 10. Future Culling Granularity

Mesh views of a few thousand triangles are the granularity this design delivers.
The two steps below are where finer granularity goes next. They build on §2-§5
without replacing any of it.

### 10.1 Cluster Culling Through Vertex Pulling (VX-OCC-05)

**What it is.** The cooker partitions each mesh view into clusters of about 128
triangles, each with:

- local bounds
- a normal cone for back-facing rejection

**How it works.**

1. The cull kernels gain a second level: a visible draw expands into its
   clusters.
2. Each cluster gets the same frustum, coverage and two-phase occlusion tests,
   plus the cone test.
3. Visible clusters are compacted per draw.
4. The draw renders `visible_clusters × 128 × 3` vertices.
5. The vertex shader decodes cluster and triangle from `SV_VertexID` through the
   compacted cluster list. Short clusters pad with degenerate triangles.

This is the approach that GPUs without mesh shaders use. It needs no
graphics-layer feature Oxygen lacks: vertex pulling, compute and
`ExecuteIndirect` are all present.

**Why it is not in this design.**

- Mesh views already cull large meshes in parts.
- Clusters add four things:
  - a cluster asset format
  - a second culling level
  - a decode path in every mesh vertex shader
  - their own validation surface

**Built on.** It is built on this design's rows, history, lists and compaction.
Each cluster of a draw then needs a history of its own.

**Sequencing.** It starts after VX-OCC-04 meets its validation gates (§8).

### 10.2 Mesh-Shader Raster Path (VX-OCC-06)

**Deferred because a capability is missing.**

- ShaderBake compiles amplification and mesh shaders.
- The graphics layer has neither a mesh pipeline state stream nor a
  `DispatchMesh` command.
- It does not detect the hardware mesh-shader tier.

**What it would add.** With clusters (§10.1) in place, an amplification shader
would cull clusters and a mesh shader would emit their triangles. That replaces
the vertex-pulling decode and its padding. It changes efficiency, not which
triangles are culled.

**Prerequisites.**

1. Graphics-layer mesh pipeline and `DispatchMesh` support, with tier detection.
2. §10.1 clusters.
3. The vertex-pulling path kept as the fallback for hardware without mesh
   shaders.
