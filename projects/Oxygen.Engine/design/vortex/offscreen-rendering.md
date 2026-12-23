# Offscreen Rendering LLD

**Phase:** 5E — Remaining Services **Deliverable:** D.18 **Status:**
`validated by VTX-M06B`

> VTX-M06B implementation note: the public `ForOffscreenScene()` facade now
> executes a Vortex-native one-view scene-renderer path into the caller-provided
> framebuffer, with deferred and forward shading selection. Its runtime behavior
> was validated.
>
> Scope correction: `ShadingMode::kForward` means a real solid forward scene
> product that writes directly to SceneColor with forward lighting. A forward
> wireframe/debug render is useful proof that the offscreen route can execute a
> forward-selected view, but it is not a substitute for the solid forward
> offscreen product required by this LLD.

## 1. Scope and Context

### 1.1 What This Covers

The three facades for rendering outside a running application:

- `ForSinglePassHarness()` — single pass, validated context
- `ForRenderGraphHarness()` — render graph, validated context
- `ForOffscreenScene()` — scene-derived offscreen rendering

### 1.2 Architectural Authority

- [ARCHITECTURE.md](ARCHITECTURE.md) — non-runtime facade contracts
- PRD §6 — offscreen rendering requirements
- Existing facade implementations in the engine

## 2. Facades

`Renderer` has three ways to draw outside the frames of a running application.
Each returns a facade that is filled in with setters, checked, and turned into
something that can run.

| Facade                    | Runs                             | You supply                                                                               | It derives                                                |
| ------------------------- | -------------------------------- | ---------------------------------------------------------------------------------------- | --------------------------------------------------------- |
| `ForSinglePassHarness()`  | One pass that you call           | Frame session, output target; the view, the prepared frame and shader inputs when needed | The shader inputs, when you give none                     |
| `ForRenderGraphHarness()` | One coroutine of passes, yours   | The same, and the coroutine                                                              | The same; it clears the registered passes before each run |
| `ForOffscreenScene()`     | A whole scene through one camera | Frame session, scene, view intent, framebuffer; the pipeline when it is not deferred     | The view, the prepared frame and every shader input       |

```cpp
auto facade = renderer.ForOffscreenScene();
facade.SetFrameSession(session);
facade.SetSceneSource({ .scene = scene });
facade.SetViewIntent(Renderer::OffscreenSceneViewInput::FromCamera(
  "Preview", view_id, view, camera));
facade.SetOutputTarget({ .framebuffer = framebuffer });
facade.SetPipeline(Renderer::OffscreenPipelineInput::Forward());

if (auto offscreen = facade.Finalize()) {
  offscreen->ExecuteNow();
}
```

`FacadePresets.h` has ready ones for previews and captures.

### 2.1 What is checked, and what is not

- What you set is kept apart from the `RenderContext`. **Only what `Finalize()`
  returns can run.** Presets take the same way.
- `Validate()` returns a report with a code for each fault, such as
  `scene_source.missing`. `Finalize()` returns that report instead of throwing:
  a missing camera is an ordinary answer, not an exception.
- `CanFinalize()` is a hint. `Finalize()` can still refuse.
- A harness checks that a context is complete enough to run a pass. It does
  **not** check that the pass has everything it wants, or that a graph is
  correct. Some passes need only a target; others need a view, a prepared frame
  or a service. The author of the pass or the graph answers for that, and for
  the state of any resource besides the output target.
- Every run starts from a clean context, so nothing registered by one run is
  seen by the next.

### 2.2 Why there are three

The offscreen scene speaks of scenes, cameras and targets. If it also accepted a
prepared frame or shader inputs, it would be a third harness, and each caller
would have to know how a frame is prepared. If the graph harness prepared
scenes, it would be a second runtime. So each keeps its level, even where they
share code.

Composition is not part of an offscreen scene: its framebuffer is already the
destination.

## 3. Pipelines for an offscreen scene

`OffscreenPipelineInput` chooses the shading mode and a
[feature profile](#64-feature-gated-variant-validation).

- `Deferred()`, the default: GBuffer, deferred lighting and post-processing, at
  the full cost.
- `Forward()`: no GBuffer. The base pass writes SceneColor with forward
  lighting, which suits thumbnails and material previews.
- `DepthOnly()` and `ShadowOnly()` stop after those products.

A forward wireframe may reuse the opaque and masked draw selection, but it does
not replace the solid forward product.

## 4. Running it

- `ExecuteNow()` runs a frame of its own: it opens an offscreen frame session,
  updates the scene, resolves the camera, renders the one view and submits.
- `ExecuteInsideFrame(frame_context)` renders inside the application's frame.
- Before you save a capture, wait for its readback and ask
  `IsOutputCaptureEligible()`.
- A view with persistent state, such as adapted exposure, keeps it between runs.
  End it with `ReleaseOffscreenViewState`.

## 5. What the renderer guarantees

It draws to any framebuffer, with one view, and needs no window and no swap
chain.

## 6. Testability Approach

### 6.1 ForSinglePassHarness Tests

1. Create harness → execute depth pass → read back depth → verify values
2. Create harness → execute base pass → read back GBuffer → verify encoding
3. Create harness → execute tonemap → read back LDR → verify curve

### 6.2 ForRenderGraphHarness Tests

1. Create graph → execute multi-pass → verify final output

### 6.3 ForOffscreenScene Tests

1. Offscreen deferred → read back → verify lit scene
2. Offscreen solid forward → read back → verify lit scene (no GBuffer)
3. Thumbnail (256×256) → read back → verify correct downscaled output
4. Material preview → read back → verify material appearance

### 6.4 Feature-Gated Variant Validation

Per PRD §6.6, validate these variants:

- Depth-only renderer (only depth prepass, no BasePass/lighting)
- Shadow-only renderer (only shadow service active)
- No-environment renderer (no sky/fog/IBL)
- Diagnostics-only renderer (only diagnostics overlay)
- No-shadowing renderer (shadowing capability disabled)

Each variant must compile, run, and produce expected output (capability-gated
stages are null-safe no-ops). `ViewFeatureProfile.h` has their masks. What each
one must and must not produce:

| Variant          | Required products                                                                       | Disabled products                                                                             | Consumers that must be safe                                                             |
| ---------------- | --------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------- |
| Depth-only       | Prepared view, SceneDepth, optional depth diagnostics.                                  | SceneColor, GBuffer, lighting, shadows, environment, translucency, post-process color output. | Resolve/post/composition paths must not require SceneColor for the depth-only contract. |
| Shadow-only      | Prepared view, light selection, shadow frame bindings/surfaces for eligible lights.     | Main SceneColor/GBuffer/lighting/environment/post products.                                   | Shadow service must not depend on base-pass color products.                             |
| No-environment   | Prepared view, depth, GBuffer/SceneColor, lighting, optional shadows, post/composition. | Environment frame bindings, sky/atmosphere/fog/IBL, volumetric/local-fog products.            | Lighting/translucency must see invalid environment slots and remain stable.             |
| No-shadowing     | Prepared view, depth, GBuffer/SceneColor, lighting, environment/post as requested.      | Shadow frame bindings and shadow surfaces.                                                    | Lighting, environment, and translucency must not sample stale shadow descriptors.       |
| No-volumetrics   | Environment bindings may exist for sky/height fog; non-volumetric sky/fog may render.   | Integrated light scattering and volumetric fog/local-fog volumetric products.                 | Stage 15 and translucency must treat volumetric slots as invalid.                       |
| Diagnostics-only | Diagnostics pass/product records and overlay/composition output if requested.           | Scene lighting, shadows, environment, translucency, post products unless explicitly enabled.  | Diagnostics overlay path must not fabricate scene products.                             |

Every disabled state must be represented by invalid shader-visible indices,
`valid=false` diagnostics products, omitted RenderDoc pass scopes, or explicit
disabled diagnostics records.

## 7. Headless integration

The D3D12 `OffscreenTestFixture` creates a backend and command queues without a
surface or swapchain. `ReadbackTestFixture` and native exposure tests use it.
Backend offscreen execution therefore exists.

The remaining qualification is the supported full-engine headless application
and CI lifecycle, tracked as
[VX-OFFSCREEN-01](../../ROADMAP.md#vx-offscreen-01). M06B's recorded MultiView
preview/capture proof covers embedded offscreen rendering.
