# VX-SCENE-01: the GPU scene

- **Purpose:** Deliver [the GPU scene](../design/vortex/gpu-scene/README.md) and
  the [index pool](../src/Oxygen/Nexus/Docs/index-pool.md) of Nexus.
- **Status:** Done. All slices and the full verification are done.
- **Reviewed:** Not yet

At the end, a frame costs what changed in it, and not what is in the scene: on
the CPU, in what is sent, in light and in shadows.

## Not included

- **Faster filters and passes**, the one of point shadows among them, and the
  shadow maps of the sun: [VX-PERF-01](../ROADMAP.md#vx-perf-01).
- **Other ways to draw**, such as one draw for many equal shapes. The design
  only
  [keeps the way open](../design/vortex/gpu-scene/README.md#what-later-ways-of-drawing-find-here).

## Slices

S1 to S3 each make the renderer of today faster, and need nothing of each other.

**S4 to S13 build the GPU scene itself**, which is
[its main document](../design/vortex/gpu-scene/README.md) and
[Handling changes](../design/vortex/gpu-scene/handling-changes.md). Each is one
session. The new way grows beside the old one, which draws the picture until the
new one takes over:

- S4 to S7 lay the ground. After each, the engine runs and shows what it did
  before.
- **S9 cannot be seen.** It makes the draws in the new way, and tests compare
  them with those of today. No pass reads them yet.
- **S10 is the first picture from the GPU scene**, and the riskiest slice. The
  old way still draws the shadows, until S11 takes it away.
- **What it all brings can only be measured after S13**, when shapes, lights and
  shadows are all on it.

S14 comes last, since it needs both and the job of S3.

| Slice             | Result                                                         | Needs   | Size      | State | Proof                                                                |
| ----------------- | -------------------------------------------------------------- | ------- | --------- | ----- | -------------------------------------------------------------------- |
| S1                | Thousands of indices come and go in a frame for nearly nothing | -       | 1 session | Done  | [Tests](#s1-the-index-pool)                                          |
| S2                | One pass lights all opaque surfaces from clusters              | -       | 1 session | Done  | [Tests and times](#s2-lighting-from-clusters)                        |
| S3                | 144 lights with moving shadows run, all in one job             | -       | 1 session | Done  | [Tests and times](#s3-shadow-maps-in-one-job)                        |
| S4                | Each texture is on the GPU once, with one owner                | S1      | 1 session | Done  | [Tests and memory](#s4-textures)                                     |
| S5                | So is each material and each mesh                              | S4      | 1 session | Done  | [Tests](#s5-materials-and-meshes)                                    |
| S6                | Only the materials that changed are sent, in one batch         | S5      | 1 session | Done  | [Tests and memory](#s6-only-what-changed-is-written)                 |
| S7                | Only the places that changed are sent                          | S6      | 1 session | Done  | [Tests and rows](#s7-places)                                         |
| S8                | One loop chooses the LODs of all shapes                        | S7      | 1 session | Done  | [Tests, times and pictures](#s8-lods)                                |
| S9                | Draws are made once for the scene, and are those of today      | S8      | 1 session | Done  | [Tests and draws](#s9-draws)                                         |
| S10               | All passes of a view draw from the GPU scene                   | S9      | 1 session | Done  | [Tests and pictures](#s10-the-passes-of-a-view)                      |
| S11               | So do shadows, and the old way is gone                         | S3,S10  | 1 session | Done  | [Tests, times and pictures](#s11-shadows-and-the-end-of-the-old-way) |
| S12               | Lights are made once, and only those that changed are sent     | S2,S7   | 1 session | Done  | [Tests](#s12-lights)                                                 |
| S13               | Nobody searches for outdated shadows                           | S11,S12 | 1 session | Done  | [Tests, times and pictures](#s13-which-shadows-are-outdated)         |
| S14               | What stands still is not drawn into shadow maps again          | S13     | 1 session | Done  | [Tests and times](#s14-still-and-moving-casters)                     |
| Full verification | Once, for the whole feature                                    | S14     | -         | Done  | [Tests](#full-verification)                                          |

**Where each part of the two documents of the GPU scene is built:**

| Part of the design                                                                                                                                                                                                                                     | Slices                                                   |
| ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | -------------------------------------------------------- |
| [Textures, materials and meshes](../design/vortex/gpu-scene/README.md#textures-materials-and-meshes), and [who counts](../design/vortex/gpu-scene/handling-changes.md#in-the-renderer) in the renderer                                                 | S4, S5                                                   |
| [Persistent buffer](../design/vortex/gpu-scene/README.md#persistentstructuredbuffer) and [RowWritePass](../design/vortex/gpu-scene/handling-changes.md#rowwritepass)                                                                                   | S6, and S7 for places                                    |
| [Revisions](../design/vortex/gpu-scene/README.md#revisions), and [finding what changed](../design/vortex/gpu-scene/handling-changes.md#finding-what-changed)                                                                                           | S6 materials, S7 places, S9 looks and meshes, S12 lights |
| [ShapeRows](../design/vortex/gpu-scene/README.md#shaperows), [the last place](../design/vortex/gpu-scene/handling-changes.md#the-last-place), and the run of [scene preparation](../design/vortex/gpu-scene/README.md#scene-preparation) for the scene | S7                                                       |
| [When it fails](../design/vortex/gpu-scene/handling-changes.md#when-it-fails), [two views](../design/vortex/gpu-scene/README.md#a-frame-with-two-views) and [two scenes](../design/vortex/gpu-scene/README.md#a-frame-with-two-scenes) in a frame      | S7, then S9 for draws and S12 for lights                 |
| [Choosing the LODs](../design/vortex/gpu-scene/README.md#choosing-the-lods)                                                                                                                                                                            | S8                                                       |
| [DrawRows](../design/vortex/gpu-scene/README.md#drawrows), [DrawBins](../design/vortex/gpu-scene/README.md#drawbins), [ViewDraws](../design/vortex/gpu-scene/README.md#viewdraws), and the runs for the views                                          | S9 makes them, S10 and S11 read them                     |
| [ChangedShapes](../design/vortex/gpu-scene/handling-changes.md#telling-others)                                                                                                                                                                         | S7                                                       |
| [LightRows](../design/vortex/gpu-scene/README.md#lightrows)                                                                                                                                                                                            | S12                                                      |
| [What shadows do with it](../design/vortex/gpu-scene/README.md#what-shadows-do-with-it)                                                                                                                                                                | S13                                                      |

## Issues

| Issue                                                | What it says                                                 | Slice   | What the slice does                                                                             |
| ---------------------------------------------------- | ------------------------------------------------------------ | ------- | ----------------------------------------------------------------------------------------------- |
| [#152](https://github.com/abdes/DroidNet/issues/152) | An unlit opaque material is lit by direct light              | S2      | Closes it                                                                                       |
| [#65](https://github.com/abdes/DroidNet/issues/65)   | The view modes for light culling show nothing                | S2      | Does the part of light culling. The part of sky light stays                                     |
| [#156](https://github.com/abdes/DroidNet/issues/156) | Nearly equal materials share one set of values               | S5      | Closes it                                                                                       |
| [#262](https://github.com/abdes/DroidNet/issues/262) | Two procedural shapes of the same kind are not drawn         | S5      | Closes it                                                                                       |
| [#131](https://github.com/abdes/DroidNet/issues/131) | Meshes over 10 million vertices are refused without a reason | S5      | Closes it                                                                                       |
| [#58](https://github.com/abdes/DroidNet/issues/58)   | Camera-relative rendering                                    | S7, S12 | Prepares it: the places of shapes and lights are of the scene, and the GPU subtracts the camera |

Two items of the [roadmap](../ROADMAP.md#open-items-of-vortex) are settled too:
one-pass point shadows with S3, and VX-ATLAS-01 with S6, since the atlas goes.
So is VX-CULL-01 with S10, since the GPU alone decides what a view sees. So is
VX-VIEW-01 with S11, since views share the draws of the scene.

## S1: the index pool

**What changes.** `IndexPool.h` in `Oxygen.Nexus`, as in its
[design](../src/Oxygen/Nexus/Docs/index-pool.md). Materials and meshes use it
with `Release`, and textures with `ReleaseNow`.

**What goes.** `FrameDrivenIndexReuse`, `FrameDrivenSlotReuse` and their tests,
and the free lists of the three owners, with the code that puts an index back.
Both documents of Nexus say how it is now.

**Done when:**

- P1 to P10 of the pool pass, in `Oxygen.Nexus.Reuse.Tests` and
  `Oxygen.Nexus.AllocationFailure.Tests`.
- The tests of the three owners pass (P11).

**Proof.** 191 tests in Debug: `Oxygen.Nexus.Reuse.Tests` 67 and
`Oxygen.Nexus.AllocationFailure.Tests` 5, with the 16 seeds of
`DoesWhatTheModelDoes`, and those of materials 37, meshes 37 and textures 45.
`Oxygen.Nexus.IndexPool.Benchmarks` in Release: 3 ns for each of 30,000 indices
in one call, and 23 ns one by one (P12).

## S2: lighting from clusters

**What changes.** As in
[its design](../design/vortex/gpu-scene/lighting-from-clusters.md).
`SpatialLightGrid.hlsl` gets `LightBoundsCS` and `LightBlocksCS`, with 64
slices. `DeferredLighting.hlsl` lights all opaque surfaces in one dispatch.
`LocalLights.hlsli` has the loop that opaque and transparent surfaces share.

The build before this slice, which has the volumes, is kept and measured first.
So the new way takes their place at once, and both are measured on the same
machine without a switch in the engine. If clusters are not faster, the slice is
not committed.

An unlit surface gets its base colour and emission in the base pass, and the new
pass leaves it out ([#152](https://github.com/abdes/DroidNet/issues/152)). The
view modes for light culling show how many lights a cell has, its slice and its
index ([#65](https://github.com/abdes/DroidNet/issues/65)).

**What goes.** The three shaders of volumes, `DeferredLightProxyGeometry`,
`DeferredLightPacketBuilder`, `DeferredLightConstants`, and the buffers of
counts and sums.

**Done when:**

- LC-P1 to LC-P9 pass.
- An unlit surface looks the same with and without light, in a test that failed
  before.
- Clusters are faster than volumes in the many-light recipes with 256 lights and
  more, New Sponza and Instancing (LC-P10), and the numbers are in the
  [results](../src/Oxygen/Vortex/Benchmarks/results.md).
- The maintainer has seen New Sponza and Instancing.

**Proof.** In Release: `Oxygen.Vortex.LightingImageReference.Tests` 60, with the
16 random views of `CellsHaveTheLightsOfATestOfEachPair` and 70,000 lights;
`Oxygen.Vortex.LightingGpuAbi.Tests` 99; the 84 tests of lights and materials of
`Oxygen.Vortex.Exposure.Tests`; and 11 programs without a GPU. The picture is
the same, bit for bit, as when each pixel goes over all lights. The
[times](../src/Oxygen/Vortex/Benchmarks/results.md#lighting-from-clusters) are
those of LC-P10, with New Sponza from 71 to between 70 and 80 frames per second.

## S3: shadow maps in one job

**What changes.** `ShadowSidesPass`, which draws all sides that it is given, as
in [its design](../design/vortex/gpu-scene/shadow-maps.md#drawing-them-all). In
this slice, an outdated map has all its sides drawn, with all casters.
`ShadowService` gives all maps of a scene to one command list. A change of the
resolution
[waits in line](../design/vortex/gpu-scene/shadow-maps.md#what-can-wait).
Showcase gets a scene with 144 lights and a moving box beside each.

**What goes.** The way of a local map through `ShadowDepthPass`, with its
pyramid and its command list for each light.

**Done when:**

- SM-P5, SM-P7, SM-P8, SM-P10 and SM-P11 pass, and the reference pictures of
  point and spot shadows are those of today (SM-P12).
- The new scene runs, with the GPU time of all maps below 3 ms. Before, the
  program ended.

**Proof.** In Release: `MapsInUseAreAsIfDrawnAnew` compares the map of each
light with the same map drawn from nothing in small rounds, in the first
picture, after a light moved, after a lost job, and while resolutions wait
(SM-P5, SM-P7, SM-P8, SM-P10, SM-P11). `Oxygen.Vortex.ShadowService.Tests` 55,
with 144 lights that need the commands of 8, and 100 lights that get their
resolution with 12 sides in a frame. The other 60 tests of
`Oxygen.Vortex.LightingImageReference.Tests` pass, with the reference pictures
of shadows (SM-P12). The
[times](../src/Oxygen/Vortex/Benchmarks/results.md#shadow-maps-of-local-lights-in-one-job):
0.78 ms for the 144 lights of `LampQuay`, and 1.32 ms for 144 in the city.

## S4: textures

**What changes.** `TextureResidency` in Renderer Core, once, as in
[the design](../design/vortex/gpu-scene/README.md#textures-materials-and-meshes),
with `ResidentTextures` as its data. It counts a revision with a type of its
own. Materials, post processing and the sky ask it, and hold what they use. A
material shows no
[wrong value](../design/vortex/gpu-scene/README.md#what-a-material-shows-until-its-texture-is-there)
while a texture is on its way.

**What goes.** `TextureBinder`, three times.

**Done when:**

- P23 and the tests of `TextureBinder` pass, under the new name.
- A texture that a material, the metering mask and the sky use is sent once.

**Also corrected.** `MaterialBinder` held each material that it had drawn. The
asset loader evicts nothing that is held, so neither a material nor its textures
ever left the GPU. Now it keeps only the key of the asset.

**Proof.** In Release: `OneTextureForAllWhoAsk` and
`HeldTextureStaysUntilTheLastLetsGo` (P23), with the 44 other tests of
`Oxygen.Vortex.TextureResidency.Tests`. `TableDoesNotKeepTheAsset` and
`ComingTextureNeverGivesAWrongValue`, with the 39 other tests of
`Oxygen.Vortex.MaterialBinder.Tests`. The 311 tests of
`Oxygen.Vortex.Exposure.Tests`, with the metering mask and the sky on the GPU.
In RenderScene, one image that two materials and the mask use, and one that a
material, the sky and its light use, are sent once each. New Sponza has its 72
textures on the GPU with 3.0 GB. When another scene is open and the cache is
trimmed, they leave, and 0.7 GB stay. After ten more rounds it is 0.9 GB, the
same since the fourth. Sponza then looks as before.

## S5: materials and meshes

**What changes.** `MaterialResidency` and `GeometryResidency` beside it, with
their data and their revisions. Three faults go with the old classes: a material
is known by its exact values
([#156](https://github.com/abdes/DroidNet/issues/156)), each shape that a script
makes has a key of its own
([#262](https://github.com/abdes/DroidNet/issues/262)), and a mesh is refused
only for a limit that has a reason
([#131](https://github.com/abdes/DroidNet/issues/131)).

**What goes.** `MaterialBinder` and `GeometryUploader`.

**Done when:**

- HC-P9 and the tests of both classes pass, under the new names.
- The failing test of each of the three faults passes. For the large mesh, it is
  one with more than 10 million vertices on the GPU, in Release.

**Also corrected.** The renderer kept the shapes and materials of its last
picture as long as no view was drawn, so the asset loader could not evict them.
Now it lets them go at the start of each frame.

**Proof.** In Release: `ArrivingTextureChangesItsMaterialsOnly` (HC-P9), with
the 23 other tests of `Oxygen.Vortex.MaterialResidency.Tests` and the 19 of
`Oxygen.Vortex.GeometryResidency.Tests`. Of the three faults:
`NearlyEqualMaterialsHaveTheirOwnRows`, `EachThingThatIsMadeHasItsOwnKey`, and
`MeshOfTenMillionVerticesIsDrawn` on the GPU, with 30 million indices. The 61
tests of `Oxygen.Vortex.LightingImageReference.Tests` and the 312 of
`Oxygen.Vortex.Exposure.Tests`, with their reference pictures. In RenderScene,
New Sponza was opened, left and trimmed twice. All its 115 meshes and 28
materials left the GPU each time, and memory went from 3.0 GB to 0.9 GB. Opened
again, its picture is complete.

## S6: only what changed is written

**What changes.** `PersistentStructuredBuffer`, and
[`RowWritePass`](../design/vortex/gpu-scene/handling-changes.md#rowwritepass)
with `WriteRows`. Materials use both. When a write fails, it is tried again in
the next frame.

The three residencies also tell what they have, with `ResidencyStats` and the
console command `vtx.residency.stats`.

**What goes.** `AtlasBuffer`, and the lists of what is dirty.

**Done when:**

- P13, P19 and HC-P5 pass.
- A frame in which no material changes opens no command list for them.

**Proof.** In Release, on the GPU: `OnlyTheRowsOfABatchChange` (P13, HC-P5),
`FailedWriteThatHadToGrowChangesNothing` (HC-P5) and
`ViewWaitsForMaterialsThatCannotBeSent` (P19). On the CPU: the 7 tests of
`Oxygen.Vortex.RowWritePass.Tests` and the 26 of
`Oxygen.Vortex.MaterialResidency.Tests`, with `EachMaterialIsSentOnce` for the
frame without a change. In RenderScene, New Sponza and the Bistro were opened,
left and trimmed twice. The 142 materials, 1,411 meshes and 268 textures left
the GPU each time, and both rounds sent the same number of bytes. While Sponza
stood still, nothing was sent.

## S7: places

**What changes.** The rest of
[Handling changes](../design/vortex/gpu-scene/handling-changes.md), for the
places of shapes. Scene preparation gets its run for the scene:
`ExtractionPreFilter` compares revisions, `PreparedShapes` keeps from what a row
was made, and `TransformResolveStage` writes `ShapeRows` and `ChangedShapes`.
`RowWritePass` gets `WritePlaces`. A failure, the same scene twice in a frame,
several scenes, and the end of a scene are part of it.

Draws are still made for each view, and point to these rows. All shaders that
need a place, the last one or the normals read them.

**What goes.** `TransformUploader`, `TransformHandle` with its generation, and
`RigidTransformHistoryCache`.

**Done when:**

- P2, P3, P10, P20, HC-P1 to HC-P4 and HC-P6 pass, and P21 for shapes.
- When one crate of 4,000 moves, one row is sent. Motion in the picture is that
  of before.

**Proof.** In Release, on the CPU: the tests of `PreparedSceneTest` and
`ShapeRowsTest` in `Oxygen.Vortex.ScenePrep.Tests`.
`OnlyWhatMovedIsSentInOneBatch` has the 4,000 crates (P2, HC-P2),
`RowsAreRightAfterRandomEdits` and `NoIndexStandsForTwoShapes` have 16 seeds
each (P21), and `ShapeRows_test.cpp` has the mistakes that must not compile
(P20). That the rows of a scene go when it ends is in
`NoViewMaintenanceReclaimsGeometryOncePerFrameWithoutSubmission` (P10). On the
GPU: `ShapeRowsKeepTheirLastPlace` (P3, HC-P3). In RenderScene, New Sponza sent
its 115 rows once and the Bistro its 1,296, and both sent nothing while they
stood still. In the physics scene, only the shapes that moved were sent. Motion
was not judged in a picture.

`ShapeAddedAfterTheUpdateWaitsForTheNextFrame`,
`UnsentShapeThatMovesAfterTheUpdateIsSent` and `ShapeWithoutARowWaits` have what
is changed between the update of a scene and its picture.

## S8: LODs

**What changes.** `LodInputs`, and
[one loop](../design/vortex/gpu-scene/README.md#choosing-the-lods) that writes
`ShownLods`. The pipeline of today takes the LOD of a shape from there.

When the mesh of a new LOD is not on the GPU yet, the view goes on with the last
one.

**What goes.** The choice in `MeshResolver`, one shape after the other,
`ViewSceneState`, and the functions of the policies that chose a LOD.
`MakeLodBorders` takes their place in the scene.

**Done when:** P25 passes, and `ModelLods` of the Showcase changes its LODs
where it did before.

**Proof.** In Release, on the CPU: `EachShapeShowsWhatItsPolicySays` and
`ShapeAtABorderStaysAtItsLod` in `ShownLodsTest` (P25), `LodBordersTest` in the
scene, and `MeshResolverTest` for a mesh that comes late. `PreparedSceneTest`
has two views of one scene, and a shape that moves, grows or gets another
policy.

In RenderScene, `ModelLods` was paused, and its field of view went from 15 to
130 degrees and back in 36 steps, before and after. At each step, all models
that stand still look the same, and the two that ride show the same LODs.

`Oxygen.Vortex.ScenePrep.Benchmarks` measured 7.7 µs for 4,000 shapes and 206 µs
for 100,000. No shader changed, so no GPU tests were run.

## S9: draws

**What changes.** The runs of
[scene preparation](../design/vortex/gpu-scene/README.md#scene-preparation) for
the views make only what is missing. `DrawMetadataEmitter` writes `DrawRows` and
`DrawBins`, once for all views, and `DrawMetadataSortAndPartitionFinalizer`
writes `ViewDraws`. They are on the GPU, and nobody reads them there yet. The
draws of today are made beside them.

The stages get their names from the design in S11, when those of today go.

**What goes.** The `UploadCoordinator` of the graphics queue: lists are sent as
rows are.

**Done when:**

- P1, P4, P6 to P8, P12, P16, P17, P22, P24 and HC-P8 pass, for shapes.
- After random edits of a scene, the new draws are those of today, one by one. A
  test compares them, and goes with the old way in S11.

**Proof.** In Release, on the CPU, in `Oxygen.Vortex.SceneDraws.Tests`:
`DrawsAreThoseOfToday` edits a scene at random with 16 seeds, for two views,
with submissions that fail (P8, P12, P17). After each picture it compares the
draws with those of today, field by field, and the bins and lists on the GPU
with those on the CPU. The other tests have one case each: a camera that moves
(P1), hidden and painted shapes (P4), another shape on the same node (P6), late
meshes and textures with holes (P7, P24), mirror images (P16), LODs that nobody
shows (P22), and two views (HC-P8). `BinsHaveNoGapsAfterRandomEdits` is in
`Oxygen.Vortex.ScenePrep.Tests`.

In RenderScene, New Sponza sent its 1,220 draws once and the Bistro its 2,015,
and both sent nothing while they stood still. A model that turned sent its place
and no draw. `vtx.residency.stats` tells the numbers. Of the GPU tests, only
`ResidencyStatsTellWhatAPictureUses` was run. That the GPU has the same bins
(P17) is shown with a stand-in for it. S10 shows it in the picture.

## S10: the passes of a view

**What changes.** `PreparedSceneFrame` points to the rows and the bins.
Occlusion, depth, base pass, translucency, outline and picking read them.
Shaders get their draw from `ResolveDrawIndex`. The culling shader leaves out
what is at another LOD. For it, `ShownLods` goes to the GPU too.

Until S11, shadows still draw the old way. So the culling shader and the lists
for the GPU take both kinds of draws.

**What goes.** `DepthPrepassMeshProcessor`, `BasePassMeshProcessor`,
`TranslucencyMeshProcessor` and `AcceptedDrawView`.

**Done when:**

- P18 and P26 pass, and the reference pictures are those of today.

**Proof.** In Release. On the CPU, `EachPassDrawsEachPipelineOnceAndHolesLast`
in `Oxygen.Vortex.SceneRendererDeferredCore.Tests` counts the commands of depth
and base pass for 800 draws with all 8 pipelines (P26). On the GPU,
`DrawWithTheIndexOfAHiddenOneIsDrawnAtOnce` in `Oxygen.Vortex.Occlusion.Tests`
(P18), and with it the other tests of culling and lists there. `EditorAids` in
`Oxygen.Vortex.Exposure.Tests` picks and outlines nodes, which had no test.

21 scenes were drawn in RenderScene before and after, New Sponza and the Bistro
among them. The 15 that stand still are the same to one step of 255 in each
pixel. In the other 6, only what moves differs.

Shadows still make the draws of today for each view, so the time of a frame says
little before S11.

## S11: shadows, and the end of the old way

**What changes.** The shadow maps of the sun, `ShadowSidesPass` and the pass for
contact shadows read the bins.

When the culling of a view fails, `ListCompaction.hlsl` leaves out the other
LODs itself. Since S10 it keeps all draws then, so a shape is drawn at several
LODs at once.

`RuntimeMotionProducerModule` in `SceneSync` publishes only the parts whose
material was given a motion. Today it goes over all nodes, LODs and parts of the
scene in each frame, also when nothing moves, while the renderer skips all parts
without a motion. The snapshot is still taken in `kPublishViews`, as the
[design of motion](../design/vortex/runtime-motion-producers.md) says.

**What goes.** In `RuntimeMotionProducerModule`, the walk over the scene and
`skinned_pose_states`, which nobody reads. Skinned motion comes with
[VX-MOTION-01](../ROADMAP.md#vx-motion-01). In the renderer, the draws for each
view, `ScenePrepState`, `RenderItemProto` where only the old way used it, the
merging of equal parts, `render_items`, and `HistorySlotAllocator`, which the
shadow maps of the sun need until then.

**Done when:**

- P26 passes for shadows, and their reference pictures are those of today.
- The CPU needs less than 1 ms for the first view of 4,000 shapes when nothing
  changes (P15). Today, it is 7 ms.
- A test in `RuntimeMotionProducerModule_test.cpp` shows that a snapshot has
  only the parts that were given a motion, and none in a scene without any.
  `WorldPositionOffsetMovesShadow` still passes.
- A test in `IndirectLists_test.cpp` shows that a list made without visibility
  has only the LODs that the view shows.

**Proof.** In Release. On the CPU,
`EachShadowPassDrawsEachPipelineOnceAndHolesLast` in
`Oxygen.Vortex.ShadowService.Tests` (P26), and the tests of
`Oxygen.SceneSync.RuntimeMotionProducerModule.Tests` for the motion. After each
edit of a scene, `Oxygen.Vortex.SceneDraws.Tests` compares the casters of each
view with the draws of the scene. On the GPU,
`ListWithoutCullingHasOnlyWhatCounts` in `Oxygen.Vortex.Occlusion.Tests`, with
the other tests of culling and lists there, and 16 cases with shadows in
`Oxygen.Vortex.LightingImageReference.Tests`, `WorldPositionOffsetMovesShadow`
among them. The cases about sharing and budgets of shadow maps were not run.

`Oxygen.Vortex.ScenePrep.Benchmarks`
[measured](../src/Oxygen/Vortex/Benchmarks/results.md#scene-preparation) 9 µs
for a view of 4,000 shapes when nothing changes (P15). This is without a driver,
and without the lights of S12. When all of them move, it takes 1.1 ms. Half of
it are the hashes of the casters, which go in S13.

The 21 scenes of S10 were drawn in RenderScene again. The 15 that stand still
are the same as before, with the shadows of the sun and of lights.

## S12: lights

**What changes.** `LightRows` and the list of active lights, in the lighting
service. Clusters, opaque and transparent surfaces read them.

**What goes.** The records of local lights in `FrameLightSelection`, and
`ForwardLightPublisher` for them. Also the search for the first view that needs
lights: they are prepared with the scene, before any view is drawn.
`PointShadowSetup` and `SpotShadowSetup` become `LocalShadowProjection`.

**Done when:**

- P5, P11 and P14 pass, and P4, P10, P12 and P21 for lights too.
- With 1,000 lights of which one changes, one row is sent.

**Proof.** In Release: 915 tests of the 50 CPU programs, with 51 of the new
`Oxygen.Vortex.SceneLocalLights.Tests`: each property of both kinds of light
(P4), on and off, alone and with the parent (P5), two scenes in turns (P10), 16
seeds of random edits against lights made anew (P12), and that no row stands for
two lights (P21). `LocalLightWhosePlaceIsNoNumberRefusesOnlyViewsWithLighting`
shows P11. `LightsAreReadyWhenTheFirstViewIsDrawn` shows the order of a frame.
`OneOfAThousandLocalLightsIsSentAlone` counts one row, and no command list when
nothing changes.

On the GPU: the 99 tests of `Oxygen.Vortex.LightingGpuAbi.Tests`; of
`Oxygen.Vortex.LightingImageReference.Tests`, the 36 cases about the light grid,
the images of lights (P14) and their shadow maps; and 16 of
`Oxygen.Vortex.Exposure.Tests`, with several views and offscreen. The other
cases of these two were not run. The
[times](../src/Oxygen/Vortex/Benchmarks/results.md#point-and-spot-lights) for
1,000 lights are 0.1 µs when nothing changes, and 9.5 µs when one moves, without
a driver.

## S13: which shadows are outdated

**What changes.** `ShadowService` keeps the shadow maps of a scene in
`SceneLocalShadows`, and finds once for all views
[which of them are outdated](../design/vortex/gpu-scene/README.md#what-shadows-do-with-it),
with `ChangedShapes` and `LightReach`. What a view remembers of a light is at
the index of the light. `CascadeShadowPass` has only directional lights.

- **The records of shadow maps** are at the index of their light too, and are
  sent only when they change, as the references are. Before, both were sent in
  each frame, which was 448 bytes for each point light.
- **`ChangedShapes`** says where a shadow was and is, and counts its changes. So
  `ShadowService` sees when it has missed one.
- **Whatever moves the vertices of a shape** puts it into `ChangedShapes`. The
  offset of a material is the first to do so. Before, the shadow of such a shape
  stood still beside a light.
- **The shadow maps of a scene that is not drawn stay**, and go first when the
  memory for shadows runs out.

**What goes.** `ShadowCasterDependencies` with its hashes, `LocalShadowRequest`,
the hash sets of lights, `FindShadowCasters`, and the list of changed lights,
which nobody needs: the shadow of a light is compared with the light that it was
made from.

**Done when:**

- P9, P27 and HC-P7 pass, and P10 and P12 for shadows.
- When nothing changes, no shadow reference and no record is sent, and no light
  is looked up by its node. A unit test counts what is sent.
- The maintainer has seen the city, also with all 8 pipelines mixed, New Sponza,
  and several views of one scene.
- The harbour of the design is measured as a whole, against its
  [limits](../design/vortex/gpu-scene/README.md#limits).

**Proof.** The maintainer has seen the city with all 8 pipelines mixed and New
Sponza, and both are right. Several views of one scene are shown by the scenario
`local-shadows` of [MultiView](../Examples/MultiView/README.md), and not by the
editor, which draws with the same renderer. In Release: 926 tests of the 51 CPU
programs, with 19 of the new `Oxygen.Vortex.SceneLocalShadows.Tests`. When
nothing near a light changes, its map is not drawn, and else once for all views
(P9). The grid finds the lights that a test of each pair finds (P27). A change
that was missed, and a map that could not be drawn, have it drawn later (HC-P7).
`MapsStayWhileTheirSceneIsNotDrawn` shows P10. After random edits, each map
shows the things as they are, with 16 seeds (P12).
`OnlyWhatChangedOfOneLightIsSent` counts what is sent.

On the GPU: `MapsInUseAreAsIfDrawnAnew` compares the maps in use with maps that
are drawn anew. It ran with 13 other cases about shadows in
`Oxygen.Vortex.LightingImageReference.Tests`, and with three about shadow
records and memory in `Oxygen.Vortex.LightingGpuAbi.Tests`. The other cases of
these two were not run.

To find the outdated maps of 144 lights
[takes](../src/Oxygen/Vortex/Benchmarks/results.md#shadow-maps-of-local-lights)
2.1 µs when nothing changes, and 162 µs when 4,000 shapes move. With the hashes,
the latter took 540 µs.

The harbour
[in the player](../src/Oxygen/Vortex/Benchmarks/results.md#the-harbour-in-the-player)
meets the target of less than 1 ms for the first view (P15). Its shapes take 21
µs when nothing moves, 120 µs when one crate moves with its light, and 0.6 ms
when everything moves. With lights and shadows, the last is 0.99 ms. The
prototype took 0.2 ms for shapes that all move, but did less.

The player has one view. What a further view costs is known from
[the benchmark](../src/Oxygen/Vortex/Benchmarks/results.md#scene-preparation)
only: 9 µs when nothing changes.

## S14: still and moving casters

**What changes.** A
[second map](../design/vortex/gpu-scene/shadow-maps.md#when-a-light-has-two-maps)
for lights with moving casters, copies, and only the sides that changed. A shape
whose vertices something moves is a moving caster, also when its place never
changes. A caster at another LOD waits in the line of S3. The memory for
lighting, the largest map, the sides for a better resolution in a frame, and the
still maps can be set in the console.

**What goes.** The map as what gets outdated.

**Done when:**

- SM-P1 to SM-P4, SM-P6 and SM-P9 pass.
- The scene of S3 needs less than 1.5 ms on the GPU for all maps, and less than
  0.5 ms on the CPU.

**Proof.** In Release. `Oxygen.Vortex.SceneLocalShadows.Tests` 32, by counting:
nothing is drawn when only the camera moves (SM-P1), only the sides that a crate
touches are copied (SM-P2), and a door has the still map drawn once (SM-P6).
`MapsAreAsIfDrawnAnewAfterAnyEdits` compares the maps on the GPU with maps that
are drawn anew, bit for bit, after each of 960 frames with about 2,400 random
changes and 16 seeds (SM-P3). `MapsAreTheSameWithoutRoomForStillMaps` does the
same when there is no memory for still maps (SM-P9). 24 cases about shadows of
`Oxygen.Vortex.LightingImageReference.Tests` pass, with these two. The other
cases of this program were not run.

The scene of S3
[needs](../src/Oxygen/Vortex/Benchmarks/results.md#still-maps-of-local-lights)
0.22 ms on the GPU, and 0.46 to 0.51 ms on the CPU in the median frame. So the
CPU is at its target, and not safely below it (SM-P4).

## Full verification

`master` had nothing that the branch lacked. In Release, all test programs of
the engine pass:

- **339 without a GPU.** One had to be corrected: it took a parcel that lies on
  a post for a part of the post.
- **16 on the GPU**, one after the other. The five of the renderer have 509
  cases, and with them all reference pictures of lighting and shadows.

The hooks pass for all files of the branch. `oxytidy` ran for each slice on the
files that it changed. The times are those of the slices, and were not measured
again.

## Only for this work

- **No slice is committed by itself.** First its tests run, `oxytidy` is clean,
  and the maintainer has reviewed the code and says so.
- **Up to S6, a small fault does not stop the work by itself.** The renderer is
  the one of today, only faster. What is off is shown to the maintainer, who
  decides whether it is corrected first.
- **From S7 to S13, unit tests are the proof.** The picture is not judged before
  S13 is done.
- **The designs are accepted, and not reviewed.** Their dates stay as they are
  until the maintainer changes them. When the code shows that a design is wrong,
  the design is corrected in the same slice, and the maintainer is told.
- **Measured** is always a Release build in the player, in 2560 × 1440, before
  and after on the same machine. The numbers go into the proof of the slice.
