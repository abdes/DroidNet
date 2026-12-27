# Scene preparation

**Phase:** Cross-phase refinement supporting Phase 3 deferred core **Status:**
`ready` **Authority:** This document is the authoritative LLD for the ScenePrep
-> InitViews -> PreparedSceneFrame seam. It refines, but does not replace,
[architecture.md](architecture.md),
[stages-and-services.md](stages-and-services.md),
[init-views.md](init-views.md), [depth-prepass.md](depth-prepass.md), and
[base-pass.md](base-pass.md).

## 1. Scope and Context

### 1.1 What This Covers

This document defines the target runtime contract for Vortex ScenePrep after the
Phase-1 substrate migration and before Phase-3 stage implementations are allowed
to depend on it.

It covers:

- ScenePrep ownership and lifetime
- the authoritative traversal model
- the canonical per-view published payload
- the contract between ScenePrep, InitViews, Renderer Core, and downstream stage
  modules
- upload/materialization timing for view-dependent prepared-scene data
- multi-view-safe state isolation

### 1.2 What This Does Not Change

This document does **not** change the architecture-level ownership model:

- `ScenePrep` remains reusable substrate, not a frame owner
- `InitViewsModule` remains the stage-2 owner and publisher of per-view scene
  work packets
- `SceneRenderer` remains the owner of frame order and downstream per-view
  iteration
- `Renderer Core` remains the owner of `RenderContext`, upload infrastructure
  lifetime, view publication, and composition

### 1.3 Why This Document Exists

The migrated ScenePrep substrate is structurally useful, but the surrounding
LLDs currently leave room for contradictory interpretations in four areas:

1. what the canonical output is
2. what is kept from frame to frame, and what is made for each view
3. when view-dependent uploads are allowed to happen
4. whether downstream stages are allowed to re-filter or effectively re-traverse
   scene data on their own

This LLD closes those gaps.

### 1.4 Non-Negotiable Design Goals

1. **Stage 2 goes at most once over the shapes of a scene per frame**, and only
   when the scene says that some shape has changed. It never goes over its other
   nodes. The scene keeps the
   [list of its shapes](../composition/component-store.md#who-has-what).
2. **Zero full scene traversals in downstream stages.**
3. **No pass is allowed to rediscover pass routing from the scene graph.**
4. **The canonical published payload must be stable, explicit, and
   multi-view-safe.**
5. **What no camera changes is made once, and all views share it.** For a view,
   only its LODs and the order of its transparent draws are made.
6. **ScenePrep must not silently become a second renderer below
   `SceneRenderer`.**

## 2. Architectural Position and Ownership

### 2.1 Responsibility Table

| Owner                    | Responsibilities                                                                                               | Must Not Own                                                                        |
| ------------------------ | -------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------- |
| `ScenePrep` substrate    | finding what changed in a scene, its rows and bins of draws, and what each view keeps of it                    | frame order, view publication policy, downstream per-view iteration, pass execution |
| `InitViewsModule`        | stage-2 orchestration, one preparation of the scene, one for each published view, prepared payload publication | frame-global stage ordering, stage-3/stage-9 draw execution                         |
| `SceneRenderer`          | stage ordering, current-view iteration for downstream stages                                                   | scene traversal internals, ScenePrep cache policy                                   |
| `Renderer Core`          | `RenderContext`, upload infrastructure lifetime/reset, typed publication stack, view lifecycle, composition    | scene-policy ownership, scene-stage ordering                                        |
| downstream stage modules | consume prepared payload for the current view and build draw commands                                          | direct scene traversal, ownership of ScenePrep state, ad hoc scene-prep publication |

### 2.2 Hard Boundary Rules

1. `PreparedScene` is a persistent, stage-owned object, one for each scene that
   is drawn. It is not scratch that is made for a view.
2. `InitViewsModule` is the only normal runtime caller that may drive ScenePrep
   for the desktop scene-renderer path.
3. `DepthPrepassModule`, `BasePassModule`, `TranslucencyModule`, and later
   stages consume published prepared-scene products only.
4. Downstream stages get `PreparedScene` only to read, through
   `PreparedSceneFrame`.
5. No downstream stage may walk the scene graph, rescan all scene nodes, or
   rebuild material/pass classification for the current view.

## 3. Canonical Data Contracts

### 3.1 Persistent Working State: `PreparedScene`

`PreparedScene` is what is kept of one scene from frame to frame. The
[GPU scene](../proposals/gpu-scene/README.md#scene-preparation) says how each
part works:

- what is known of each shape, and the row with its place
- the rows of the draws, and their bins, one for each pipeline
- for each view a `SceneView`: the LOD that it shows of each shape, and the
  order of its transparent draws

It uses the `GeometryResidency` and the `MaterialResidency` of the renderer.

Ownership rule:

- `InitViewsModule` owns one for each scene that is drawn, from its first frame
  until the scene has ended
- it does not keep its scene alive
- harnesses may make one of their own

A view that keeps no state gets its `SceneView` anew for each picture. That of a
view that is gone goes with `RemoveViewState`.

### 3.2 Canonical Published Payload: `PreparedSceneFrame`

`PreparedSceneFrame` is the canonical published prepared-scene payload for one
view within one frame.

Although the type name contains "Frame", its semantic unit for SceneRenderer
consumption is:

- one published view
- in one frame
- after stage-2 ScenePrep preparation/finalization

Authoritative content lives here:

- the runs of draws: the bins of the scene, and then the transparent draws of
  the view, from far to near
- the slots of the rows of the shapes and draws, which are the same for all
  views, and of the LODs that this view shows
- the `PreparedScene` and the `SceneView`, for who needs a single draw, as
  picking and the outline do
- the shadow casters at the LODs that the view shows, each with all that decides
  about its shadow
- explicit current / previous deformation publication slots
- any other per-view prepared-scene arrays needed by downstream stages

The runs have more than the view draws: the bins have every LOD that some view
has shown, and the CPU tests nothing against the camera. The
[culling shader](occlusion.md#21-culling-units-and-records) leaves out what this
view does not show.

Geometry residency and geometry content have different identities.
`ResidentMesh::revision` changes when a mesh has arrived, also when it takes the
place of another one under the same handle. A mesh that is not there yet is not
drawn, and casts no shadow. `PreparedShapes` keeps the revision from which the
draws were made, and each `ShadowCaster` has it; `InitViewsModule` publishes the
casters without evaluating light volumes. A view keeps its list from frame to
frame, and gets another one only when a draw, a place or a LOD is different, so
that `ShadowService` knows by the list itself that nothing changed.
ShadowService selects those that matter to a light. Stable handles alone do not
certify unchanged geometry.

Explicit exclusion:

- per-light/cascade caster-volume bounds and selected caster lists
- visible receiver bounds
- conventional shadow draw records

Those are not Stage-2 `PreparedSceneFrame` products. Later shadow phases publish
shadow data through `ShadowFrameBindings` / `ViewFrameBindings` once
`ShadowService` owns stage-8 production. `InitViewsModule` may publish the
prepared-scene data that later shadow services consume, but it must not pretend
to own the shadow payload itself during the Phase-3 deferred-core baseline.

Authoritative rule:

- if a downstream stage needs prepared scene data, it must be reachable from
  `PreparedSceneFrame` or from an explicitly published auxiliary product keyed
  to it

### 3.2.1 Frame-Shared Motion History Boundary

The place and the last place of each shape are in the `ShapeRows` of its scene,
on the GPU. `PreparedScene` keeps them from frame to frame, as
[handling changes](../proposals/gpu-scene/handling-changes.md#the-last-place)
says. The history of deformations belongs to the renderer.

Required split:

- `PreparedScene`, once for each scene that is drawn:
  - a row for each shape, which it keeps while it lives
  - finds what changed by the revisions of the scene, before the first view
  - goes when the scene has ended
- renderer-owned deformation-history cache:
  - current-state source identity:
    - `NodeHandle`
    - producer family
    - deformation contract hash
  - renderer publication/history identity:
    - `NodeHandle`
    - geometry asset key
    - LOD index
    - submesh index
    - producer family
    - deformation contract hash
  - rolls current -> previous once per frame
  - invalidates on geometry / skeleton / morph / material-deformation contract
    change
  - retires stale entries independently of view preparation
- ScenePrep / InitViews:
  - touches frame-global motion-history state once, before the first view, and
    only for the parts that were given a motion
  - publishes frame-global current/previous deformation buffers, at the index of
    each draw, for all views

ScenePrep must not use traversal order or view-local allocation order as the
authoritative identity for previous-frame motion data.

### 3.3 Internal Backing Storage

Because `PreparedSceneFrame` has spans, stage-2 must own stable backing storage
for every published view.

The implementation may name this storage differently, but the contract is:

```cpp
struct PreparedSceneViewStorage {
  std::vector<DrawRun> draw_runs;
  std::vector<DrawWithState> motion_vector_draws;

  PreparedSceneFrame prepared_frame {};
};
```

No draw is copied into it. A run only says where a list has its draws, and how
many.

Rules:

1. backing storage is isolated per published view
2. spans exported through `PreparedSceneFrame` must remain valid until that view
   is no longer needed for the frame
3. multi-view execution must not alias one view's prepared payload with another
   view's payload

### 3.4 Helpers of a pass

A pass may keep a list of draws of its own, such as those that need the
auxiliary velocity pass. Such a list has `DrawIndex` entries, which lead to the
rows. It never has copies of a draw, and never goes back to scene nodes.

### 3.5 Published Auxiliary Products

The following auxiliary products may be published alongside
`PreparedSceneFrame`:

- velocity / motion classification at the index of each draw
- current / previous deformation publication handles or slots
- culling statistics
- optional lists of draw indices for one pass

All auxiliary products must be keyed by the index of a draw or by stable scene
identity. They must never be keyed only by raw scene traversal order.

Shadow payload is intentionally excluded from this Stage-2 auxiliary set.
`ShadowService` publishes it later through `ShadowFrameBindings` once stage 8
has produced the data.

## 4. Runtime Sequence and Traversal Budget

### 4.1 Authoritative Runtime Sequence

The desktop runtime path must follow this sequence:

```cpp
auto InitViewsModule::Execute(const RenderContext& ctx) -> void {
  // Once for the scene, before its views.
  auto& prepared_scene = KeepScene(ctx);
  prepared_scene.Prepare(ctx.frame_sequence);

  for (const auto& view_entry : ctx.frame_views) {
    if (!view_entry.is_scene_view || view_entry.resolved_view == nullptr) {
      continue;
    }
    // Its LODs, the draws that are missing, and the order of the transparent.
    prepared_scene.PrepareView(
      view_entry.view_id, keeps_state, *view_entry.resolved_view);
  }

  // Once, when all views are prepared and none is drawn.
  SendChanges(prepared_scene);
  PublishDraws(prepared_scene);
}
```

The phase split above is binding:

- one phase for the scene, which finds what changed
- one per-view preparation phase
- one phase that sends all that changed, for all views together
- one publication for each view, after that

### 4.2 Traversal Budget

This budget is mandatory for the normal desktop runtime path.

| Operation                                                                          | Allowed Count                                              |
| ---------------------------------------------------------------------------------- | ---------------------------------------------------------- |
| full scene graph traversal                                                         | 0                                                          |
| pass over the shapes of one active scene                                           | at most 1 per frame, and 0 when nothing changed            |
| loop over plain arrays with an entry for each shape                                | the choice of the LODs, and few others, per published view |
| build pass routing                                                                 | once for each draw, when it is made                        |
| reclassification of material/pass routing from raw scene data in downstream stages | 0                                                          |

Interpretation:

- Vortex may touch the nodes of the shapes once per scene per frame, and only
  when some of them changed
- for a view, it may go over arrays that have a few bytes for each shape, and
  over its transparent draws, and touches no node
- Vortex must not degrade into `O(shapes * number_of_views * number_of_passes)`
- previous-frame motion identity must also be resolved in the phase for the
  scene, not once per view
- current authoritative producer state is instance-keyed, while renderer
  publications/history are LOD-aware render identities materialized for the
  active views in the frame

### 4.3 Multiple Scenes

If a frame ever contains multiple distinct scenes, the budget applies per scene:

- one `PreparedScene` per active scene
- at most one pass over the shapes per scene
- per-view preparation for the views that belong to that scene

## 5. Interface Contract

### 5.1 The API of `PreparedScene`

Its phases are calls of their own, in this order in each frame:

```cpp
class PreparedScene {
 public:
  auto OnFrameStart(frame::Slot slot) -> void;
  auto Prepare(frame::SequenceNumber frame) -> void;

  // For each view.
  auto PrepareView(ViewId view, bool keeps_state,
                   const ResolvedView& camera) -> void;

  auto SendChanges(RowWritePass& row_write_pass) -> bool;
};
```

- It has the data, and runs the
  [stages](../proposals/gpu-scene/README.md#scene-preparation) over it. They are
  functions, and keep nothing.
- When `SendChanges` fails, the scene is not drawn, and the next `Prepare`
  [makes the same rows again](../proposals/gpu-scene/handling-changes.md#when-it-fails).
- A scene can be prepared several times in one frame, as when an offscreen view
  is drawn too. Nothing is sent twice.

### 5.2 `InitViewsModule` Ownership Contract

`InitViewsModule` owns:

- per-view prepared-scene backing storage reused across frames
- one `PreparedScene` for each scene that is drawn

`InitViewsModule` does **not** own the history of deformations. It consumes the
renderer's, and publishes the current frame's prepared-scene view over it.

Target ownership shape:

```cpp
class InitViewsModule {
 private:
  Renderer& renderer_;
  std::unordered_map<scene::Scene::LifetimeId,
    std::unique_ptr<sceneprep::PreparedScene>> prepared_scenes_;
  std::unordered_map<ViewId, PreparedSceneViewStorage> prepared_views_;
};
```

### 5.3 Publication Contract

The stage-2 published product is a per-view `PreparedSceneFrame`.

Publication rule:

- stage 2 publishes one prepared-scene payload per published scene view in
  `RenderContext::frame_views`
- `InitViewsModule` retains the per-view backing storage and exposes
  `GetPreparedSceneFrame(ViewId)` as the stage-local publication surface
- `SceneRenderer` binds the selected payload into
  `RenderContext.current_view.prepared_frame` before downstream per-view stages

If helper visibility lists are published, they are auxiliary products only and
must be tied to the same prepared-scene publication.

## 6. Resource Management and Upload Timing

### 6.1 Ownership Split

Upload infrastructure ownership remains:

- **Renderer Core:** upload coordinator lifetime, per-frame reset/opening of
  upload windows, transient allocator lifetime, `RenderContext`
- **ScenePrep / InitViews:** view-dependent writes into those already-open
  facilities

This means stage 2 is allowed to write to the GPU, but only through
Renderer-Core-owned infrastructure that was reset/opened earlier in the frame.

### 6.2 Making and sending

1. **Making**, on the CPU: `Prepare` and `PrepareView` change the rows and lists
   there, and note what the GPU does not have yet.
2. **Sending**, once for all views: the meshes that somebody asked for, then the
   materials, and at last the places, draws and lists together, with
   [RowWritePass](../proposals/gpu-scene/handling-changes.md).

### 6.3 Timing Rules

1. `Prepare` and `PrepareView` send nothing.
2. `InitViewsModule` publishes a `PreparedSceneFrame` only after everything was
   sent, so its slots are those of the buffers that have the new rows.
3. Downstream stages must not "repair" missing ScenePrep uploads.
4. No stage after InitViews may prepare the current view again.

## 7. Downstream Consumption Contract

### 7.1 What DepthPrepass, BasePass, and Later Stages Consume

The primary input to downstream stages is the current view's
`PreparedSceneFrame`.

At minimum, downstream stages may consume:

- the runs of draws
- the slots of the rows, and of the LODs that the view shows
- any stage-specific auxiliary lists of draw indices

### 7.2 What Downstream Stages Must Not Do

Downstream stages must not:

- traverse `scene::Scene`
- iterate all scene nodes to rebuild visibility
- classify material/pass routing from raw materials again
- construct their own competing prepared-scene payloads

### 7.3 Pass Routing

Which passes draw a draw is found when it is made, and is in its row.

Rules:

1. it is expressed through `PassMask`
2. the bin of a draw follows from it, so each opaque run has one pipeline, and
   the transparent draws are apart
3. a pass takes the runs that it needs. What else decides, such as casting
   shadows, the culling shader finds in the row
4. no stage goes over all draws on the CPU just to find out which ones it needs

## 8. Multi-View Rules

### 8.1 Per-View Isolation

Every published view gets its own prepared-scene backing storage and published
payload.

This is required even when:

- all views reference the same scene
- all views use the same shading mode
- all views have identical capability sets

### 8.2 Shared Work vs View-Specific Work

Shared across views:

- finding what changed in the scene
- the rows of places and draws, and the bins

View-specific:

- LOD selection
- the order of the transparent draws
- what is in sight, which the GPU finds out
- the published payload

### 8.3 No Cross-View Accumulation Bug

It is a defect if what one view shows changes what another one draws. The bins
have the draws of all views, so each view leaves out what is only for others: a
draw counts for a view when the view shows its LOD.

The contract is:

- rows and bins are shared
- published prepared payloads may not be shared or merged across views

## 9. Testability Approach

1. **Budget test:** Verify that a scene that stands still makes and sends
   nothing, for any number of views, also when their cameras move.
2. **Downstream no-retraversal test:** Verify stage 3 and stage 9 execute
   without invoking scene traversal utilities.
3. **Publication test:** Verify each published view receives a distinct
   `PreparedSceneFrame` with stable spans and bindless slots.
4. **Random edits:** Edit a scene in any order, and verify after each frame that
   the draws of each view are those that the scene has now.
5. **Multi-view isolation test:** Render two views of the same scene with
   different frusta; verify prepared payloads differ appropriately and do not
   alias storage.
6. **Harness compatibility test:** Verify single-pass / render-graph / offscreen
   harnesses can still build isolated prepared-scene payloads explicitly when
   they opt out of the normal desktop runtime path.

## 10. Drift Blockers

The following are architectural defects, not design variations:

1. making for each view, or in each frame, what does not depend on a camera and
   did not change
2. publishing a second list of prepared draws beside `PreparedSceneFrame`
3. allowing stage 3 or stage 9 to rescan the scene graph
4. rebuilding coarse material/pass routing in downstream stages
5. drawing the bins for a view without leaving out what only other views show
6. moving upload infrastructure ownership from Renderer Core into ScenePrep
7. treating ScenePrep as a hidden frame owner below `SceneRenderer`

## 11. Closure

Future GPU-driven culling, occlusion feedback, or visibility compaction work is
allowed only if it preserves the ownership model and traversal budget defined
here.
