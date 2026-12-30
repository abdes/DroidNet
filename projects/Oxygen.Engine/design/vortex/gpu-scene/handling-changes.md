# Handling changes

- **Purpose:** How the renderer finds out what changed in a scene, and how only
  that is written to the GPU.
- **Status:** Built. The [plan](../../../plan/VX-SCENE-01-gpu-scene.md) has the
  proof.
- **Reviewed:** Not yet

[The problem](#the-problem) · [The idea](#the-idea) ·
[Who knows what](#who-knows-what) · [Who counts](#who-counts) ·
[Finding what changed](#finding-what-changed) ·
[Writing it to the GPU](#writing-it-to-the-gpu) ·
[Telling others](#telling-others) · [Walk through](#walk-through) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact)

This is a part of [the GPU scene](README.md). It follows a change from the scene
to the rows on the GPU. The stages, the rows and the lists are those of
[scene preparation](README.md#scene-preparation) and of the lighting service.

## The problem

In the harbour, a crane lifts one crate. The other 3,999 shapes stand still.
Their rows are on the GPU since they were made, some of them for hours. In each
frame, the renderer has to find the one crate.

Two ways to do this come to mind first, and both end badly:

- **Remember all changes.** To know how things are now, they have to be gone
  through from the first one on. The longer the game runs, the longer it takes.
- **Remember all results**, and compare them with new ones. Then what is on the
  GPU is on the CPU once more: each row, and each mesh and texture as well.

## The idea

**For each row, only remember from which revisions it was made.**

Each change gives a thing a new [revision](README.md#revisions). When a shape
has another revision than the one its row was made from, the row is out of date:

| The crate | Revision now | Its row was made from | So the row is |
| --------- | ------------ | --------------------- | ------------- |
| Look      | 75           | 75                    | Right         |
| Place     | 812          | 640                   | Out of date   |

What follows from it:

- **What changed is worked out, used and forgotten.** Nobody keeps it, and
  nobody has to go through what changed before.
- **The rows are only on the GPU.** To compare revisions, nobody needs the rows.
- **It does not matter how long ago it was.** A scene that comes back after an
  hour is compared in the same way (S12).

```mermaid
flowchart LR
  scene[("Scene<br/>revisions now")] --> compare["Compare"]
  record[("PreparedShapes<br/>made from")] --> compare
  compare -->|what differs| make["Make<br/>these rows"]
  make --> pass["RowWritePass"]
  pass --> rows[("Rows<br/>on the GPU")]
```

A revision counts changes. It is not a time: it goes on while the game is
paused, and can go up several times in one frame.

## Who knows what

| What                                  | Where it is                           | Who writes it                            |
| ------------------------------------- | ------------------------------------- | ---------------------------------------- |
| The revisions of a shape or a light   | With the shape or the light           | The scene                                |
| The revisions of a mesh or a material | `ResidentMeshes`, `ResidentMaterials` | `GeometryResidency`, `MaterialResidency` |
| From which revisions a row was made   | `PreparedShapes`, `PreparedLights`    | Scene preparation, the lighting service  |
| The row                               | On the GPU                            | The writer of this kind of row           |
| What passes read of a row on the CPU  | The CPU part of the row               | The same writer                          |

The CPU part of a row has only what somebody reads there:

| Row         | On the CPU                                                                                                 | Read there by                                                          |
| ----------- | ---------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------- |
| `ShapeRows` | Its node, its sphere, whether it has a motion, and the frames in which it last moved and last started anew | Picking, outline, the choice of LODs, shadows, `TransformResolveStage` |
| `DrawRows`  | Its shape, LOD and pipeline, and its place in [its bin](README.md#drawbins)                                | `DrawBins`                                                             |
| `LightRows` | The light as it was authored, at its place                                                                 | `ShadowService`                                                        |

Of a mesh or a texture, the renderer keeps the handle and the revision. How long
its content stays in memory is decided by
[the asset loader](../../../src/Oxygen/Content/Docs/eviction-and-residency.md).

## Who counts

A counter belongs to the one who makes the change, and nobody else can reach it.
Whoever wants to know whether something changed only reads the number on the
thing.

| Counter         | Belongs to            | Is on                                |
| --------------- | --------------------- | ------------------------------------ |
| `LookRevision`  | Each `Scene`, its own | Each shape                           |
| `PlaceRevision` | Each `Scene`, its own | Each shape                           |
| `StartRevision` | Each `Scene`, its own | Each shape                           |
| `LightRevision` | Each `Scene`, its own | Each light                           |
| Of meshes       | `GeometryResidency`   | Each mesh in `ResidentMeshes`        |
| Of materials    | `MaterialResidency`   | Each material in `ResidentMaterials` |
| Of textures     | `TextureResidency`    | Each texture in `ResidentTextures`   |

### In the scene

The scene notes each change, and counts in its update, when it knows what came
of all of them, also for the nodes below.
[Scene changes](../../runtime/scene-changes.md) has what can change, and
[when a shape or a light](../../runtime/scene-changes.md#update) gets its next
number.

For the renderer, three things follow from it:

- **When it reads them, they are complete.** The update is over before the first
  view is prepared. What somebody changes after it, as in `kPostParallel`, gets
  its number in the next update. A shape that is added then has no row yet, and
  is drawn in the next frame.
- **Only what is different has another number.** A crate that was set to the
  place where it stands already is not sent again.
- **There is one more number for all looks, for all effects, for all places, for
  all that start anew, and for all lights of each kind.** When it is the one of
  the last time, nothing of this kind has to be compared.

### In the renderer

An asset never changes: when it is edited or loaded again, it is another object.
What changes is what is on the GPU for it. Only the residency changes this, so
it counts for itself, with a counter that nobody else sees:

| Residency           | Takes the next number when                                                                                        |
| ------------------- | ----------------------------------------------------------------------------------------------------------------- |
| `GeometryResidency` | A mesh has arrived or cannot be drawn, another mesh takes its place, or it is evicted                             |
| `TextureResidency`  | The index that shaders use for a texture becomes another one: it has arrived, could not be loaded, or was evicted |
| `MaterialResidency` | A material is new or evicted, or the index of one of its textures became another one                              |

What the asset loader reports, it reports to a callback that the residency has
given it. This only puts it into a queue. The residency goes through the queue
at the start of the frame, on the main thread, and counts there. The order is
textures, then materials and meshes, because materials read the numbers of the
textures.

### Who depends on whom

```mermaid
flowchart LR
  prep["Scene preparation"] -->|reads| scene["Oxygen.Scene<br/>counts look,<br/>place, light"]
  light["LightingService"] -->|reads| scene
  prep -->|reads| mat["MaterialResidency"]
  prep -->|reads| geo["GeometryResidency"]
  mat -->|reads| tex["TextureResidency"]
  geo -->|callback| loader["Asset loader"]
  mat -->|callback| loader
  tex -->|callback| loader
```

All arrows go one way. The scene does not know the renderer, the asset loader
does not know the residencies, and the textures do not know the materials.

## Finding what changed

The stages compare in the order in which scene preparation runs. Each compares
only what it writes, or decides about:

| What changed                                                          | Who finds it            | What is written                                                                                         |
| --------------------------------------------------------------------- | ----------------------- | ------------------------------------------------------------------------------------------------------- |
| The place of a shape                                                  | `TransformResolveStage` | Its row in `ShapeRows`                                                                                  |
| It was teleported                                                     | `TransformResolveStage` | Its row in `ShapeRows`, [without a motion](#the-last-place)                                             |
| It stopped, and nothing about it is new                               | `TransformResolveStage` | Its row in `ShapeRows`: [the last place](#the-last-place)                                               |
| Its place, so that it became its mirror image                         | `EmitPerVisibleSubmesh` | The rows of its draws, which go to [another bin](README.md#drawbins), since they need another pipeline  |
| Its look                                                              | `EmitPerVisibleSubmesh` | The rows of its draws, [at the indices that they have](README.md#drawrows). New rows only for new parts |
| An [effect](../object-effects/README.md) that lies over its materials | `UpdateEffects`         | The record of the effect. When it is the first or the last one, or begins to dissolve: as for its look  |
| A view shows another LOD                                              | `EmitPerVisibleSubmesh` | Rows in `DrawRows`, when this LOD has none                                                              |
| Its mesh, or the kind of a material                                   | `EmitPerVisibleSubmesh` | The same                                                                                                |
| The values of a material                                              | `MaterialResidency`     | The material. No draw                                                                                   |
| The same, of a material with holes                                    | `EmitPerVisibleSubmesh` | No row. The shape goes into [`ChangedShapes`](#telling-others), since its outline is another one        |
| A light                                                               | `LightResolveStage`     | Its row in `LightRows`, and its entry in the list of active ones when it was switched                   |
| A shape or a light is gone                                            | Who writes its rows     | Nothing. Its rows are released                                                                          |

- **Looks, effects, places, starts, lights, meshes and materials** have one more
  revision each, for all of them together. Only when this one is new, the single
  ones are compared. Lights have one for each kind, and `LightRows` has point
  and spot lights. So in a scene that stands still, eight numbers are compared.
- **What stopped** has no new revision, so no comparison finds it. But it moved
  when the scene was last drawn, so it is in [`ChangedShapes`](#telling-others).
  The run for the scene goes over the shapes in there.
- **Two views in a frame.** A stage records what a row was made from as soon as
  it has put the row into a batch. So the run for the second view finds only
  what is still missing.
- **The same scene twice in a frame.** The second time, it is compared again,
  and finds what was changed in between.

## Writing it to the GPU

### One batch for each kind of data

All rows of one kind that a run has to write go to the GPU **together**:

1. The stage collects which rows it has to write. So it knows how many they are.
2. It takes one piece of upload memory for all of them, and writes them into it,
   one after the other, each with its index.
3. `RowWritePass` writes all of them to their places with **one dispatch**.

| What happened       | Places      | Records of draws | Entries of bins                                  |
| ------------------- | ----------- | ---------------- | ------------------------------------------------ |
| Nothing             | No dispatch | No dispatch      | No dispatch                                      |
| 1 crate moved       | 1 dispatch  | No dispatch      | No dispatch                                      |
| 4,000 shapes moved  | 1 dispatch  | No dispatch      | No dispatch                                      |
| 1 crate was painted | No dispatch | 1 dispatch       | No dispatch, or 1 when it needs another pipeline |

**A draw has nothing in the world.** Its record has the box of its part of the
mesh, relative to the shape. The culling shader reads the place of the shape and
moves the box itself, as
[it does today](../../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Stages/Occlusion/OcclusionCull.hlsl).
So when a shape moves, one row is written, however many draws it has.

A frame in which nothing changed has no command list for this at all.

The list of active lights, the lists of a view and its shadow references are
short. Only their entries that changed are sent, in the same way as rows and
with them. So one result says whether all of it has arrived.

### RowWritePass

It is a compute pass of Renderer Core. It knows no shapes, draws or lights: a
batch says where the rows are, how large one is, how many there are, and into
which buffer they go.

**Promise.** After its command list was submitted, all that is recorded later on
the graphics queue reads the new rows, and all that was recorded before reads
the old ones. When it says that it failed, no row was written, and the buffers
are those from before.

It has two kernels. In both, one thread takes one entry of the batch, and 64 of
them are a group:

| Kernel        | For                                                  | What a thread does                                                                                              |
| ------------- | ---------------------------------------------------- | --------------------------------------------------------------------------------------------------------------- |
| `WriteRows`   | Records of draws, lights, materials, entries of bins | Reads the index and the row from the batch, and writes the row at this index                                    |
| `WritePlaces` | Shapes                                               | Reads the index, what to do, and the place. Writes the place, [the last place](#the-last-place) and the normals |

This is what a run of it does:

1. When an index does not fit, it makes a larger buffer, and copies on the GPU
   what is in the old one. The larger one takes its place only when the list was
   submitted. Until then the old one stays, with all its rows.
2. It opens a command list of its own on the graphics queue.
3. It makes the buffers writable for the shader, and records one dispatch for
   each batch.
4. It makes them readable again, and submits the list.

**Who runs it, and when:**

| Who                                                             | For                         | When                                                             |
| --------------------------------------------------------------- | --------------------------- | ---------------------------------------------------------------- |
| `PreparedScene::SendChanges`, and `MaterialResidency` before it | Shapes, draws and materials | Once, when all views are prepared, and before the first is drawn |
| `SceneLocalLights::SendChanges`                                 | Lights                      | Once, before the lighting service makes the light grid           |

When several views made draws, there is a batch from each of them. All are in
the same command list.

### The last place

The last place of a shape is only on the GPU too. For each shape in the batch,
`TransformResolveStage` says what has to be done with it:

| What to do  | When                                                                                                                                                                                                   | Last place becomes | Place becomes |
| ----------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------ | ------------- |
| **Reset**   | It is new, it was teleported, it moved while its scene was not drawn, or while it was hidden or had no draws, or its row could not be written. Also for all that happens to it later in the same frame | The new one        | The new one   |
| **Move**    | It moved, for the first time in this frame                                                                                                                                                             | The place it had   | The new one   |
| **Correct** | It moved again in the same frame, and the scene is drawn once more                                                                                                                                     | Stays              | The new one   |
| **Rest**    | It moved in an earlier frame, when the scene was last drawn, and not since (S3)                                                                                                                        | The place it has   | Stays         |

The first line that fits counts.

It was teleported when it has another `StartRevision` than the one its row was
made from. This also counts when it is at the same place as before. For the
others, the frames in which a shape last moved and last started anew are in the
CPU part of its row. So the motion goes on once in each frame, however often the
scene is drawn in it. When it is drawn a second time and the crate has not moved
again, nothing is written, and the crate has the same motion in both pictures.

### When it fails

Upload memory can run out, a buffer may not grow, and a submission can fail.
Then the scene is not drawn this time, and the next frame tries again.

**All places that were in the batches then count as made from nothing**,
whatever failed:

- **The revisions of these rows are forgotten.** So the next run finds them out
  of date, and writes them again.
- **So are the seven numbers for all.** Otherwise the next run would find them
  as they were, and not look at the single ones, when nothing else has changed.
- **The handles stay.** They were recorded with the revisions. So no row is
  lost, and a new one is written at the index that it got first.
- **Draws, lights and lists wait.** Their rows and entries stay on the CPU until
  the GPU has it, and is sent with the next batch. It does not depend on what
  happened in between, as the motion of a shape does. So draws that no view
  shows any more are right too.
- **`ChangedShapes` is kept**, and the next run adds to it. So nothing that
  shadows have to know is lost.

## Telling others

`ShadowService` has to know what changed, and also where it was before: a crate
that is lifted leaves a shadow on the quay that has to go.

`ChangedShapes` is the list for this. Whoever finds that a shape is new, is
different or is gone leaves there which one it is, with the sphere that its
shadow had before and the one that it has now. A shape that casts no shadow has
none. A shape whose material with holes became another one is in it too,
although none of its rows was written.

There is one list for each scene. Two read it:

| Who                     | What for                                                                                         |
| ----------------------- | ------------------------------------------------------------------------------------------------ |
| `ShadowService`         | [Checks the maps](README.md#what-shadows-do-with-it) that the old or the new sphere reaches into |
| `TransformResolveStage` | Finds the shapes that moved when the scene was last drawn, and [have stopped](#the-last-place)   |

- **Whatever moves the vertices of a shape** puts it into the list in each frame
  in which they are elsewhere, with a sphere that has room for them. A material
  does it today. Skeletons, cloth and plants that bend can do the same, and need
  nothing else for their shadows.
- **It is of one frame.** The first run in a frame goes over the list of the
  last time, and begins a new one. When the scene is drawn again in the same
  frame, the list goes on.
- **When the scene could not be drawn**, the list goes on too, so that the place
  from before the failure is still in it.
- **`ShadowService` reads it once for all views**, from where it stopped reading
  the last time. It remembers how many changes there were from the start. When
  some that it has not read are gone, because no view had shadows, nobody can
  tell which maps are still good. Then all maps of this scene are drawn once
  more.
- **Lights need no list.** Their shadows are compared with the lights that they
  were made from, and nobody asks where a light was before.

## Walk through

### The crate is lifted

S2, with two views. The crate is shape 3, with draw 40:

```mermaid
sequenceDiagram
  participant S as Scene
  participant T as TransformResolveStage
  participant V as Runs for the views
  participant F as PreparedScene
  participant G as RowWritePass
  Note over S: the crate gets<br/>place revision 812
  S->>T: 812, made from 640
  Note over T: batch of places:<br/>shape 3, Move.<br/>Made from 812
  Note over T: old sphere into<br/>ChangedShapes
  T->>V: sphere of shape 3
  Note over V: same LODs,<br/>nothing to make
  V->>F: all views<br/>are prepared
  F->>G: one batch
  Note over G: one list,<br/>one dispatch
  G-->>F: submitted
```

1. The scene updates the places and gives the crate a new place revision.
2. The run for the scene compares 4,000 revisions and finds one that is new.
3. The runs for the views choose the LODs from the spheres. The crate keeps its
   LOD, so its draws stay as they are.
4. The batch is written, with one row in it. Both views are drawn with the bins
   they had, and the culling shader finds the crate at its new place.
5. In the next frame, the crate stands still. No revision is new, but shape 3 is
   in `ChangedShapes`. The batch of places has one entry, Rest.

### The submission fails

A new crate comes, and upload memory has run out:

```mermaid
sequenceDiagram
  participant P as PreparedShapes
  participant F as PreparedScene
  participant G as RowWritePass
  Note over P: shape 9 has row 9,<br/>made from 813
  F->>G: batches
  G-->>F: failed
  Note over F: the scene is<br/>not drawn
  F->>P: all in the batches is<br/>made from nothing
  Note over P: still has row 9
  Note over P: next frame:<br/>out of date.<br/>Made from 813
  F->>G: batches again
  G-->>F: submitted
```

The crate is in the picture one frame later, at the index it had from the start.

## Decisions

| #   | Decision                                                                                                                         | Why                                                                                                                                 | Rejected                                                                                                                                                                                                                                                                                                    |
| --- | -------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| HC1 | Remember from which revisions a row was made, and nothing else                                                                   | It is small, does not grow with time, and finds everything, however long ago the scene was drawn                                    | All changes: they have to be gone through from the start. All results: the GPU's memory once more on the CPU. Marks that the scene sets and the renderer clears: a second renderer, or a scene that was not drawn, finds them cleared or never set                                                          |
| HC2 | Rows are only on the GPU                                                                                                         | A changed row is made from the scene, where its data is already. No pass on the CPU reads a whole row                               | A copy on the CPU, to send blocks with changed and unchanged rows together. It takes two and a half times the memory of all that the CPU keeps                                                                                                                                                              |
| HC3 | One batch and one dispatch for each kind of data                                                                                 | The number of commands depends on what kind of data changed, and not on how many rows                                               | A copy command for each row: 4,000 of them when all moves. Or always all rows: 4,000 are sent when one moved                                                                                                                                                                                                |
| HC4 | The last place is moved on by the GPU                                                                                            | It is there already. The CPU only says what to do                                                                                   | A second copy of the places on the CPU, for the shapes that move                                                                                                                                                                                                                                            |
| HC8 | The box of a draw is relative to its shape, and the GPU moves it                                                                 | The GPU reads the place of the shape for this draw anyway. A crate that moves costs one row, and not one more for each of its draws | Boxes in the world, made on the CPU: 32 bytes for each draw of what moves, and a batch more. And the box around a turned box is larger than the box itself, so less is culled                                                                                                                               |
| HC5 | Revisions and handles are recorded when a row is put into a batch. When it fails, all in the batches counts as made from nothing | The run for the next view finds only what is missing. There is one rule for each way to fail, and no index is lost                  | To record the revisions only after the submission: it comes after the last view, so each view would find everything out of date, and make it again. Or to bring back the values from before: they are of no use, since the row has to be written anyway                                                     |
| HC6 | One list of what was written, with what was there before. It serves for shadows, and for what has stopped                        | It is there anyway when a row is overwritten. Who missed something makes everything anew, once                                      | A copy of all spheres in `ShadowService`. Or that the writers call it: then they know who reads. Or a second list, of what moved: all in it is in this one already. Or to look at each shape in each frame, for the frame in which it moved: then a scene that stands still costs as much as one that moves |
| HC7 | Who changes a thing counts: each scene for its shapes and lights, and each residency for what it has                             | Nobody needs a lock, and who changes a thing does not know who reads                                                                | One counter for all: every module would depend on it, and threads would share it. Or that the renderer counts: it would have to watch the scene, and miss what happens while it does not                                                                                                                    |

HC2 and HC3 are behind D5 and D14 of [the GPU scene](README.md#decisions).

## Limits

| What                                                                                | 4,000 shapes | 100,000 shapes |
| ----------------------------------------------------------------------------------- | ------------ | -------------- |
| `PreparedShapes`, for three draws at one LOD for each shape                         | 0.5 MB       | 12 MB          |
| CPU parts of the rows                                                               | 0.3 MB       | 8 MB           |
| Rows on the GPU, for three draws at one LOD for each shape                          | 1.8 MB       | 44 MB          |
| Numbers compared in the run for the scene, for each kind of which something changed | 4,000        | 100,000        |

- **Each further view** goes over the shapes again, since each can show another
  LOD.
- **A dispatch** can write 4 million rows, which is 65,535 groups of 64. No
  scene comes near it.
- **Memory for a batch** is taken from the ring for uploads, and is free again
  when its frame is done. When everything moves in a scene of 4,000 shapes, a
  batch of places has 0.3 MB.

## Proof

| #     | Shows   | Given, when, then                                                                                                                                                                                                                                                                                                                            | How                    |
| ----- | ------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------- |
| HC-P1 | S1      | Given a scene that was drawn, when nothing changes, then no batch is made and no command list is opened                                                                                                                                                                                                                                      | Unit test, by counting |
| HC-P2 | S2, S14 | Given 4,000 shapes with three draws each, when one moves, and when all move, then there is one batch each time, with one place and with 4,000, and no row of a draw is written                                                                                                                                                               | Unit test, by counting |
| HC-P3 | S3      | Given a shape that moved, when it stands still and nothing else in the scene changes, then its last place is its place one frame later. When the scene is drawn twice in the frame in which it moves, then its motion is right in both pictures. When it was teleported, or is new, then it has none, also when it moves again in this frame | GPU test               |
| HC-P4 | S12     | Given a scene that was not drawn for 500 frames, when shapes, meshes and materials changed meanwhile, then after the first run all rows are right, and nothing has a motion                                                                                                                                                                  | Unit test, GPU test    |
| HC-P5 | S4, S7  | Given rows of any kind at random indices, when a batch of them is written, then these rows are the new ones and all others are as before, also when the buffer grew, and when the submission failed after it grew                                                                                                                            | GPU test               |
| HC-P6 | S8      | Given a submission that fails, when nothing changes any more and the next one works, then all rows are right, each new one at the index that it got first, and no index is lost. Nothing has a motion                                                                                                                                        | Unit test              |
| HC-P7 | S9, S11 | Given a crate in the range of a light, when it is lifted out of it, moved or destroyed, then the shadow map of this light is drawn again, also when a submission failed in between. The same when the texture of a leaf with holes arrives. When `ShadowService` missed a change, then all maps are drawn once                               | Unit test, by counting |
| HC-P8 | S10     | Given two views that show a new crate at the same LOD, then its draws are made once. When they show it at different LODs, then the draws of each LOD are made once                                                                                                                                                                           | Unit test, by counting |
| HC-P9 | S9      | Given a material with a texture, when the texture arrives, then the texture has another revision, then the material, and no mesh has                                                                                                                                                                                                         | Unit test              |

## Impact

- **New:** `RowWritePass`, with its two kernels beside the other shaders of
  Renderer Core.
- **`PreparedScene::SendChanges`** hands batches to this pass, and no longer
  blocks to `UploadCoordinator`. The materials are sent before it.
- **Batches** are written with
  [TransientStructuredBuffer](../../../src/Oxygen/Vortex/Upload/TransientStructuredBuffer.h),
  as it is.
- **The spheres of draws** go. No shader reads them, and the CPU uses the one of
  the shape.
- **`kWorldSpaceBox`** goes from the records for culling, with the merged draws,
  which alone use it.
- **The scene** gives out revisions already, as
  [scene changes](../../runtime/scene-changes.md) says.
