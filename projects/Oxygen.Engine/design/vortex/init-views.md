# InitViews

**Phase:** 3 — Deferred Core **Deliverable:** D.8 **Status:** `ready`

## V0.1 Production Extension

[Editor V0.1 rendering](editor-rendering.md) extends the prepared-scene/view
contract with resolved Local/Inherit flags, per-instance receiver eligibility,
Auto/Fixed camera projection and an editing-main-view representation mask.
Preserve frame caster/light eligibility when that view mask hides geometry.
Authored Hidden and camera-frustum exclusion remain distinct. The dedicated
contact caster-depth pass is a ShadowService product, not a new InitViews GPU
pass or a reason to add another full ScenePrep traversal. Original phase
evidence remains scoped to the original prepared-scene behavior.

## Frame exposure setup

InitViews does not convert the inactive manual EV into an overloaded scalar.
Resolve canonical scene/camera/per-view settings and transient lifecycle input
at the frame boundary through PostProcessService. Renderer Core supplies the
validated source/root state and pins prior generations before view execution.

PostProcessService's early GPU resolve publishes immutable FrameExposureData
through the existing view bindings before the first HDR producer. Order its UAV
write before all SRV reads. Stage 22 writes the separate current exposure state;
it never rewrites that frame's P. Shared readers use pinned prior source state.
The [state and lifetime contract](post-process-service.md) owns the numerical
solve; InitViews routes it without becoming another exposure authority.

SceneRenderer selects the two-mode HDR descriptor/lease key from matching
completed eligibility status. First unseeded/remeter/stateless Auto uses FP32.
Resize/format changes preserve exposure; only incompatible color/camera
histories reset. Source gain validity is not consumer-format suitability.

## 1. Scope and Context

### 1.1 What This Covers

`InitViewsModule` — the stage-2 orchestrator responsible for visibility culling,
ScenePrep dispatch, per-view prepared-scene publication, and dynamic
primitive-mask tracking. It is the first scene-specific render stage in the
23-stage frame and the gateway through which all downstream GPU passes receive
their work.

### 1.2 Stage Position

| Position    | Stage                   | Notes                                                       |
| ----------- | ----------------------- | ----------------------------------------------------------- |
| Predecessor | Stage 1 (OnFrameStart)  | Frame constants, camera, SceneTextures allocation           |
| **This**    | **Stage 2 — InitViews** | Visibility + prepared-scene publication                     |
| Successor   | Stage 3 (DepthPrepass)  | Depth-only pass consuming the current-view prepared payload |

### 1.3 Architectural Authority

- [architecture.md §6.2](architecture.md) — stage table, row 2
- [architecture.md §6.3.1](architecture.md) — deferred-core invariants
- [architecture.md §5.1.3](architecture.md) — frame dispatch pipeline
- [scene-preparation.md](scene-preparation.md) — authoritative ScenePrep runtime
  contract and traversal budget

### 1.4 Required Invariants For This Module

This module must preserve the following invariants from
[architecture.md §6.3.1](architecture.md):

- `InitViews` is the per-frame publisher of per-view prepared scene packets
- `Renderer` materializes the eligible frame-view set and selects the current
  scene-view cursor; `InitViewsModule` publishes per-view packets, but
  `SceneRenderer`, not `InitViewsModule`, owns downstream stage execution for
  the selected current view
- downstream stages consume the published prepared-scene payload for the current
  view selected in `RenderContext`
- the desktop runtime path goes at most once over the shapes of a scene per
  frame, then makes for each view only what depends on its camera

## 2. Interface Contracts

### 2.1 File Placement

Per [file-placement.md](file-placement.md):

```text
src/Oxygen/Vortex/
└── SceneRenderer/
    └── Stages/
        └── InitViews/
            ├── InitViewsModule.h
            └── InitViewsModule.cpp
```

### 2.2 Public API

```cpp
namespace oxygen::vortex {

class InitViewsModule {
 public:
  explicit InitViewsModule(Renderer& renderer);
  ~InitViewsModule();

  // Non-copyable, non-movable (owns pipeline state)
  InitViewsModule(const InitViewsModule&) = delete;
  auto operator=(const InitViewsModule&) -> InitViewsModule& = delete;

  /// Stage 2 entry point. Called once per frame.
  /// Iterates `RenderContext::frame_views`, builds one prepared-scene payload
  /// per eligible scene view, and stores those payloads for downstream
  /// SceneRenderer-owned per-view execution.
  void Execute(RenderContext& ctx, SceneTextures& scene_textures);

  /// Query a published prepared-scene payload for a view after Execute().
  [[nodiscard]] auto GetPreparedSceneFrame(ViewId view_id) const
      -> const PreparedSceneFrame*;

 private:
  Renderer& renderer_;

  // What is kept of each scene from frame to frame: rows, bins, and what each
  // view shows.
  std::unordered_map<scene::Scene::LifetimeId,
    std::unique_ptr<sceneprep::PreparedScene>> prepared_scenes_;

  // Per-view prepared-scene backing storage, reused across frames.
  struct PreparedSceneViewStorage;
  std::unordered_map<ViewId, PreparedSceneViewStorage> prepared_views_;
};

}  // namespace oxygen::vortex
```

### 2.3 Ownership and Lifetime

| Owner                                                                                                   | Owned By                     | Lifetime                                                               |
| ------------------------------------------------------------------------------------------------------- | ---------------------------- | ---------------------------------------------------------------------- |
| `InitViewsModule`                                                                                       | `SceneRenderer` (unique_ptr) | Same as SceneRenderer                                                  |
| `PreparedScene`: the rows of the shapes and draws of a scene, their bins, and `LodInputs`               | `InitViewsModule`            | From the first frame in which the scene is drawn, until the scene ends |
| per-view prepared-scene storage                                                                         | `InitViewsModule`            | Reused across frames, isolated per view                                |
| `SceneView`: the LOD that a view shows of each shape of a scene, and the order of its transparent draws | `PreparedScene`              | Per `ViewId`, until `RemoveViewState` or until the scene ends          |

## 3. Data Flow and Dependencies

### 3.1 Inputs

| Source        | Data                         | Access Pattern                                               |
| ------------- | ---------------------------- | ------------------------------------------------------------ |
| Renderer Core | `RenderContext::frame_views` | Per-frame view set materialized from published runtime views |
| Renderer Core | `RenderContext::scene`       | Active scene, whose revisions say what changed               |
| SceneTextures | Resolution, format config    | Via SceneTexturesConfig                                      |

### 3.2 Outputs

| Product                                      | Consumer                                                               | Delivery                                                                                                                                                                          |
| -------------------------------------------- | ---------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Per-view `PreparedSceneFrame` payloads       | DepthPrepassModule, BasePassModule, later current-view stage execution | Stored in `InitViewsModule` backing storage and rebound into `RenderContext.current_view.prepared_frame` for the current scene-view selected by Renderer Core                     |
| Motion-history / velocity auxiliary products | BasePassModule (opaque velocity), later stages                         | Published alongside the prepared-scene payload, keyed to prepared-frame indices / draw order and referencing explicit current/previous transform or deformation publication slots |
| Culling statistics                           | DiagnosticsService (Phase 5)                                           | Optional Tracy counters                                                                                                                                                           |

The places of shapes are of the scene, and all of its views read the same rows.
So are the [draws](../proposals/gpu-scene/README.md#drawrows), which are made
when a view first shows them. `PreparedScene` finds which of them changed before
the first view is prepared. They are sent once, with the materials, when the
last view is prepared and none is drawn.
[Handling changes](../proposals/gpu-scene/handling-changes.md) has how. When it
cannot be done, no view of the scene is drawn this time.

### 3.3 Sequence Diagram

```text
SceneRenderer::OnRender(ctx)
  │
  ├─ InitViewsModule::Execute(ctx, scene_textures)
  │     │
  │     ├─ PreparedScene::Prepare(frame_id)
  │     │     └─ which shapes are new, different, gone or have stopped
  │     │
  │     ├─ for each published view:
  │     │     ├─ ShownLods::Choose: its LODs
  │     │     └─ PreparedScene::PrepareDraws(view): the draws that are missing,
  │     │           and the order of the transparent ones
  │     │
  │     ├─ UploadRows(): the meshes, materials, places and draws that changed,
  │     │     for all views
  │     │
  │     ├─ PublishDraws(): the PreparedSceneFrame of each view
  │     │
  │     └─ Publish optional per-view auxiliary motion / velocity products
  │
  ├─ DepthPrepassModule::Execute(ctx, ...)   // consumes current-view PreparedSceneFrame
  └─ BasePassModule::Execute(ctx, ...)       // consumes current-view PreparedSceneFrame
```

## 4. Resource Management

### 4.1 GPU Resources

InitViewsModule owns no render or compute passes. What a view sees is found on
the GPU, by the [occlusion stage](occlusion.md). The rows and lists of a scene
stay on the GPU, and stage 2 has what changed written there through the
`RowWritePass` of Renderer Core.

### 4.2 CPU Allocations

| Resource                                | Lifetime              | Strategy                                               |
| --------------------------------------- | --------------------- | ------------------------------------------------------ |
| per-view prepared-scene backing storage | Per view per frame    | Reuse capacity across frames, isolate storage per view |
| `PreparedScene`                         | While the scene lives | Keeps the CPU side of its rows and bins                |

## 5. Shader Contracts

The rows and slots that it publishes are
[generated contracts](shader-contracts.md#410-generated-shared-contracts).

## 6. Stage Integration

### 6.1 Dispatch Contract

SceneRenderer calls `InitViewsModule::Execute(ctx, scene_textures)` at stage 2.
If `init_views_` is null, stage 2 is skipped with zero overhead.

### 6.2 Null-Safe Behavior

When null: downstream per-view stages receive no published prepared-scene
payloads. DepthPrepass and BasePass therefore receive no current-view
prepared-scene payload and emit no draw calls. SceneTextures remain in their
post-allocation state.

### 6.3 Capability Gate

`InitViewsModule` requires `kScenePreparation`. In the Phase 3 deferred-core
baseline that capability is expected to be active; if it is intentionally
absent, stage 2 stays null and no prepared-scene payloads are published.

## 7. ScenePrep Integration

### 7.1 Authoritative ScenePrep Contract

The authoritative ScenePrep runtime contract lives in
[scene-preparation.md](scene-preparation.md). `InitViewsModule` must use the
phase-explicit flow defined there; no view may start the preparation of the
scene again.

### 7.2 Sequence

The
[authoritative sequence](scene-preparation.md#41-authoritative-runtime-sequence)
is `PreparedScene::Prepare` once, `PrepareView` for each view, then one upload
and one publication.

### 7.3 Traversal Model and Per-View Refinement

The required cost model:

1. ask the scene for its revisions, and go over its shapes only when one of them
   is new
2. resolve current/previous places and deformation publications once for the
   scene
3. for each published view, choose the LODs of all shapes in one loop over plain
   arrays, and make only the draws that are missing
4. leave to the GPU what is in the frustum and what is hidden
5. publish one `PreparedSceneFrame` for the view
6. never re-traverse the scene graph in stage 3, stage 9, or later stages

## 8. Published Prepared-Scene Contract

The stage-2 canonical published product is `PreparedSceneFrame`, and there is no
second competing scene-prep payload. `InitViewsModule` publishes by retaining
per-view backing storage and exposing view-keyed payloads through
`GetPreparedSceneFrame(...)`; `SceneRenderer` then binds the selected payload
into `RenderContext.current_view.prepared_frame` before stage-3 and later
per-view dispatch.

Previous-frame identity is that of the row of a shape or a draw. It must not be
reconstructed from traversal order.

## 9. Testability Approach

1. **Unit test:** Prepare a scene with known geometry for given cameras. Verify
   that each view shows the right LODs and draws, and that nothing is made or
   sent again when nothing changed.
2. **Integration test:** Run full InitViews → DepthPrepass → BasePass pipeline.
   Verify that GBuffer contains data only for geometry present in the published
   prepared-scene payload consumed by downstream per-view stages.
3. **RenderDoc validation:** At frame 10, inspect that draw calls in
   DepthPrepass and BasePass match the published prepared-scene payload from
   InitViews without hidden scene re-traversal in the downstream stages.

## 10. Closure

Any further work on culling or on lists must preserve the traversal budget and
publication model defined in [scene-preparation.md](scene-preparation.md).
