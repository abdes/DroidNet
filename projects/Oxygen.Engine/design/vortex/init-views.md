# InitViews

- **Purpose:** What stage 2 publishes for each view, and what the later stages
  may rely on.
- **Status:** Built.
- **Reviewed:** Not yet

[Who has what](#who-has-what) · [The frame](#the-frame) ·
[PreparedSceneFrame](#preparedsceneframe) ·
[Deformations](#the-history-of-deformations) ·
[What later stages must not do](#what-later-stages-must-not-do) ·
[Editor views](#editor-views) · [Exposure](#frame-exposure-setup) ·
[Proof](#proof)

Stage 2 is the first stage of a frame that looks at the scene. It finds what
changed in the scene, has it written to the GPU, and publishes for each view
what is drawn. All later stages draw from that.

How a scene is prepared, and why nothing is made again that did not change, is
in [the GPU scene](gpu-scene/README.md#scene-preparation). This document is the
contract between stage 2 and the rest of the renderer.

## Who has what

| Owner                                                                         | What it has                                                                                 | What it does not do                                     |
| ----------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------- | ------------------------------------------------------- |
| `InitViewsModule`, one in the scene renderer                                  | One `PreparedScene` for each scene that is drawn, and the `PreparedSceneFrame` of each view | Decide the order of stages, or draw                     |
| `PreparedScene`                                                               | [What is kept of a scene](gpu-scene/README.md#scene-preparation) from frame to frame        | Keep the scene alive, publish, or know what a pass does |
| `SceneRenderer`                                                               | The order of the stages, and which view is drawn now                                        | Know how a scene is prepared                            |
| Renderer Core                                                                 | `RenderContext`, the lifetime of uploads and transient memory, and `RowWritePass`           | Know what a scene has                                   |
| [Depth prepass](depth-prepass.md), [base pass](base-pass.md) and later stages | The commands of their draws, and lists of draw indices of their own                         | Read the scene, or change what stage 2 published        |

- A `PreparedScene` lives from the first frame in which its scene is drawn until
  the scene ends.
- What a view keeps of a scene goes with `RemoveViewState`. A view that keeps no
  state gets it anew for each picture.
- `InitViewsModule` needs the capability `kScenePreparation`. Without it there
  is no module, no view has a `PreparedSceneFrame`, and the depth prepass and
  the base pass draw nothing.

## The frame

`InitViewsModule::Execute` runs once in a frame, for all views of
`RenderContext::frame_views`:

1. Prepare the scene.
2. Prepare each of its views.
3. Send all that changed, once.
4. Publish the `PreparedSceneFrame` of each view.

Steps 1 and 2 only work on the CPU. A view is published after everything was
sent, so its slots are those of the buffers that have the new rows. Later stages
never send what is missing.

When [sending fails](gpu-scene/handling-changes.md#when-it-fails), no view of
this scene is drawn in this frame, and the next one makes the same again.

A scene can be prepared several times in one frame, as when an offscreen view is
drawn too. Nothing is sent twice. A frame with several scenes does all of this
for each of them.

## PreparedSceneFrame

One for each view and frame. `SceneRenderer` puts the one of the view that is
drawn into `RenderContext::current_view.prepared_frame`. It has:

- the runs of draws: the [bins](gpu-scene/README.md#drawbins) of the scene, and
  then the transparent draws of the view, from far to near
- the slots of the rows of shapes and draws, which are the same for all views,
  and of the LODs that this view shows
- the `PreparedScene` and what the view keeps of it, for who needs a single
  draw, as picking and the outline do
- the shadow casters at the LODs that the view shows
- the slots of the current and the previous deformations, and the opaque draws
  that need the auxiliary velocity pass

Its promises:

- **It says what is drawn, and not what is seen.** The bins have every LOD that
  some view has shown. The [culling shader](occlusion.md) leaves out what this
  view does not show or see. A pass that draws a run without it is wrong.
- **Each opaque run has one pipeline.** Which passes draw a draw was found when
  it was made, and is in its row. A pass takes the runs that it needs.
- **It belongs to one view.** Its spans stay valid until the view is no longer
  needed in this frame, and no other view writes into them.
- **The list of casters is another one only when something in it changed**: a
  draw, a place, a mesh or a LOD. So `ShadowService` knows by the list itself
  that nothing changed.
- **There is no second list of prepared draws.** Anything else that stage 2
  publishes is keyed by the index of a draw, never by the order in which the
  scene was read.

Shadow maps, their draws and their bounds are not in it. `ShadowService`
publishes them in stage 8 through `ShadowFrameBindings`.

## The history of deformations

The last place of a shape is in its row, as
[handling changes](gpu-scene/handling-changes.md#the-last-place) says. The
history of what moves its vertices belongs to the renderer, and not to stage 2:

- The current state is known by the `NodeHandle`, the family of its producer,
  and the hash of the deformation contract. What was published is known by the
  geometry, the LOD and the submesh too.
- The current state becomes the previous one once in a frame.
- It ends when the geometry, the skeleton, the morphs or the deformation
  contract of the material change.
- Stage 2 touches it once, before the first view, and only for the parts that
  were given a motion. It publishes the buffers for all views, at the index of
  each draw.

[Runtime motion producers](runtime-motion-producers.md) has the producers.

## What later stages must not do

- read the scene, or go over its nodes
- decide again from the materials which pass draws a draw
- go over all draws on the CPU to find those that they need
- keep copies of draws: a list of a pass has `DrawIndex` entries
- prepare the view again, or publish prepared draws of their own

## Editor views

[Editor V0.1 rendering](editor-rendering.md) extends this contract with resolved
Local/Inherit flags, per-instance receiver eligibility, Auto/Fixed camera
projection and an editing-main-view representation mask. Preserve frame
caster/light eligibility when that view mask hides geometry. Authored Hidden and
camera-frustum exclusion remain distinct. The dedicated contact caster-depth
pass is a ShadowService product.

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

## Proof

That each view draws what its scene has now, and that nothing is made or sent
again without a change, is in the
[proof of the GPU scene](gpu-scene/README.md#proof). For the contract:

- Each published view gets a `PreparedSceneFrame` of its own. What one view
  shows never changes what another one draws.
- The depth prepass and the base pass draw only what is in it, and do not read
  the scene.
- A harness for a single pass or an offscreen view can make a `PreparedScene` of
  its own.
