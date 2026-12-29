# The GPU scene

- **Purpose:** How a change in the scene reaches the GPU, and why nothing else
  has to.
- **Status:** Built. The [plan](../../../plan/VX-SCENE-01-gpu-scene.md) has the
  proof.
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [Before](#before) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

To draw a scene, the renderer turns its shapes into draws and its lights into
records, and sends them to the GPU. Before, it did this for all of them in each
frame, and most of it again for each view. Now they belong to the scene: they
are made once, stay on the GPU, and all views share them. When something
changes, only this is made again, and only this is sent. What belongs to a view
is what depends on its camera: which LOD it shows of each shape, and the order
of what is transparent.

## Why

A harbour has 25,000 things. Of these, 4,000 are shapes that can be seen, as
quays, crates and cranes, and 1,000 are point and spot lights. The player lifts
one crate with a light on it. This is what the frame cost, and what it costs
now:

|                          | Before, the first view | Before, each further view | Now, all views |
| ------------------------ | ---------------------- | ------------------------- | -------------- |
| Shapes taken apart       | 4,000                  | 4,000                     | 1              |
| Draws made and sorted    | 4,000                  | 4,000                     | 0              |
| Lights turned to records | 1,000, twice           | 1,000                     | 1              |
| Sent to the GPU          | 2.3 MB                 | at least 2.2 MB           | about 17 KB    |

It was the same when nothing moved at all. With one view, it took more than 7 of
the 11 ms that the CPU needed for the frame. The GPU paid too: what was sent lay
in system memory, and the GPU fetched it from there, for each vertex that it
drew and for each pixel that a light reached.

This design is about all that the GPU has to know to draw a scene, on its way
from the scene to the shaders. A part of it was done right already, and has
stayed as it was:

| What                                         | Why it is right                                                                                       |
| -------------------------------------------- | ----------------------------------------------------------------------------------------------------- |
| When meshes, materials and textures are sent | Once, and again only when they change ([upload](../upload.md))                                        |
| Cameras and the constants of a pass          | They change in almost each frame, and are so small that to compare them costs as much as to send them |
| Directional lights                           | There are one or two, and what is sent for them changes with the sky                                  |

What was not right were shapes and lights. They were managed anew in each frame,
between the CPU and the GPU. **This is what the design solves.** Light here
means what Vortex calls a local light: a point light or a spot light.

How a pixel finds its lights there, and how all of them are added in one pass,
is in [Lighting from clusters](lighting-from-clusters.md). Not in scope is what
what one light does to one surface.

## What happens

| #   | Situation                                                                                                            | What happens                                                                                                                                                                                                                                                          |
| --- | -------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | Nothing changes. The camera stands still or moves                                                                    | Only an order that depends on the camera is sent, when it moves. When a view is to show a LOD that no view showed before, its mesh and its draws are sent, once                                                                                                       |
| S2  | A crane turns, with a crate on its hook and a light on the crate                                                     | The places of these three are computed and sent. The picture has them in the same frame, with the light                                                                                                                                                               |
| S3  | The crane stops                                                                                                      | In the next frame it no longer has a motion in the picture. Nothing of it stays blurred                                                                                                                                                                               |
| S4  | A script paints a crate, hides it, or changes who casts shadows                                                      | The rows of its draws are written again, in this frame. When it is hidden, its draws are taken out, and nothing is written about them. The others are not touched                                                                                                     |
| S5  | A script makes a light brighter, or gives it another colour                                                          | Its record is made again and sent, in this frame. The other 999 are not touched                                                                                                                                                                                       |
| S6  | A light is switched off, or its crate is hidden                                                                      | It adds nothing to the picture from this frame on, and is not looked at any more. Its record stays, for when it comes back                                                                                                                                            |
| S7  | A crate or a light is made and another destroyed, in the same frame                                                  | The new one is in the picture and the old one is not, also when one takes over the memory of the other                                                                                                                                                                |
| S8  | A mesh is still on its way to the GPU                                                                                | The shape is not drawn. When the mesh has arrived, the shape is there in the next frame. When a view changes to a LOD whose mesh is on its way, it shows the old one until then                                                                                       |
| S9  | An asset is loaded again, or thrown out of the cache, or a texture arrives                                           | What depends on it is made again: draws, or only shadows. The others are not touched                                                                                                                                                                                  |
| S10 | Two views look at the harbour, one from near, the other from far                                                     | They share all rows of shapes, draws and lights. Each has its own LODs, orders, light grid, and its own resolution of shadows                                                                                                                                         |
| S11 | A light with a shadow stands in a corner where nothing moves                                                         | Its shadow map is not questioned, and all views that want the same resolution use the same one. A crate that comes into its range, or leaves it, makes the map be drawn again                                                                                         |
| S12 | Another scene becomes active, or a preview draws one of its own                                                      | All that it has is new once. The harbour stays on the GPU, and costs nothing when it comes back                                                                                                                                                                       |
| S13 | A scene ends                                                                                                         | What the renderer had of it goes at the start of the next frame, and its memory when the GPU has finished with it                                                                                                                                                     |
| S14 | Everything moves at once                                                                                             | All places are computed and sent. No draw is made or sorted                                                                                                                                                                                                           |
| S15 | A light gets to a place that nobody can compute with, because it hangs far away on something that is far away itself | All views of the scene that use lighting are refused with the name of the light, until somebody corrects it. A value of the light itself that cannot be used, such as an endless range, is [refused by the scene](../../runtime/scene-changes.md#what-happens) before |
| S16 | Something changes in a way that nobody thought of                                                                    | The picture is wrong until it changes again. [The proof](#proof) hunts for this with random changes                                                                                                                                                                   |

## Before

### Three questions, and who answers them

Data that lives here and on the GPU raises three questions. They look alike,
because each compares what somebody remembers with what is now, but they are
different:

| Question                                                        | What is compared             | Who answers it                                                                                                                                                                                                                                                                                                                                                                                                                |
| --------------------------------------------------------------- | ---------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Who?** Does this place still belong to the thing that I know? | Generation                   | Nexus: [IndexReuse](../../../src/Oxygen/Nexus/IndexReuse.h), for any kind of index and not only for descriptors. Textures, meshes, materials, shadow maps, and the rows of shapes, draws and lights use it                                                                                                                                                                                                                    |
| **What?** Is the content still what I saw?                      | Revision                     | For shapes and lights, [the scene](../../runtime/scene-changes.md#update) counts, and each kind of revision has a type. In the renderer, there is no common answer. Each owner has a counter of its own. Those of textures, materials and meshes have a type each, as [MeshRevision](../../../src/Oxygen/Vortex/Types/MeshRevision.h). The others are plain `uint64_t`, so the compiler lets anybody compare one with another |
| **When?** May the GPU read the new data, and may the old go?    | Fence, or order of the queue | [Upload](../upload.md#ordering-and-versioning). Meshes and textures are published when their ticket is complete. Materials are written over in place, and the order of the queue protects earlier frames                                                                                                                                                                                                                      |

For data that stays on the GPU and changes a little in each frame,
[RowWritePass](../../../src/Oxygen/Vortex/Passes/RowWritePass.h) has three
users: the
[materials](../../../src/Oxygen/Vortex/Resources/MaterialResidency.cpp), the
[shapes and draws](../../../src/Oxygen/Vortex/ScenePrep/PreparedScene.h), and
the [lights](../../../src/Oxygen/Vortex/Lighting/Internal/SceneLocalLights.h).

What else is there: the scene
[updates only what changed](../../runtime/scene-graph.md), and
[knows who has a shape, and who has a light](../../composition/component-store.md#who-has-what).

### Where the chain breaks

The scene always knew what changed, and the renderer did not ask it. So
everything after it started from nothing, for shapes and for lights, until their
rows came to stay on the GPU.

**Shapes**, for 4,000 of them, as it was then:

| Work                                            | Done for  | Time   | Where                                                                   |
| ----------------------------------------------- | --------- | ------ | ----------------------------------------------------------------------- |
| Go over the shapes, take what no view changes   | The scene | 0.6 ms | `ScenePrepPipeline`, which is gone                                      |
| Take shapes apart, make draws, sort, copy, send | Each view | 5.2 ms | `DrawMetadataEmitter`, which is gone                                    |
| Give each caster of a shadow a hash             | Each view | 0.6 ms | `ShadowCasterDependencies`, which is gone                               |
| Find what was hidden in the last frame          | Each view | 0.4 ms | `HistorySlotAllocator`, which is gone                                   |
| Put draws in order for each pass                | Each view | 0.2 ms | `DepthPrepassMeshProcessor` and `BasePassMeshProcessor`, which are gone |

**Lights**, for 1,000 of them, as it was then:

| Work                                                                                           | Done for  | Time or size                                          | Where                                                                                                                                                                                |
| ---------------------------------------------------------------------------------------------- | --------- | ----------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Gather them from the scene, compute their records, send these                                  | The scene | 0.4 ms, 84 KB                                         | [SceneRenderer.cpp](../../../src/Oxygen/Vortex/SceneRenderer/SceneRenderer.cpp), [ForwardLightPublisher.cpp](../../../src/Oxygen/Vortex/Lighting/Internal/ForwardLightPublisher.cpp) |
| Send which shadow belongs to which light                                                       | Each view | 17 KB, and 448 bytes for each shadow of a point light | `ShadowReferenceBuilder`, which has only directional lights now                                                                                                                      |
| For each light with a shadow, look at all casters, to see whether its shadow map is still good | Each view | grows with lights times casters                       | `LocalShadowRequest`, which is gone                                                                                                                                                  |

All of it was done in each frame. Most of what was done for each view had
nothing of the view in it. With two views of one scene:

```mermaid
flowchart TB
  subgraph s["Once, for the scene"]
    direction LR
    u["Scene:<br/>update"] --> l["All lights<br/>to records,<br/>send"]
  end
  subgraph a["View 1"]
    direction LR
    a1["All shapes<br/>to draws, sort,<br/>copy, send"] --> a2["For each light:<br/>all casters"] --> a3["Its picture"]
  end
  subgraph b["View 2"]
    direction LR
    b1["All shapes<br/>to draws, sort,<br/>copy, send"] --> b2["For each light:<br/>all casters"] --> b3["Its picture"]
  end
  s --> a --> b
```

- A record of a light belongs to the scene: it has nothing of a camera in it,
  and changes only with the light.
- What Vortex called the revision of the lights was only a count of the frames.
  So it changed in each frame, and told nobody whether a light changed.
- A draw had another index in each view and each frame, and a light in each
  frame: their place in a list that was made anew. So whoever wants to know
  something about one of them from the last frame, or from another view, must
  search for it with a hash.
- All of it was sent through the
  [TransientStructuredBuffer](../../../src/Oxygen/Vortex/Upload/TransientStructuredBuffer.h),
  which is made for data that is new in each frame. Its own description names
  the price: the GPU reads it slowly.

### The problem

**The same fact was worked out in many places.** That the crate stood still, and
which draws it had, was found out by the preparation of each view. The shadows
found it out once more, when they made a hash of each caster. Occlusion did it
again, to find the crate of the last frame, and each pass, to put it in order.
For lights, the lighting service and its deferred pass each made a record of
their own. None of them could use what another one found, because each result
belonged to one view and one frame.

So the question for the design was how to work out each fact once, in one place,
so that everybody else only reads it.

## The idea

**Each shape, each draw and each light has an index, and keeps it as long as it
lives. All that is known about it is found at this index.**

```mermaid
flowchart LR
  scene["Scene<br/>what changed"] --> make["Preparation<br/>makes what<br/>is missing"]
  make -->|changed rows| card["Rows of<br/>shapes, draws,<br/>lights on the GPU"]
  make --> view["Bins and lists<br/>of indices"]
  view -->|indices| card
```

Take a crate. As a shape, it has index 3. It has one draw, with index 40. The
light on it has index 7:

- The place of the crate is in row 3 of the shapes. Its mesh and its material
  are in row 40 of the draws, which also says that the place is in row 3. The
  place of the light, its colour and its range are in row 7 of the lights. They
  stay there, on the GPU. The CPU keeps only
  [what somebody reads there](handling-changes.md#who-knows-what).
- When the crate is lifted, rows 3 and 7 change, and are sent. Row 40 stays: it
  says of which shape the draw is, and nothing of where that is.
- The [bin](#drawbins) of its pipeline has a 40, and all views read this bin. A
  part of the picture that the light reaches has a 7 in its list.
- "Was the crate hidden in the last frame?" is asked at index 40 of the history
  of this view.
- The three rows are there once, however many views look at the harbour.
- "Is the shadow map of the light still good?" is asked only because row 7
  changed. For the other lights, it is asked only whether the crate came into
  their range or left it.

Nobody searches, and nothing is sent twice.

## Terms

- **Shape**: a node that has something to draw, a `RenderableComponent`.
- **Light**: for brevity, this design says light where Vortex says **local
  light**: a node with a point light or a spot light. In Vortex, a light is any
  light. A **directional light**, such as the sun, is always called by its full
  name here.
- **LOD**, level of detail: one of the meshes that a shape can be drawn with,
  from many triangles to few. One is chosen for each view, by how large the
  shape is in its picture.
- **Draw**: one part of a mesh, drawn with one material. A shape has some for
  each of its LODs.
- **Index**: where the row of a shape, a draw or a light is in its table. It is
  what a shader gets. Each of the three has a type of its own: `ShapeIndex`,
  `DrawIndex` and `LocalLightIndex`.
- **Row**: all that is known about one shape, one draw or one light, at an index
  that it keeps while it lives.
- **The CPU part** of a row: the little of it that somebody reads on the CPU, at
  the same index.
- **The GPU scene**: all rows of one scene together.
- **View**: a camera and where its picture goes. A frame can have several, of
  the same scene or of different ones.
- **Of the scene** and **of a view** say to whom something belongs, and so who
  shares it. **Frame** says only when. [This table](#what-belongs-to-whom) has
  the answer for each thing.
- **Look** of a shape: what decides which draws it has. Its geometry and
  materials, what is hidden, who casts and receives shadows, whether it is
  static.
- **Place**: where a thing is in the world.
- **Active**: a light that is switched on, on a node that can be seen, and
  reaches further than nothing.
- **Revision**: the version of the content of a thing, as the version of a
  document. Each change gives the thing a new one. Whoever uses the thing
  remembers which revision it saw last. When the thing has another one now, it
  has changed since. A shape has a revision for its look, one for its place, and
  one for where it starts anew, as after a teleport. A light has one, and so has
  each mesh, texture and material.
- **Generation**, as in Nexus: which life of an index this is. An index that was
  released and allocated again has another generation, so that what it stands
  for now is not mistaken for what it stood for before. **Revision and
  generation do not touch each other.** The revision belongs to the thing, and
  the generation to the index. When an index stands for another thing, this
  thing comes with its own revision, and no revision starts again: no scene and
  no residency gives one twice.
- **Writer** of a row: who allocates its index, writes it and releases it. There
  is one for each kind of row, and nobody else can change it. The rows
  themselves decide nothing.
- **Resident**: on the GPU, and ready to be read there. **Residency** is all
  that makes a texture, a material or a mesh resident and keeps it so: to know
  it, to give out its handle, to load or send it, and to evict it.
- **Handle**: what somebody keeps who has to remember a row: the index of the
  row with its generation, so that it can be told later whether the row still
  stands for the same thing. It is a `VersionedIndex` of
  [Nexus](../../../src/Oxygen/Nexus/IndexReuse.h), and in code the `Handle` of
  these rows.

## Design

This document has the whole, and the rows. Three parts have a document of their
own:

| Part                                                | Module           | It decides                                                                  |
| --------------------------------------------------- | ---------------- | --------------------------------------------------------------------------- |
| [Handling changes](handling-changes.md)             | Vortex           | How a change is found, and how only that is written to the GPU              |
| [Lighting from clusters](lighting-from-clusters.md) | Vortex, Lighting | How a pixel finds its lights, and how all of them are added in one pass     |
| [Shadow maps of lights](shadow-maps.md)             | Vortex, Shadows  | How shadow maps are drawn again when much moves, and which of them can wait |

### Each fact in one place

Each fact about a shape or a light is worked out once, by one step. From then on
it is data that everybody can read. So there are two kinds of parts, and they
are kept apart:

- **Data** says what is, and decides nothing. It has one writer. Everybody else
  can only read it.
- **A stage** decides and computes. It is a function: it gets exactly the data
  that it needs, reads and writes data, and keeps nothing for itself.

For shapes and draws, the stages are those of scene preparation, a pipeline in
`InitViewsModule`. Those of lights are in the
[lighting service](#how-lights-are-made), and are a pipeline of the same kind.

**One pipeline for the scene and for the views.** In each frame, it runs once
for the scene, and then once for each view. What no camera changes is done in
the run for the scene, the rest in the runs for the views. `PreparedScene` has
all data of a scene and runs the stages over it: `Prepare` is the run for the
scene, and `PrepareView` the one for a view. Both read like the diagram below. A
stage of the first run gets no view, so it cannot depend on one.

**How shapes and draws are made.** In most frames, almost nothing changes. To
make only what did, scene preparation has to know what is there already. So the
results of all runs so far are kept, complete and not only what the last run
changed. A run compares the shapes as they are now with this state. What differs
is what has to be made, and is written into it. A shape that nobody touched for
500 frames is still in there, and is found to be the same:

| What is kept     | Why                                                                                                                                                                             |
| ---------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `PreparedShapes` | For every shape, which rows it has, and the revisions from which they were made. A run compares with these. It also has a byte for each shape, [for speed](#scene-preparation)  |
| `ShapeRows`      | The place of every shape, and the one of the last frame, which is needed for motion in the picture                                                                              |
| `ChangedShapes`  | Which shapes were new, different or gone the last time, and where their shadows were before and are now. Shadows need it, and preparation finds in it which shapes have stopped |
| `LodInputs`      | What the choice of the LODs reads of every shape, in one array for each number                                                                                                  |
| `ShownLods`      | For every shape, the LOD that a view shows. It starts from there, so that a shape at the border between two does not flicker                                                    |
| `DrawBins`       | All draws of the scene, by the pipeline that they need. A draw is put in or taken out alone, and all others stay where they are                                                 |
| `ViewDraws`      | What only a view knows: the order of its transparent draws                                                                                                                      |

What changed goes from stage to stage within a run. Of what the run before it
changed, a run needs only `ChangedShapes`, to see what has stopped since. In the
diagram, the state that is kept is highlighted in a different color.

The stages are in this order for these reasons:

- **The scene comes before the views.** What no camera changes is made once, and
  all views share it.
- **The LODs come before the draws, and the draws before the lists.** Only draws
  that a view shows are made, and a list can only point to draws that are there.
- **Nothing goes back.** No stage waits for a later one, so each can be read and
  tested alone.

```mermaid
flowchart TB
  subgraph in_scene["Goes in for the scene"]
    shapes[("Shapes<br/>of Oxygen.Scene")]
    last_prepared[("PreparedShapes<br/>of the last run")]
    last_changed[("ChangedShapes<br/>of the last frame")]
    deformed[("Deformed shapes<br/>of this frame<br/>and of the last")]
    content[("ResidentMeshes and<br/>ResidentMaterials<br/>of Renderer Core")]
  end
  subgraph once["Once for the scene: Prepare"]
    filter["Extraction-<br/>PreFilter"]
    deformfilter["Deformation-<br/>PreFilter"]
    transform["Transform-<br/>ResolveStage"]
    drawfilter["Draws-<br/>PreFilter"]
    lodinputs_stage["Update-<br/>LodInputs"]
  end
  subgraph in_view["Goes in for the view"]
    prepared[("PreparedShapes")]
    lodinputs[("LodInputs")]
    camera[("ResolvedView")]
    meshes[("ResidentMeshes<br/>of Renderer Core")]
    last_lods[("ShownLods<br/>of the last run")]
    materials[("ResidentMaterials<br/>of Renderer Core")]
  end
  subgraph prepare["For each view: PrepareView"]
    choose["Choose-<br/>Lods"]
    mesh["MeshResolver"]
    visible["SubMesh-<br/>VisibilityFilter"]
    emit["EmitPer-<br/>VisibleSubmesh"]
  end
  subgraph in_lists["Goes in for the lists"]
    drawrows[("DrawRows")]
    shaperows[("ShapeRows")]
    last_viewdraws[("ViewDraws<br/>of the last run")]
    lods[("ShownLods")]
  end
  subgraph finish_sort["At the end of PrepareView"]
    sort["Sort-<br/>Transparent"]
  end
  subgraph final["Comes out"]
    next_prepared[("PreparedShapes<br/>for the next run")]
    viewdraws[("ViewDraws")]
    changed[("ChangedShapes")]
    bins[("DrawBins")]
  end
  mesh_residency["GeometryResidency<br/>of Renderer Core"]
  material_residency["MaterialResidency<br/>of Renderer Core"]
  shapes --> filter
  last_prepared --> filter
  filter --> transform
  deformed --> deformfilter
  deformfilter --> transform
  last_changed --> transform
  transform --> shaperows
  transform --> prepared
  transform --> lodinputs_stage
  lodinputs_stage --> lodinputs
  transform --> drawfilter
  drawfilter --> prepared
  content --> drawfilter
  camera --> choose
  lodinputs --> choose
  last_lods --> choose
  choose --> mesh
  prepared --> mesh
  shapes --> mesh
  meshes --> mesh
  mesh -- "asks" --> mesh_residency
  mesh --> lods
  mesh --> visible
  visible --> emit
  materials --> emit
  emit -- "asks" --> material_residency
  emit --> drawrows
  emit --> next_prepared
  transform --> changed
  drawfilter --> changed
  drawfilter --> bins
  emit --> changed
  emit --> bins
  drawrows --> sort
  shaperows --> sort
  lods --> sort
  camera --> sort
  last_viewdraws --> sort
  sort --> viewdraws
  classDef last stroke:#c084fc,stroke-width:4px
  class last_prepared,last_changed,last_lods,last_viewdraws last
```

- **`PreparedShapes`** is what scene preparation knows of each shape: which rows
  it has, and from what they were made. The run for a view gets it as the run
  before has left it, be it for the scene or for another view.
- **It is written as soon as a row is made**, so the run for the next view finds
  it. When the rows could not be written to the GPU, they
  [count as made from nothing](handling-changes.md#when-it-fails), and the next
  run makes them again. A draw that cannot be made at all, because its mesh is
  not there, is not recorded, and is tried again too.
- **`DrawsPreFilter`** finds the draws that are no longer right, because their
  shape looks different, or has another mesh or material. They keep their rows
  until the last view is prepared, so that a view that still shows this LOD
  makes its draws anew in the same rows. Then those that no view needed are let
  go.
- **A shape passes the stages of a view** only when the LOD that the view shows
  has no draws yet, and all its draws are made together. Only `ChooseLods` goes
  over all shapes.
- **The sort comes after the draws are made**, since the order of the
  transparent ones follows from them.
- **The arrows show what a stage works on.** Not drawn is what it only looks up
  on its way: which node and which sphere belong to a row, in `ShapeRows`, and
  for `SortTransparent` which draws are transparent and right, in `DrawBins` and
  `PreparedShapes`.
- **The arrows with "asks"** are the only place where a stage gets an answer
  from outside. When a mesh or a material is not there, the stage asks for it,
  and has its handle at once. A material can be used in the same frame. A mesh
  is used when it has arrived, and is then among what goes in.

**Who reads them.** `PreparedSceneFrame` points to `ShapeRows`, `DrawRows` and
`DrawBins`, and to the `ShownLods` and `ViewDraws` of its view. Each finds there
what it needs:

```mermaid
flowchart LR
  subgraph init["InitViewsModule"]
    frame[("PreparedSceneFrame<br/>of each view")]
  end
  occlusion["OcclusionModule"]
  depth["DepthPrepassModule"]
  base["BasePassModule"]
  translucency["TranslucencyModule"]
  shadows["ShadowService"]
  outline["HighlightPass"]
  pick["ViewPickPass"]
  frame --> occlusion
  occlusion --> depth
  occlusion --> base
  occlusion --> translucency
  frame ---> depth
  frame ---> base
  frame ---> translucency
  frame ---> shadows
  frame ---> outline
  frame ---> pick
```

- **`OcclusionModule`** finds out which draws are hidden from the view. The
  three modules that draw its surfaces leave these out.
- **`ShadowService`** draws what casts a shadow, at the LODs that the views
  show. In `ChangedShapes` it finds what to draw again.

**Lights**, from the scene to all who read them:

```mermaid
flowchart LR
  subgraph scene["Oxygen.Scene"]
    lights["Lights"]
    directional["Directional lights"]
  end
  subgraph renderer["SceneRenderer"]
    selection[("FrameLightSelection")]
  end
  subgraph lighting["LightingService"]
    lightrows[("LightRows")]
    active[("ActiveLights")]
    grid[("Light grid<br/>of each view")]
    deferred["DeferredLightPass"]
  end
  shadows["ShadowService"]
  translucency["TranslucencyModule"]
  environment["EnvironmentLightingService"]
  lights --> lightrows
  lights --> active
  directional --> selection
  lightrows --> grid
  active --> grid
  active --> shadows
  lightrows --> deferred
  lightrows --> shadows
  lightrows --> translucency
  grid --> deferred
  grid --> translucency
  selection --> shadows
  selection --> deferred
  selection --> translucency
  shadows ---> deferred
  shadows ---> translucency
  shadows ---> environment
```

- **`ShadowService`** sees in the rows which shadow maps are still good, and
  draws those that are not. The others read its maps.
- **`EnvironmentLightingService`** reads only shadow maps of directional lights,
  for fog. It reads no rows.
- **Shaders** find the rows and the list of active lights through the
  `LightingFrameBindings` of the view.
- **`FrameLightSelection`** keeps only the directional lights, which have no
  rows and are sent in each frame.

### How lights are made

For lights, `SceneLocalLights` is what `PreparedScene` is for shapes: it has all
data of the lights of a scene, and runs the stages over it. No camera changes a
light, so there is only the run for the scene.

```mermaid
flowchart LR
  scene["Oxygen.Scene"]
  subgraph lights["SceneLocalLights"]
    filter["LightPreFilter"]
    resolve["LightResolveStage"]
    prepared[("PreparedLights")]
    rows[("LightRows")]
    active[("ActiveLights")]
    send["SceneLocalLights::<br/>SendChanges"]
  end
  scene --> filter
  prepared -->|last run| filter
  filter -->|"different, gone"| resolve
  resolve --> prepared
  resolve --> rows
  resolve --> active
  rows --> send
  active --> send
```

- **`PreparedLights`** has for every light which row it has, the revision from
  which it was made, whether it shines, and why it cannot be used, if so.
- **`LightPreFilter`** compares the revisions of all lights with these. It
  changes nothing.
- **`LightResolveStage`** takes the values and the place of the lights that are
  different, and writes all the rest.
- The [stages](../../../src/Oxygen/Vortex/Lighting/Internal/LightStages.h) are
  plain functions, as those of shapes.

**From the CPU to the GPU**, where the shaders of all these modules read the
rows and the lists:

```mermaid
flowchart LR
  nexus["Oxygen.Nexus"]
  subgraph core["Renderer Core"]
    textures["TextureResidency"]
    materials["MaterialResidency"]
    meshes["GeometryResidency"]
    pass["RowWritePass"]
  end
  subgraph init["InitViewsModule"]
    shaperows[("ShapeRows")]
    drawrows[("DrawRows")]
    viewdraws[("ShownLods, ViewDraws<br/>of each view")]
    bins[("DrawBins")]

    rows["PreparedScene::<br/>SendChanges"]
  end
  subgraph lighting["LightingService"]
    lightrows[("LightRows,<br/>ActiveLights")]
    sendlights["SceneLocalLights::<br/>SendChanges"]
  end
  subgraph shadows["ShadowService"]
    which[("LocalShadowTables<br/>of each view")]
  end
  coordinator["UploadCoordinator<br/>of Vortex"]
  gpu[("GPU memory")]
  nexus --> textures
  nexus --> materials
  nexus --> meshes
  nexus --> shaperows
  nexus --> drawrows
  nexus --> lightrows
  bins --> rows

  shaperows --> rows
  drawrows --> rows
  viewdraws --> rows
  lightrows --> sendlights
  materials --> rows
  rows --> pass
  sendlights --> pass
  textures --> coordinator
  meshes --> coordinator
  which --> pass
  pass --> gpu
  coordinator --> gpu
```

- **Nexus** defines the life of the indices of rows, and of textures, materials
  and meshes. The lists of a view have no such indices of their own.
- **[`RowWritePass`](handling-changes.md#rowwritepass)** writes changed rows,
  and changed entries of lists, to their places, all of one kind together. It is
  for data that stays on the GPU and changes a little.
- **`UploadCoordinator`** only copies, for textures and meshes. Whoever asks it
  for an upload decides what the result means, as said
  [below](#textures-materials-and-meshes).

What holds for all of them:

- **One writer.** Each stage gets as constant what it does not write. So the
  content of a wrong row has only one place that can have made it wrong.

  | Data                                                           | Its writer                                                                                                                                                    |
  | -------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------- |
  | `ShapeRows`, of the scene                                      | `TransformResolveStage`                                                                                                                                       |
  | `DrawRows`, of the scene                                       | `EmitPerVisibleSubmesh`, and `UpdateEffects` for the effects. Two others only let rows go: `ReleaseGoneDraws` and `ReleaseOutdatedDraws`                      |
  | `DrawBins`, of the scene                                       | The same, and `DrawsPreFilter`, which takes hidden shapes out                                                                                                 |
  | `PreparedShapes`, of the scene                                 | `TransformResolveStage` for the shape and its place, and the writers of `DrawRows` and `DrawBins` for its draws                                               |
  | `LightRows`, `ActiveLights` and `PreparedLights`, of the scene | `LightResolveStage`                                                                                                                                           |
  | `ChangedShapes`, of the scene                                  | The stages that find or make a change                                                                                                                         |
  | `LodInputs`, of the scene                                      | `UpdateLodInputs`, after `TransformResolveStage`                                                                                                              |
  | `ShownLods`, of a view                                         | `ChooseLods`. `MeshResolver` goes back to the last LOD where the mesh of the new one is missing                                                               |
  | `ViewDraws`, of a view                                         | `SortTransparent`                                                                                                                                             |
  | `ShadowedLocalLights`, of the scene                            | `UpdateShadowedLocalLights`                                                                                                                                   |
  | `ViewLocalShadows`, of a view                                  | `ChooseMaps` for which map it has, and `DrawOutdatedMaps` for what is in it. `MarkOutdatedLocalShadows` and `FollowLods` only say what does not suit any more |
  | `LocalShadowTables`, of a view                                 | They write themselves, from the two above                                                                                                                     |

- **One direction.** A writer reads the scene and what was written before it,
  and never what comes after it. What was there before comes in as what the last
  run left.
- **One place to look.** Whoever draws finds the rows and the lists of shapes
  and draws through `RenderContext`, as the rest of the state of a frame and of
  a view. The rows are there once in memory, and `PreparedSceneFrame` points to
  them. Those of lights are published by their owner, the lighting service.
  Nothing is copied for a view.
- **The scene** does not know the renderer. It only counts the revisions of its
  things.
- **Who writes** does not know who reads. So how shadows are made can change, or
  a pass can be added, without a change of the rows.

### What belongs to whom

| Of the scene, shared by all views                                                                                     | Of one view                                                                                       |
| --------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| Rows of shapes, with their places                                                                                     | The LOD that it shows of each shape                                                               |
| Rows of draws, for the LODs that a view has shown, and the bins with all of them                                      | The order of its transparent draws                                                                |
| Rows of lights, and the list of active ones                                                                           | Which lights reach into its picture, and its light grid                                           |
| Shadow maps of lights: one for each resolution, and for the LODs that the casters are shown at, as a view asks for it | The resolution and the strength that it wants for the shadow of a light, and so which map it uses |
|                                                                                                                       | Shadow maps of directional lights, because their parts follow the camera                          |
|                                                                                                                       | What was hidden from it in the last frame                                                         |

Two views of the harbour. Both read what is of the scene, and each has the rest
for itself:

```mermaid
flowchart TB
  subgraph sc["Of the scene, there once"]
    direction LR
    r1["Rows of<br/>shapes"]:::gpu ~~~ r2["Rows of<br/>draws"]:::gpu ~~~ r6["Bins of<br/>draws"]:::both ~~~ r3["Rows of<br/>lights"]:::gpu ~~~ r4["List of<br/>active lights"]:::both ~~~ r5["Shadow maps<br/>of lights"]:::gpu
  end
  subgraph a["Of view 1, near"]
    direction TB
    a1["LODs that<br/>it shows"]:::both ~~~ a2["Order of its<br/>transparent<br/>draws"]:::both ~~~ a3["Its grid<br/>of lights"]:::gpu ~~~ a4["Its shadow maps of<br/>directional lights"]:::gpu ~~~ a5["What was<br/>hidden from it"]:::gpu
  end
  subgraph b["Of view 2, far"]
    direction TB
    b1["LODs that<br/>it shows"]:::both ~~~ b2["Order of its<br/>transparent<br/>draws"]:::both ~~~ b3["Its grid<br/>of lights"]:::gpu ~~~ b4["Its shadow maps of<br/>directional lights"]:::gpu ~~~ b5["What was<br/>hidden from it"]:::gpu
  end
  sc --> a
  sc --> b

  classDef gpu stroke:#1f9d55,stroke-width:3px
  classDef both stroke:#2563eb,stroke-width:3px
```

The border says where a thing is: green on the GPU, and blue on both, made on
the CPU and sent when it changes. Rows have their small CPU part beside them.

What is of the scene changes with the scene. What is of a view changes with the
camera, or with the scene. For now, the GPU makes the light grid of a view and
its shadow maps of directional lights anew for each picture. This is a choice of
the lighting and shadow services, and the rows do not depend on it: a service
can later keep them over several frames, for example the shadow maps of what is
far away.

### One mechanism for each question

Nexus answers who, with an
[index pool](../../../src/Oxygen/Nexus/Docs/index-pool.md) that it gets for
this. Upload answers when. What it lacks is added there, so that materials have
it too:

```mermaid
flowchart LR
  who["Who?<br/>Nexus"] --> mat["Materials"]
  who --> rows["Rows of<br/>shapes, draws,<br/>lights"]
  what["What?<br/>Revisions"] --> rows
  mat --> buffer["Persistent<br/>buffer of<br/>upload"]
  rows --> buffer
  buffer -->|when: order of the queue| card["GPU"]
```

| Question | Taken as it is                                                                                                                                                  | Changed, for all its users                                                                                                                     | New                                                       |
| -------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------- |
| Who?     | [`IndexPool`](../../../src/Oxygen/Nexus/Docs/index-pool.md) and `VersionedIndex` of Nexus, for each kind of row of each scene, as materials and meshes use them |                                                                                                                                                | The pool itself, in Nexus                                 |
| What?    | Revisions of shapes and lights, which the scene counts                                                                                                          | The revisions of meshes and textures get types of their own. Materials get a revision, which changes with their values and with their textures |                                                           |
| When?    | The staging memory of upload                                                                                                                                    | `PersistentStructuredBuffer`, which materials use already. It grows on the queue, and a shader can write it                                    | `RowWritePass`, which writes changed rows to their places |

Nexus is made for this: something has an index, others remember it, and it may
stand for something else only when nobody can use it for the old one any more.
It does not matter that the index is of a row and not of a descriptor. So when
the thing of a row is gone, its index waits, like that of a material, until the
frames that may use it are done. For the data alone this would not be needed,
since the order of the queue protects it. But an index can also come back from
the GPU later, as with what was picked, and one rule for all is easier to trust
than an exception.

**The contract of a row.** A shader gets a bare index into a table. It cannot
ask whose it is, whether it is old, or whether its data has arrived. So an index
must be true before it leaves the CPU, where nodes, assets, handles and the
graphics API are known.

The writer of the rows allocates the index. Nexus defines its life: when it is
live, when it is retired, and when it may be used again. So a shader, which sees
only the index, can rely on it, and the CPU can always tell whose it is. The
revisions say that the row is up to date, and upload that it is there before it
is read.

On the CPU, whoever remembers an index while its writer may release it keeps the
handle. The bare index is enough where this cannot happen: while the scene is
being drawn, in a row that is released together with the one it points to, and
in a bin or a list, which a draw leaves when it goes. The GPU never gets a
generation. What it keeps itself at an index, as what was hidden from a view, is
only a guess, and it has to give the right picture when the guess is about
another thing. For what is hidden, the second of the
[two tests](../occlusion.md#44-phase-2) sees to that in the same frame.

This is the life of an index, the same as that of a descriptor:

```mermaid
stateDiagram-v2
  direction LR
  Free --> Live: allocated by its writer
  Live --> Retired: released by its writer
  Retired --> Free: frames in flight are done
```

| Rule                                                                                                       | Who keeps it                                                                           |
| ---------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| The writer gets only an index that is free, with a handle that has its generation                          | The writers of `ShapeRows`, `DrawRows` and `LightRows`. Nexus gives out only free ones |
| A row is written before its index is in any list, and sent before the first pass that reads it             | The same three, which are done before the first view is drawn                          |
| When its thing is gone, the handle is refused at once, and no list that is made from then on has the index | The same three                                                                         |
| A retired row is not written. Work that was recorded before still finds in it what it expects              | The writer, since nobody else can write these rows                                     |
| The index is free again when the frames in flight are done, and its next life has another generation       | Nexus                                                                                  |
| Whoever remembers an index for the next frame remembers the handle, and asks whether it is still the same  | The view, for what it knows of shapes, draws and lights                                |

**The compiler helps.** Each kind of index is a type of its own, as
[the indices of lights](../../../src/Oxygen/Vortex/Types/LightingIndices.h)
already are. These mistakes do not compile:

| Mistake                                                                       | Why it does not compile                                                                                                                                                          |
| ----------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| To look up a light with the index of a draw                                   | `DrawIndex` and `LocalLightIndex` are two types, and each buffer takes only its own                                                                                              |
| To compare the look of a shape with a revision of its place, or of a mesh     | Each revision has its own type                                                                                                                                                   |
| To release a row, or to ask whether it is still the same, with its bare index | `Release` and `IsHandleCurrent` take a handle, with the generation                                                                                                               |
| To change a row and forget to send it                                         | There is no row on the CPU that could be changed. A writer can only put one into a batch, and the batch is what is sent                                                          |
| To write the rows of another writer                                           | A stage gets only its own data to write, and all other data only to read                                                                                                         |
| To change a shape or a light and forget its revision                          | It can only be changed through the scene, with [a key that nobody else can make](../../runtime/scene-changes.md#only-through-the-scene). The scene notes each change, and counts |

### A frame with two views

The [order of a frame](../../engine/frame.md) stays as it is. The scene is
updated once, after everything that may change it. The renderer then prepares
all views, and only then draws one after the other. So every draw that a view
needs is there before the first one is drawn:

```mermaid
flowchart TB
  subgraph s["Once, for the scene"]
    direction LR
    u["Scene:<br/>update"] --> r["ShapeRows,<br/>LightRows"]
  end
  subgraph p["For view 1, then for view 2"]
    direction LR
    v["LODs that<br/>it shows"] --> d["DrawRows:<br/>what is<br/>missing"] --> l["ViewDraws:<br/>its lists"]
  end
  subgraph o["Once, after the last view"]
    direction LR
    q["Write the<br/>changed rows"] --> g["Grid of lights<br/>of each view"] --> h["Shadows:<br/>which maps are<br/>still good"]
  end
  subgraph a["Draw view 1"]
    direction LR
    a2["Depth"] --> a3["Maps that it<br/>is the first<br/>to need"] --> a4["Surfaces,<br/>lighting, rest"]
  end
  subgraph b["Draw view 2"]
    direction LR
    b2["Depth"] --> b3["Maps that it<br/>is the first<br/>to need"] --> b4["Surfaces,<br/>lighting, rest"]
  end
  s --> p --> o --> a --> b
```

All of this is one step, `SceneRenderer::PrimePreparedViews`. When a view is
drawn, it only reads what is there. When the lights cannot be made ready, each
view that uses lighting is refused, and says why.

A third view is prepared and drawn like the other two. It adds draws only for a
LOD that no view had shown. The lists of the views before it stay right, because
no row that they point to changes its index. A shadow map that is no longer good
is drawn when the first view needs it. The next view that asks for the same one
finds it there.

### A frame with two scenes

A frame can draw more than one scene, such as the harbour in two windows and a
preview of a crane. Each scene has its own rows, and its own `PreparedShapes`:

```mermaid
flowchart LR
  h["Harbour"] --> hr["Rows and<br/>shadow maps of<br/>the harbour"]
  hr --> h1["View 1"]
  hr --> h2["View 2"]
  p["Crane"] --> pr["Rows and<br/>shadow maps of<br/>the crane"]
  pr --> p1["View 3,<br/>the preview"]
```

The same scene can also be drawn twice in a frame, by its own windows and by a
preview that shows it from elsewhere. It has one set of rows for both. Each
time, the scene is updated and compared again, because somebody may have changed
it in between. When nobody did, this finds nothing and sends nothing. When
somebody did, the views of the first time have already recorded their work, and
still read the rows as they were.

**A scene that is not drawn costs nothing, and loses nothing.** The player goes
into a cave and turns around at once. When the harbour is drawn again, its rows
and its shadow maps are there. Only the author of the game knows whether a scene
is still wanted: whoever keeps it keeps all of this, and whoever lets it go
frees all of this. Only when the memory for shadows runs out, the shadow maps of
scenes that are not drawn go first. They are drawn once more when their scene
comes back.

**When a scene ends**, nobody tells the renderer. For each scene that was drawn,
it keeps a reference that does not keep the scene alive. At the start of each
frame it looks whether the scene is still there. If not, it releases all rows,
lists and shadow maps of this scene, and the GPU memory goes when the frames in
flight are done (S13). A new scene at the same address is not taken for the old
one, since each has an id of its own.

### Revisions

**Promise.** After the update of the scene, a thing with the same revisions is
the same in all that the renderer reads from it.

- **The scene counts in its update.**
  [Scene changes](../../runtime/scene-changes.md#update) says when the look of a
  shape, its place, where it starts anew, and a light get the next number. It
  counts what came out differently, also because of a node above, and not what
  was tried.
- **Each scene has counters of its own**, one for each kind. No scene gives a
  number twice. When a thing is exchanged for another, on the same node or at
  the same index, the new one is seen as changed (S7). Two scenes can give the
  same number, but nobody compares across scenes, since each has its own rows.
- **There is one more number for all of a kind.** When it is the one of the last
  time, the single ones are not compared.
- **Meshes, textures and materials** are counted by
  [their residency](handling-changes.md#in-the-renderer).

[Handling changes](handling-changes.md) tells how a change is found by them, and
how it gets to the GPU.

### Who sees what changed

Each writer finds out for itself what changed of the things that it writes. For
this it has the revisions from which each row was made. They are not in the
rows, which are for the readers: for shapes and draws they are in
`PreparedShapes`, and for lights in the lighting service.

**Promise.** When a writer is done, each of its rows is as if it had been made
from nothing now. It only reads the scene.

When the number for all of a kind is new, it goes over the list that the scene
has of this kind, or over what the stage before it passes on, and compares:

| It finds                | It does                                      |
| ----------------------- | -------------------------------------------- |
| The same revisions      | Nothing                                      |
| Another revision        | Writes the row again                         |
| A thing without a row   | Allocates a row and writes it                |
| A row without its thing | Releases it. Its thing was not met this time |

- The index of its row is kept there too, with each thing. So nobody searches.
- Beside the rows, the writers of shapes leave in
  [`ChangedShapes`](handling-changes.md#telling-others) which are new, different
  or gone, with the sphere that their shadows had before and have now.
- **A shape that is hidden** keeps its rows, and its draws are taken out of
  [the bins](#drawbins). When it is shown again, they are put back. A light that
  is off or hidden [keeps its row](#lightrows) in the same way.

### The indices of rows

All who write rows need free indices, and get them from an
[`IndexPool`](../../../src/Oxygen/Nexus/Docs/index-pool.md) of Nexus. There is
one for each kind of row of each scene that was drawn. It goes with its scene
(S12, S13).

- An index that it gives out stands for one row only, until the writer releases
  it and the frames in flight are done.
- A writer allocates an index when it makes a row, and releases it with the row.
- Whoever remembers something about an index for longer remembers the generation
  too. When it is another one, the memory is of another thing, and does not
  count. Only a guess needs none.
- A generation is only worth its place when somebody asks for it. This one does,
  and searched by node before:

  | Index of | Remembered from frame to frame      |
  | -------- | ----------------------------------- |
  | A shape  | By each view: the LOD that it shows |

- The handles are only compared when a row was made or removed.
- For shadows, the light itself is remembered, and not its generation. Whatever
  has another place, range or cone now gets another map, be it the same light or
  a new one at its index.

### PersistentStructuredBuffer

An array in video memory that can grow. Rows and lists are in such arrays. It
does not know what is in them. It is the sibling of
[TransientStructuredBuffer](../../../src/Oxygen/Vortex/Upload/TransientStructuredBuffer.h),
which is for data that is new in each frame.

**Promise.** After something was written to it, all that is recorded later on
the queue reads the array as it is now, and what was recorded before reads it as
it was. When nothing changed, nothing is sent. When it cannot be written or
cannot grow, it stays as it was, and no view of the scene is drawn this time, as
when the preparation of a scene fails. The next time
[tries again](handling-changes.md#when-it-fails). So no pass ever reads a row
that did not arrive.

The GPU is often still busy with the last frame when the next one is sent. Both
go through one queue, in order:

```mermaid
sequenceDiagram
  participant P as CPU
  participant Q as Queue
  participant C as GPU
  P->>Q: frame 1: draw
  Q->>C: draw frame 1
  Note over P: row 40 changes
  P->>Q: frame 2: write row 40, draw
  Note over C: still draws frame 1,<br/>with the old row 40
  Note over C: frame 1<br/>is done
  Q->>C: write row 40
  Q->>C: draw frame 2
  Note over C: with the new row 40
```

When it grows, there is a new buffer, a copy on the queue, and the old one goes
when the GPU has finished with it. It does not allocate indices, since Nexus
does this. Shaders can write it, as words of 32 bits, so one shader writes rows
of all kinds. There is no copy of the array on the CPU, and so nothing in it has
to be marked.

[`RowWritePass`](handling-changes.md#rowwritepass) writes it, with one batch for
each kind of data:

| What                                                                | Asked for by                 |
| ------------------------------------------------------------------- | ---------------------------- |
| Rows of shapes, draws and materials, the bins, the lists of views   | `PreparedScene::SendChanges` |
| Rows of lights, the list of active ones                             | `SceneLocalLights`           |
| The shadow references of a view, and the records of its shadow maps | `ShadowService`              |

Places with their last places and normals, the records of draws, and lights each
have one such array. So has each bin of draws. So have the lists, and so have
the two arrays of materials.

### Textures, materials and meshes

The rows point to them, so they have to be on the GPU before a draw is made. For
each of the three there is one class that does all of this: it knows them apart,
gives out handles, sends them, follows the upload, and evicts them. The one for
textures also starts the load.

**Who follows an upload.** `UploadCoordinator` copies, and says with a ticket
when a copy is done. What this means is known only to the one who asked for it,
and it differs:

|                                | Textures                                                                                | Materials                          | Meshes                                      |
| ------------------------------ | --------------------------------------------------------------------------------------- | ---------------------------------- | ------------------------------------------- |
| Queue                          | Transfer                                                                                | Graphics                           | Transfer                                    |
| Can be read                    | When its ticket is done                                                                 | At once, by the order of the queue | When the tickets of all its pieces are done |
| Shown until then               | White, and in a material [what fits](#what-a-material-shows-until-its-texture-is-there) | What was there before              | Nothing                                     |
| The upload fails               | The error texture                                                                       | It stays marked, and is sent again | It is sent again in the next frame          |
| The load fails                 | The error texture                                                                       |                                    |                                             |
| Replaced or evicted on its way | The result is ignored: another generation                                               |                                    | The result is ignored: another attempt      |

So whoever asks for an upload keeps its ticket and decides. What two of them
have in common is to go over the open tickets, skip those that are out of date,
and ask for the result: about 20 lines, with other decisions in between. This
stays where it is, and there is no class for uploading beside the coordinator.

**They are not taken apart.** To know a mesh, to send it and to evict it is one
life. When it is evicted, its handle is released, its ticket is dropped and its
buffers go, in one step. In two classes, each would have half of this state, and
have to tell the other.

**What changes** is how many there are, where they are, and what they are
called:

| Before                                                                                 | From now on               | Its data            |
| -------------------------------------------------------------------------------------- | ------------------------- | ------------------- |
| `TextureBinder`, three times: in `InitViewsModule`, in post-processing and for the sky | `TextureResidency`, once  | `ResidentTextures`  |
| `MaterialBinder`, in `InitViewsModule`                                                 | `MaterialResidency`, once | `ResidentMaterials` |
| `GeometryUploader`, in `InitViewsModule`                                               | `GeometryResidency`, once | `ResidentMeshes`    |

- **They are in Renderer Core**, since all views, scenes and services share
  them.
- **Each is the only writer of its data**, as for the rows. Everybody can read
  there the index for shaders, the revision, and whether a thing is on its way,
  ready or failed.
- **At the start of a frame**, the renderer lets each of them take away what
  nobody needs any more and show what has arrived: textures first, then
  materials, which read the revisions of the textures, then meshes.
- **Only `TextureResidency` starts loads.** The asset loader joins requests for
  the same texture, so three callers do not load it three times. Before, each of
  the three sent its own copy to the GPU, under an index of its own, had its own
  placeholders, and sent up to 128 MB in a frame without knowing of the others.
- **`PostProcessService` and `EnvironmentLightingService`** have nothing of this
  any more. They ask for a texture and hold it while they use it, for the
  metering mask and for the cube map of the sky.
- **Who uses a texture holds it**, and so does each material. A texture leaves
  the GPU when the asset loader has given it up and nobody holds it. While
  somebody does, it is the same, under the same index.
- **Some textures count as given up from the start**, since the loader never
  says so for them: those that it could not load, and those that found no room
  in its cache. A texture that failed stays failed while somebody holds it, so
  it is not loaded again in each frame. Who asks for it later gets another try.
- **Textures are sent once in each frame**, up to the limit, as they come from
  the loader. This does not depend on who asked for them in this frame.
- **A material and a mesh leave the GPU** when the asset loader no longer has
  their asset, and nobody holds it. The loader never has what a script or a
  program has made, so there only the second part counts. The residency itself
  holds none of them, since the loader never evicts what somebody holds. It has
  a mesh only until all of it is sent.
- **Two materials are one** when all that shaders read of them is exactly the
  same: each value, bit by bit, and each texture. They then have one handle, and
  it stays until the last of their assets is gone. A material with an impossible
  value, such as a roughness of 2, gets none, and is not drawn. The log says so
  once.
- **A mesh is known by its geometry asset and its LOD**, and never compared by
  its content. When the same LOD of the same asset is another object, it was
  loaded anew, and takes the place of the old one.
- **Meshes are sent in pieces**, up to 128 MB for all of them in one frame. So
  the memory for sending does not grow with the mesh. A mesh is drawn when all
  its pieces are there. The only limits left are the 4 GB that the format has
  for a buffer, and what the graphics card refuses.
- **A mesh that cannot be drawn is looked at once**: one with a position that is
  no number, or one for which the card has no room. It counts as failed, with
  one error in the log, until another mesh takes its place. All others are drawn
  as if it were not there.
- **What stays in memory is decided by the asset loader**, and not here. It
  [evicts only what nobody uses or pins](../../../src/Oxygen/Content/Docs/eviction-and-residency.md#r1-content-publishes-eviction-events),
  and a shape uses its geometry as long as it has it. A residency only hears of
  it.
- **Rows and lists** need no ticket, since they go through the graphics queue.
  They are written together after the last view, by
  `PreparedScene::SendChanges`, which also looks at the result. If this fails,
  the scene is not drawn this time, and the next run makes them again.

- **What they have can be asked**: how many are ready, on their way or failed,
  the memory that they take, and how many came, went and were sent since the
  start. It is the same `ResidencyStats` for all three, and for the rows of
  shapes, draws and lights. The console command `vtx.residency.stats` shows it,
  with the memory of lighting and shadows, and gives it to programs as data.

#### What a material shows until its texture is there

White is right for a picture. In other slots it would be a wrong value, which is
seen for some frames each time that something is loaded:

| The texture is              | Base color        | Normal, metalness, roughness, occlusion | Emission          |
| --------------------------- | ----------------- | --------------------------------------- | ----------------- |
| Absent                      | White             | The plain value                         | White             |
| On its way                  | White             | The plain value                         | No light          |
| There                       | The texture       | The texture                             | The texture       |
| Not to be had, or not in 2D | The error texture | The error texture                       | The error texture |

- **White multiplies**, so with it a surface has the plain color of its
  material, and the plain strength of its light.
- **A surface does not glow while its emission is on its way.** Most of such a
  texture is black, and with white all of it would shine for a moment.
- **Shaders read a 2D texture in each slot**, so a cube there is an error of the
  content. The log names the material and the slot.
- **The default material** samples no texture, and asks for none.

### Scene preparation

It stays a pipeline, with its three phases and its stages. Each stage takes what
the one before it made, and passes on what it made of it. Two things are new:
results stay from frame to frame, and **a shape becomes an item of the pipeline
only when something of it has to be made**. Before that, its revisions are
compared, in one loop over the shapes. An item has a copy of the matrix, shared
pointers to the geometry and the mesh, and lists of its parts. To make one for
each shape and view costs far more than all that is left to do:

| For each view               | 4,000 shapes | 100,000 shapes |
| --------------------------- | ------------ | -------------- |
| Compare the revisions       | 1.2 µs       | 57 µs          |
| Make an item for each shape | 141 µs       | 7,800 µs       |

These times are of a program with only these loops, on the machine of the
maintainer. For this, scene preparation has one record for each shape of a
scene, in `PreparedShapes`:

| In the record                                                                                                                                 | What it is for                                                                  |
| --------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------- |
| The handle of its row in `ShapeRows`                                                                                                          | To find the row again, and to release it when the shape is gone                 |
| The revisions of the place and of the start from which this row was made                                                                      | To see that the shape moved, or was teleported                                  |
| For each LOD that has draws: their rows in `DrawRows`                                                                                         | To give them to a view that shows this LOD, to change them, and to release them |
| For each of these LODs: the revision of the look, and the handles and revisions of the mesh and the materials, from which its draws were made | To see that the draws are no longer right                                       |

It is one record, because its parts are only right together: rows without what
they were made from cannot be compared, and what they were made from says
nothing without the rows. It is there as long as the shape, however long ago its
draws were made.

A record whose shape is gone enters a run too, so that its rows are released,
and then goes itself. After each run, the records are brought up to date with
the rows that are there now. So what was made for one view is not made again for
the next view, and what could not be made is tried again.

| Stage                                     | Its job                                                                                                                                                          | How often                                                                                              |
| ----------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| `ExtractionPreFilter`                     | Compares the revisions of the shapes, and passes on only those of which something has to be made                                                                 | Once for the scene                                                                                     |
| `DeformationPreFilter`                    | Finds the shapes whose vertices something moves, as a material does for a plant in the wind, and those that came to rest                                         | Once for the scene                                                                                     |
| `TransformResolveStage`                   | Resolves the place of a shape. Makes the changed rows of `ShapeRows`, also of shapes that have stopped                                                           | Once for the scene                                                                                     |
| `UpdateLodInputs`                         | Writes what the choice of the LODs reads of these shapes                                                                                                         | Once for the scene                                                                                     |
| `ReleaseGoneDraws`                        | Lets go the draws of shapes that are gone                                                                                                                        | Once for the scene                                                                                     |
| `DrawsPreFilter`                          | Finds the draws that are no longer right, and takes those of hidden shapes out of their bins                                                                     | Once for the scene. It compares the shapes that changed, and all of them when a mesh or a material did |
| `ChooseLods`                              | Chooses the LODs that a view shows, for [all shapes in one loop](#choosing-the-lods)                                                                             | For each view                                                                                          |
| `MeshResolver`                            | Finds the mesh of a LOD that was chosen and has no draws yet. When it is not there, it asks for it and for its materials, and the view goes on with the last LOD | For each view, only for shapes whose draws are missing                                                 |
| `SubMeshVisibilityFilter`                 | Takes the parts that are not hidden. Whether the camera sees them is for the GPU to find out                                                                     | For these shapes                                                                                       |
| `EmitPerVisibleSubmesh`                   | Asks for the material of a part, writes its rows, and puts them into their bins. A part that has rows keeps them                                                 | For these shapes                                                                                       |
| `SortTransparent`                         | Puts the transparent draws of a view in order                                                                                                                    | For each view                                                                                          |
| `GeometryResidency::EnsureFrameResources` | Sends the meshes that somebody asked for                                                                                                                         | Once, after the last view                                                                              |
| `ReleaseOutdatedDraws`                    | Lets go the draws that are not right, and that no view has made again                                                                                            | Once, after the last view                                                                              |
| `PreparedScene::SendChanges`              | Writes the changed rows of places and draws, and the entries of lists that changed, to the GPU with `RowWritePass`                                               | Once, after the last view                                                                              |

- Each stage gets only the data that it needs, only to read, and can write only
  what comes out of it. The [diagram](#each-fact-in-one-place) shows which.
- **A mesh, a material or a texture** is asked for by a stage, which gets its
  handle. How they come to the GPU is told
  [above](#textures-materials-and-meshes).
- The rows, the lists and `PreparedShapes` are in `PreparedScene`, of which
  `InitViewsModule` has one for each scene. Nobody but scene preparation sees
  `PreparedShapes`.
- The stages are in `SceneStages.h` and `ViewStages.h`, for the two runs.

**One byte is there twice.** Whether a shape needs draws at the LOD that a view
shows is asked for each shape, for each view and in each frame, also when
nothing changes. The answer is in the record of the shape. But to read all
records means to read memory in many places, for a question that is nearly
always answered with no. So `PreparedShapes` also has one byte for each shape,
with a bit for each LOD, in one array. A record can only be changed through
`PreparedShapes::Change`, which writes the byte too, so that the two always say
the same.

### Choosing the LODs

For each view and each shape, one LOD is shown. Which one follows from how far
the shape is, and this changes with each step of the camera. So it is worked out
anew for all shapes in each frame. There is no list of shapes that have LODs,
and no test whether something moved: a shape with one LOD goes through the same
loop as all others.

**The data.** `LodInputs` has one array for each number, and the index in all of
them is `ShapeIndex`:

| Array                              | What it has                                                                                                                   |
| ---------------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| `center_x`, `center_y`, `center_z` | The middle of the shape in the world                                                                                          |
| `coarser_beyond[k]`                | From LOD `k` to the next coarser one: from this distance on, squared                                                          |
| `finer_within[k]`                  | Back to LOD `k`: within this distance, squared. It is less than the one above, so that a shape at the border does not flicker |
| `by_size`                          | 1 when the distances grow with the resolution of the view, as with a policy by screen size, else 0                            |

The numbers of a shape are written when its place or its look is new. All
distances are counted in the size of the whole shape, and not in the one of the
LOD that is shown. So a border stays where it is when the LOD changes.

`k` goes from 0 to 6, since a geometry has at most
[8 LODs](../../../src/Oxygen/Data/GeometryAsset.h). Where a shape has no further
LOD, `coarser_beyond` is infinite. A fixed LOD is written with 0 and infinite.
So each policy becomes the same numbers, and the loop knows no policies. The
scene makes them, with `MakeLodBorders`, because the policies are its own.

Each view has `ShownLods`: one byte for each shape, at the same index.
`ChooseLods` writes them.

**The loop.** For each shape, with `d` the squared distance to the camera,
divided by the square of the focal length where `by_size` is 1:

```text
lod = 0
for k in 0..6:
    border = k < shown ? finer_within[k] : coarser_beyond[k]
    lod += d >= border ? 1 : 0
```

A camera that jumps over several borders gets the LOD for where it is now, since
each border counts for itself. A shape that a view has not shown yet starts at
LOD 0.

The loop has no branch and no pointer, so the compiler makes SIMD code of it,
and nobody writes any by hand. For that, the code compares with both borders,
since the compiler gives up on a choice between two. With 8 LODs, it takes 8 µs
for 4,000 shapes and 0.2 ms for 100,000, on one thread. When this is too much
one day, it is cut into parts for several threads, since no shape depends on
another.

**What follows.** Where the result is not the byte in `ShownLods`:

1. When the mesh of the new LOD is not there, it is asked for, and the byte
   stays (S8). So the view goes on with the last LOD, as long as the mesh of
   that one is there. When it is not, as with a new shape, there is nothing to
   go on with, and the byte is written.
2. Otherwise the byte is written. When this LOD has no draws yet, the shape
   becomes an item of the pipeline, and they are made.

`ShownLods` is on the GPU too, for the culling shader, and the bytes that
changed go there. All LODs that have draws are in the [bins](#drawbins), and the
culling shader leaves out a draw whose LOD is not the one that its view shows.
It does this first, with one read, before it moves the box. So a change of LOD
writes one byte, and no list.

### ShapeRows

The places of the shapes of a scene. They have nothing of draws or cameras in
them.

| `TransformResolveStage` finds | It writes                                 |
| ----------------------------- | ----------------------------------------- |
| A new shape                   | A new row                                 |
| Another place                 | The place, the last place and the normals |
| A row without its shape       | Nothing in the row. It releases it        |
| The first move of a shape     | That it has moved, which stays for good   |

- **The last place** is kept beside the new one, for motion in the picture. It
  is on the GPU, which takes the old place as the last one when it writes the
  new one. In the next frame, a shape that has stopped gets its place as the
  last one (S3). [Handling changes](handling-changes.md#the-last-place) has all
  cases. A shape that is new, or was teleported, or moved while its scene was
  not drawn, has no motion: its last place is its place.

  The crate moves from A to B in frame 2, and then stands still. Only frame 2
  has a motion, because only there the two places differ:

  ```mermaid
  flowchart LR
    f1["Frame 1<br/>place A<br/>last place A<br/>not written"] --> f2["Frame 2<br/>place B<br/>last place A<br/>written"] --> f3["Frame 3<br/>place B<br/>last place B<br/>written"] --> f4["Frame 4<br/>place B<br/>last place B<br/>not written"]
  ```

### DrawRows

The draws of the shapes of a scene, for the LODs that a view has shown. They
have nothing of a camera in them, and the same shape always gives the same
draws.

A draw is made when a view shows a LOD that has none yet. A LOD that was never
chosen for a view has no rows, and its mesh is not sent. The draws of a LOD stay
until the shape changes its look or is gone, so a view that goes back and forth
makes nothing again.

| What the stages find                                                                     | It writes                                                                                                                                                                                        |
| ---------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| A LOD that is shown and has no draws                                                     | New rows                                                                                                                                                                                         |
| The shape became its own mirror image, or stops being it                                 | The rows of its draws, which go to another bin: they need another pipeline. Any other new place of the shape writes nothing here                                                                 |
| Another look of the shape                                                                | The rows of the parts that it still has, at the indices that they have. A draw that needs another pipeline goes to another bin. New rows for new parts. It releases those of parts that are gone |
| Another [effect](../object-effects/README.md#one-record-for-each) on one of its surfaces | Mostly not the row, but the record of the effect that it names                                                                                                                                   |
| Draws whose shape is gone                                                                | Nothing in the rows. It releases them                                                                                                                                                            |

- **After the last view, each draw is right.** When a shape looks different, the
  LODs that a view shows are made again. Those that no view shows are let go,
  and are made when one does.
- **A part keeps its index while it is there**, whatever it looks like. The
  order of the queue protects its row, as it protects a place. What a view
  remembers of it, whether it was hidden, is only a guess for the first of two
  tests. The second one finds out when the new look can be seen where the old
  one was not.
- **Meshes and materials** can change without the shape, and also behind a
  handle that stays the same: a mesh is loaded again, or the texture of a leaf
  with holes arrives, and its shadow gets another outline. So `PreparedShapes`
  has the handles and the revisions of both. `GeometryResidency` and
  `MaterialResidency` each have one more revision for all that they have. Only
  when this one changed, those of the draws are compared. When the mesh, a
  handle, or the kind of the material differs, such as opaque or with holes, the
  draws of the shape are made again. When only the material has other values or
  textures, the draws stay, since the material has a buffer of its own, and the
  shape only counts as changed for the shadows (S8, S9).

### DrawBins

All draws of the scene, by the pipeline that they need.

**What a sort is for.** It can do three things, and each was looked at by
itself:

1. **To draw with few commands.** The GPU draws from lists that it makes itself.
   The CPU gives it one command for each run of neighbours with the same
   pipeline. Materials, meshes and textures play no part in this: shaders find
   them by index, so they are no state of the command list. The pipeline of a
   mesh is only different when the material has holes, is seen from both sides,
   or the shape is its mirror image. These are 8.
2. **To draw what is near first**, so that the GPU can skip pixels that lie
   behind it. The depth pass and the pass for contact shadows were sorted this
   way before.
3. **To mix transparent surfaces right**, from far to near. Only this is needed
   for a correct picture, and [`ViewDraws`](#viewdraws) does it.

The second works against the first: sorted by distance, neighbours seldom have
the same pipeline. Measured in the player in 2560 × 1440, on a Radeon RX 9070
XT, for the two passes together:

| Scene                                    | Draws | Runs: near first | Runs: by pipeline | GPU: near first | GPU: by pipeline |
| ---------------------------------------- | ----- | ---------------- | ----------------- | --------------- | ---------------- |
| The city, all with one pipeline          | 1,933 | 1                | 1                 | 0.56 ms         | 0.56 ms          |
| The city, with all 8 mixed               | 1,933 | 1,199            | 8                 | 1.13 ms         | 0.58 ms          |
| 25 walls of boxes, one behind the other  | 3,604 | 417              | 8                 | 0.82 ms         | 0.80 ms          |
| The same, and hidden draws are drawn too | 3,604 | 417              | 8                 | 0.84 ms         | 0.94 ms          |
| 25 walls full of holes from a texture    | 3,604 | 243              | 4                 | 1.24 ms         | 1.45 ms          |

- **Runs decide.** In the mixed city, a whole frame takes 20.3 ms with 1,199
  runs, and 12.9 ms with 8. Most of it is the CPU, which sets a pipeline and
  gives a command for each run, in each pass.
- **Near first gives next to nothing**, because the GPU has already left out
  what is [hidden](../occlusion.md). Only the walls with holes gain from it,
  since nothing is hidden behind them: 0.21 of 7.8 ms on the GPU. The sort takes
  0.13 ms more on the CPU there, for each view and in each frame, and this grows
  with the scene.
- **By pipeline and then by distance** takes the same time on the CPU, and gains
  only 0.08 ms in the walls with holes.

So opaque draws are grouped by pipeline, and not sorted.

**The data.** One bin for each of the 8. A bin is an array of `DrawIndex`
without gaps. For each draw, an array with `DrawIndex` as its index says in
which bin it is, and where:

```mermaid
flowchart LR
  places["PlaceInBin<br/>40: bin 0, slot 2<br/>41: bin 0, slot 3"] --> bin["Bin 0<br/>12, 7, 40, 41"]
```

This is a sparse set, once for each bin. It is made of `std::vector` and of
[EnumIndexedArray](../../../src/Oxygen/Base/EnumIndexedArray.h), and needs no
container of its own.

| To                  | Do                                                                                     | Written on the GPU |
| ------------------- | -------------------------------------------------------------------------------------- | ------------------ |
| Put a draw in       | Add it at the end of its bin, and note where it is                                     | 1 entry            |
| Take one out        | Put the last one of the bin into its slot, note its new slot, and make the bin shorter | 1 entry            |
| Change its pipeline | Take it out of one, and put it into the other                                          | 2 entries          |
| Hide a shape        | Take its draws out. Their rows stay                                                    | 1 entry for each   |

Each takes the same time, however many draws there are:

| Draws   | Sort all again | One sorted array: 1 out, 1 in | Bins: 1 out, 1 in |
| ------- | -------------- | ----------------------------- | ----------------- |
| 12,000  | 335 µs         | 1.6 µs                        | 0.002 µs          |
| 100,000 | 3,831 µs       | 12 µs                         | 0.003 µs          |
| 300,000 | 13,238 µs      | 165 µs                        | 0.003 µs          |

Each bin is a `PersistentStructuredBuffer` on the GPU, and `RowWritePass` writes
the entries that changed.

**How a pass draws.** All views and all passes read the same bins. For each bin
that has draws, the [compaction](../occlusion.md) goes over it, keeps what the
culling shader left for this view and pass, and writes the commands. Then the
CPU sets the pipeline of the bin and gives one command. So a pass has at most 8
of each, however many draws there are.

- **Bins without holes are drawn first**, and those with holes after them. The
  shader of a hole then runs for fewer pixels, and this order costs nothing.
- **What is a state of the command list belongs to the key.** When
  [virtual shadow maps](../../proposals/virtual-shadow-maps/README.md) mark in
  the depth pass what receives shadows, this is one bit more for each draw, and
  16 bins.
- **Within a bin, the order says nothing.** When a draw is taken out, the last
  one takes its slot. Where two surfaces lie exactly in each other, another one
  can be in front from then on.
- **Transparent draws are in no bin**, since their order is what counts. They
  are in [`ViewDraws`](#viewdraws).

### LightRows

The lights of a scene. They have nothing of cameras or shadow maps in them. The
[stages of the lighting service](#how-lights-are-made) write them, once each
time the scene is drawn.

The row of each light has the one record that all shaders evaluate, and the list
of active lights has the indices of these. When a light has values that cannot
be used, the service says which one and why, in each frame until the light is
corrected (S15).

- **One record.** The [record](../lighting-gpu-abi.md) is that of before, but
  the index in it is that of its row. There is no second one for the deferred
  pass. It reads the
  [clusters](../lighting-decisions.md#d7--how-lights-are-found), as all who
  shade, and draws no volume for a light.
- **The list of active lights**, `ActiveLights`, is of the scene. On the GPU,
  each view goes over it to make its grid. On the CPU, only `ShadowService` goes
  over it. It changes when a light comes, goes, or is switched. A light that is
  off keeps its row and its index. To switch it on again costs one entry in the
  list, and its row once more, since the light has another revision.
- **For the CPU**, the row also has what shadows need: how the light is
  authored, its bias, and the resolution that was asked for.
- The revision of the lights, which grid and shadows carry along to notice that
  they belong together, changes when a light does, and not with each frame. That
  a grid was really made for this picture is seen by the generation of the view.

### ViewDraws

What only a view can say of the draws: the order of those that depend on its
camera. `SortTransparent` writes it, for each view its own, and changes no row.
So views do not disturb each other.

Transparent draws are sorted from far to near, since each is mixed with what is
behind it, and any other order gives another picture. How far something is
counts along the direction in which the view looks. The new order is compared
with that of the last frame, and only what follows the first difference is sent.
When the order is still right, nothing is.

A list has no count of vertices: the GPU takes it from the row.

Nothing here looks at what is in sight. The GPU
[does that for each draw](../occlusion.md), for cameras and for lights. So
whatever casts a shadow is always there for the lights, also when the camera
does not see it.

For lights, no such list of indices is sent for a view. From the list of the
scene, the GPU sorts them into the [grid](../lighting-service.md) of the view,
and leaves out those that do not reach into its picture. All passes that shade
read this grid, so no light needs a command of its own.

### What shadows do with it

Three views look at the same light. Two are near and one is far:

```mermaid
flowchart LR
  v1["View 1, near"] -->|high| m1["Map of light 7,<br/>high resolution"]
  v2["View 2, near"] -->|high| m1
  v3["View 3, far"] -->|low| m2["Map of light 7,<br/>low resolution"]
  m1 --> l["Light 7 and<br/>the shapes in<br/>its range"]
  m2 --> l
```

The shadow map of a light has nothing of a camera in it. It is of the scene, and
all views that ask for the same one share it, as
[today](../conventional-shadow-sharing.md). Two things of a view decide which
one it asks for: the resolution that it wants, which depends on how large the
range of the light is in its picture, and at which LOD it shows the shapes that
cast into it.

A shadow map is good until

- the light has another place, direction, range or cone. The bias of a spot
  light is drawn into its map, so it counts too. A torch that flickers keeps its
  map, or
- a shape that casts shadows changed, came or went, and its sphere reached into
  the range of the light, before the change or after it.

`ShadowService` asks this once for the scene, about the shapes in
`ChangedShapes`, and the answer is for all views. When nothing changed, it asks
nothing (S11).

**How the maps are kept.** `ShadowService` has a `SceneLocalShadows` for each
scene, with the data and the stages, as scene preparation and the lighting
service have theirs:

```mermaid
flowchart TB
  subgraph in_scene["Goes in for the scene"]
    lights[("LightRows and<br/>ActiveLights")]
    changed[("ChangedShapes")]
    shapes[("ShapeRows")]
  end
  subgraph once["Once, for all views that are drawn next: Prepare"]
    update["UpdateShadowed-<br/>LocalLights"]
    touch["FindTouched-<br/>Shadows"]
    mark["MarkOutdated-<br/>LocalShadows"]
    follow["FollowLods"]
    choose["ChooseMaps"]
  end
  subgraph in_view["Goes in for each view"]
    lods[("ShownLods")]
    camera[("ResolvedView")]
  end
  subgraph kept["Is kept"]
    shadowed[("ShadowedLocal-<br/>Lights")]
    views[("ViewLocalShadows<br/>of each view")]
    tables[("LocalShadowTables<br/>of each view")]
  end
  subgraph drawing["For each view, when it is drawn: Draw"]
    draw["DrawOutdated-<br/>Maps"]
    send["RowWritePass"]
  end
  lights --> update
  update --> shadowed
  update --> touch
  changed --> touch
  touch --> mark
  mark --> views
  lods --> follow
  shapes --> follow
  follow --> views
  views --> choose
  camera --> choose
  shadowed --> choose
  choose --> views
  views --> draw
  shadowed --> draw
  draw --> views
  draw --> send
  send --> tables
```

- **`ShadowedLocalLights`** has the lights as their shadows were made from them,
  and the grid that finds those near a shape.
- **`ViewLocalShadows`** has the map that a view reads of each light, and
  whether it still suits the view. Views that want the same map have the same
  one. The map itself knows which of its sides are outdated.
- **`LocalShadowTables`** are what shaders read: which map each light has.

How the maps are then drawn, and which of them can wait, is in
[Shadow maps of lights](shadow-maps.md).

**How it finds the lights that a shape touches.** With 1,000 lights and 10,000
shapes that move, each pair would be 10 million tests. So lights are in a grid
over the ground, `LightReach`:

- The world is cut into squares of 20 m along X and Y. Height is left out, since
  a world is much wider than high. A square has the lights whose range reaches
  into it. The squares are found by a hash of their two numbers, so the world
  has no edge.
- It is two arrays: `first`, for each hash where its lights begin, and `lights`,
  all of them one after the other. They are filled by counting: first how many
  each square has, then where each begins, then the lights. Only lights that
  cast shadows are in it.
- A light that reaches into more than 64 squares is in a short list of its own,
  and is tested against each shape.
- It is made again when a light has another revision.
- For each shape in `ChangedShapes`, the squares of its old and its new sphere
  are looked up. For each light that is found, the sides of its map are found
  that the sphere touches.

| Shapes that move, and lights | Each pair, with SIMD | With the grid | To make the grid |
| ---------------------------- | -------------------- | ------------- | ---------------- |
| 10,000 and 1,000             | 546 µs               | 118 µs        | 274 µs           |
| 10,000 and 4,000             | 2,163 µs             | 354 µs        | 866 µs           |

**Two views share a map** when they want the same resolution, and show each
shape near the light at the same LOD. To find out, their LODs are compared, one
byte for each shape, and the grid finds the lights near those that differ. This
is done only when a view needs another map, and once for all lights.

A view gets another map when it wants another resolution, or shows a caster in
this range at another LOD. This
[can take some frames](shadow-maps.md#what-can-wait). The map that it leaves
stays good for the views that still use it.

Which map a view uses for which light is an array of the view, with a
`LightShadowReference` at the index of the light. How the map is read, such as
its texture, its matrices and its strength, is a record at the same index, in an
array for spot lights and one for point lights. All three are
`PersistentStructuredBuffer`s. When another light comes into the picture,
nothing of the others is sent.

Shadow maps of directional lights are of the view, since they follow its camera.
They are drawn in each frame.

### What later ways of drawing find here

One draw for 100 equal crates, or lists that the GPU makes by itself, are not
part of this design. But they start from what it leaves on the GPU, and it must
not stand in their way. Such a step changes what a command means, and no row:

```mermaid
flowchart LR
  list["List of a view<br/>12, 40, 41, 93"] --> now["Now:<br/>a command for<br/>each index"]
  list --> later["Later:<br/>a command for<br/>each run of<br/>equal draws"]
  now --> rows["The same rows"]
  later --> rows
```

For this, the design keeps these rules:

| Rule                                                                                                                                  | What it allows later                                                                                                    |
| ------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------- |
| An index says which draw or light it is, and nothing about order or neighbours. Equal draws can have any indices                      | 100 crates are drawn at once through a list of their indices. No row has to move to be beside another                   |
| All that can differ between two equal draws is in their rows, and is found at their own index, also in the pixel shader               | In one command, each crate keeps its own place, motion, shadows and selection                                           |
| Shaders get the index of what they draw from one function. Now it is the start of the command. No shader looks at the start by itself | With many instances, this function reads the index from the list. The shaders stay as they are                          |
| Hidden or not is decided and remembered for each draw, never for a group                                                              | One crate of 100 can be hidden. The GPU writes the indices of the others, and how many they are                         |
| The row of a draw says which part of which mesh it is                                                                                 | The GPU can count the equal draws of a bin and put their indices beside each other, without an order that the CPU keeps |
| What a command needs is in the row: the part of the mesh and its count of vertices                                                    | The GPU can make commands without the CPU                                                                               |
| No row and no other part relies on the order of a list. Only transparent draws need theirs                                            | The GPU can put equal draws beside each other, within a bin                                                             |
| The row of a draw says at which index its place is. Now this is the index of its shape, but no shader relies on that                  | A shape can have many places, as a wood with 1,000 equal trees                                                          |

The same holds for lights. All that is known about one is found at its index,
and the active ones are in a list on the GPU.

### Lifting a crate with a light

S2, with two views:

```mermaid
sequenceDiagram
  participant S as Scene
  participant W as Writers
  participant R as Rows
  participant H as ShadowService
  participant C as GPU
  Note over S: crate and light get<br/>new places and<br/>new revisions
  W->>S: which revisions?
  S-->>W: two are new
  W->>R: write rows<br/>3 and 7
  Note over R: one batch for<br/>each kind, written<br/>on the GPU
  H->>R: what changed?
  R-->>H: shape 3, light 7
  Note over H: once for all views:<br/>draw again map 7<br/>and those that the<br/>crate touches
  H->>C: these maps
  Note over C: both views draw<br/>with the lists<br/>they had
```

### A mesh that comes late

S8. The mesh of a crate is on its way when the crate is made:

```mermaid
sequenceDiagram
  participant G as GeometryResidency
  participant M as MeshResolver
  participant E as EmitPerVisibleSubmesh
  participant D as DrawRows
  M->>G: mesh of the LOD?
  G-->>M: not there yet
  Note over M: nothing to show,<br/>so the crate<br/>is not passed on
  Note over G: it arrives
  M->>G: mesh of the LOD?
  G-->>M: here it is
  M->>E: the crate, at this LOD
  E->>D: its draws
```

If the upload fails, the crate is not drawn. `GeometryResidency` reports it, and
sends the mesh again in the next frame.

## Decisions

| #   | Decision                                                                                                                                                   | Why                                                                                                                                                                                                                                              | Rejected                                                                                                                                                                                                                                                                                                                                                                                                                                          |
| --- | ---------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | One design from the scene to the GPU                                                                                                                       | It is the same knowledge all the way: which row changed. Shadows, occlusion, lighting and the upload each found it out again before                                                                                                              | Only to prepare faster and send as before. The CPU would gain most of it, but the GPU would still read slowly, and the searches would stay                                                                                                                                                                                                                                                                                                        |
| D2  | Shapes, draws and lights keep their index, the same for all views                                                                                          | Everything about them is then found without a search, on both sides, and nothing about them is sent for a view                                                                                                                                   | Indices in the order of a list, as before. Each view and each frame has other ones, so nothing can stay on the GPU, and all that reaches over two frames needs a map                                                                                                                                                                                                                                                                              |
| D3  | The renderer compares revisions, and nobody notifies it                                                                                                    | It takes 0.02 ms for 4,000 shapes. One rule covers a new scene, a new thing, a change and an end, also when the renderer did not look for a while                                                                                                | Events of the scene, as physics and scripts get them. A listener hears only what happens after it registered, and hears what was done, and not what follows from it for the nodes below                                                                                                                                                                                                                                                           |
| D4  | Two revisions for a shape, and one for a light                                                                                                             | A shape moves all the time and is seldom painted, and to make draws is far more work than a new place. The record of a light is one small computation, whatever changed                                                                          | One for both. When everything moves, all draws would be made again. Or two for lights: nobody would do anything else with the second one                                                                                                                                                                                                                                                                                                          |
| D5  | All changed rows of one kind go in one batch, and a shader writes them to their places. The rows are only on the GPU                                       | The number of commands does not depend on how many rows changed, only these rows are sent, and the CPU keeps no copy. [Handling changes](handling-changes.md#decisions) has the reasons, HC2 and HC3                                             | Blocks of 16 KB with changed and unchanged rows. It needs a copy of all rows on the CPU, and sends 16 KB for one row. Each row with a copy command of its own, as materials do it: good for a few, bad for many. For 4,000 places, one copy of all took half as long as 100 copies of one row each. Or always all, when one changed: it is right for 4,000 rows, and wastes 6 MB for each kind of row with 100,000                                |
| D6  | The CPU does not test which draws are in sight                                                                                                             | The GPU does it anyway, and no pass reads the result of the CPU. Without it, the list of a view stays the same while the camera moves                                                                                                            | To keep the test, as the design of occlusion and the roadmap ask. It makes lists shorter, but a new one in each frame                                                                                                                                                                                                                                                                                                                             |
| D7  | The rows belong to the renderer, and not to the scene                                                                                                      | The scene stays free of the renderer, which only reads it                                                                                                                                                                                        | A component for the renderer in each node                                                                                                                                                                                                                                                                                                                                                                                                         |
| D8  | Lights stay with lighting, and shapes with InitViews                                                                                                       | Each concern has its owner in Vortex. They share the way of a row, and nothing about its content                                                                                                                                                 | One class for all rows. It would know shapes, lights, LODs and photometry, and everybody would depend on it                                                                                                                                                                                                                                                                                                                                       |
| D9  | Lights that are off keep their row, and active ones are in a list                                                                                          | A light that blinks keeps its index, and costs one row and one entry in a list. The grid looks only at active lights, however many holes the rows have                                                                                           | To keep the rows without holes, by moving the last one. Its index would change, and with it all that refers to it. Or that the grid looks at each row and skips those that are off: it does this for each cell of the grid                                                                                                                                                                                                                        |
| D10 | A light has one record, and no volume                                                                                                                      | All who shade find it in the clusters. A second record says nothing new, and has to be made, sent and kept in step                                                                                                                               | A volume for each light, as before: the G-buffer is read again for each light, and the CPU gives a command for each. It took 9.56 ms for 4,096 lights, and clusters 6.96 ms                                                                                                                                                                                                                                                                       |
| D11 | Directional lights are sent in each frame                                                                                                                  | There are one or two, and the sky changes what they give                                                                                                                                                                                         | Rows for them too                                                                                                                                                                                                                                                                                                                                                                                                                                 |
| D12 | One draw for many equal shapes is not part of this, and [nothing here stands in its way](#what-later-ways-of-drawing-find-here)                            | It is about how to draw, and not about what the GPU knows. It can come later without a change of the rows                                                                                                                                        | To do it now: two subjects in one change. Or to leave it out silently: before, shaders took the index of a draw from the command itself, each for itself, and an instance can differ only in its place                                                                                                                                                                                                                                            |
| D13 | Nexus answers who, and gets an [index pool](../../../src/Oxygen/Nexus/Docs/index-pool.md) for it. Upload answers when, and is changed where it falls short | The questions are the same as for textures and materials. With the pool, Nexus is fast enough for thousands of rows in a frame, and materials, meshes and textures get simpler too                                                               | Nexus as it is: 150 ns and two blocks of memory for each index. Or a part of the renderer that works around this: it would keep free indices, as three others do today. Or a buffer and a generation of its own for the rows: a second place for the same faults                                                                                                                                                                                  |
| D14 | One class holds all data that stays, `PersistentStructuredBuffer`. It gives out no indices, and does not know what changed                                 | Nexus gives out the indices, and the revisions say what changed. So nobody needs marks                                                                                                                                                           | A buffer that gives out indices itself, as `AtlasBuffer` did: there were two lists of free ones, and each user kept its marks by hand                                                                                                                                                                                                                                                                                                             |
| D15 | Each kind of index and each revision has a type                                                                                                            | Draws, lights, shapes and materials are all counted from zero, so a mistaken index finds a wrong row and no error                                                                                                                                | Plain integers, as the revisions before. Short to write, and only a test or a wrong picture finds a mistake                                                                                                                                                                                                                                                                                                                                       |
| D16 | Rows are data, and each kind has one writer                                                                                                                | All who draw find the same data in one place, without copies, and a wrong row has one place that can have made it wrong. What is decided stays visible as a stage with one job, which can be tested alone                                        | Classes that hold rows and also decide what is in them. The stages disappear in them. The lists of a view would also choose its LODs, which the draws need first, so data would go back and forth between the two. Or that each stage may write any row: nobody is responsible for one                                                                                                                                                            |
| D17 | Draws are made, and meshes sent, only for LODs that are chosen for a view                                                                                  | The GPU gets what is needed for the picture, and nothing else. A wood that is always far away never sends its fine trees                                                                                                                         | Rows for all LODs from the start. A view could change its LOD without anything being made, but the meshes of all LODs would be sent, seen or not                                                                                                                                                                                                                                                                                                  |
| D18 | One residency for each of textures, materials and meshes, in Renderer Core. It follows its own uploads                                                     | A thing then has one index, one copy on the GPU and one end, whoever uses it. What a finished or failed upload means is different for each of the three, and known only there                                                                    | A binder and an uploader for each: to send, to replace and to evict a thing changes the state of both at once, so they would share it. One uploader for all: it would have to ask each owner what to do, to save about 20 lines. Or one object for each service that needs textures, as today: each has its own copy and its own limit                                                                                                            |
| D19 | The renderer looks whether a scene is still there, and is not told when it ends                                                                            | It is one look for each scene in a frame. The scene does not know the renderer, and nobody who ends a scene can forget to say so                                                                                                                 | That the scene tells it, or whoever ends it: each host and each preview would have to. Or that the renderer keeps the scene alive: then a scene that nobody needs stays                                                                                                                                                                                                                                                                           |
| D20 | A hidden shape and a hidden light keep their rows. The draws of the shape are taken out of the bins, and the light out of the list of active ones          | To hide and to show costs a few entries, and the index stays. Games do it all the time                                                                                                                                                           | To release the rows, as if the thing were gone: each time it is shown, its draws are made again under other indices, and a view no longer knows whether they were hidden                                                                                                                                                                                                                                                                          |
| D21 | Opaque draws are in 8 bins, by pipeline, and are not sorted. Bins with holes come last                                                                     | The pipeline is the only thing that costs when it changes between two draws: [measured](#drawbins), a frame with 1,199 runs takes 20.3 ms, and with 8 it takes 12.9 ms. To put one in or take one out takes 2 ns, whatever the size of the scene | From near to far, as before: it breaks up the runs, and what it saves is already left out as hidden. By pipeline and then by distance: it gains 0.08 ms where all has holes, and costs more than that on the CPU, for each view. One order by look, made again when a draw comes or goes: 0.3 ms for 12,000 draws and 13 ms for 300,000. Or bins by mesh and material: thousands of them, for a state that does not exist with bindless resources |
| D22 | The CPU chooses the LOD of each shape for each view, in each frame, in one loop over plain arrays                                                          | 100,000 shapes take 0.2 ms. The residency of meshes and the shadows need the answer on the CPU, in the same frame                                                                                                                                | The GPU, in the culling shader, as [others do](https://github.com/zeux/niagara/blob/master/src/shaders/drawcull.comp.glsl). It would cost the CPU nothing, but the CPU would learn which meshes are needed some frames later. Or to look only at shapes with several LODs, or only when something moved: a list and a condition more to keep right, to save microseconds                                                                          |
| D23 | A grid over the ground finds the lights that a changed shape touches                                                                                       | It grows with what moved, and not with lights times shapes                                                                                                                                                                                       | Each pair: enough for 100 lights, and 2 ms for 4,000. A tree over the lights: better for very uneven ranges, but it has to be kept in balance, and a scene has few very large lights                                                                                                                                                                                                                                                              |
| D24 | A part of a shape keeps its index while it is there, also with another look                                                                                | One row is written in place, and the draw stays in its bin. It is a quarter faster than a new index, and sends less                                                                                                                              | New rows for each new look. Everything that remembers the draw would forget it, for nothing                                                                                                                                                                                                                                                                                                                                                       |
| D25 | A mesh and a material leave the GPU when the asset loader no longer has them and nobody holds them                                                         | Either alone is wrong. A thing that is held is still drawn, and one that the loader has is likely asked for again. What a script has made is never in the loader, and stayed on the GPU forever                                                  | To follow the loader alone, as before. To follow the holders alone: a scene that is left and entered again would be sent again each time                                                                                                                                                                                                                                                                                                          |
| D26 | Two materials share a row when all their values and textures are exactly equal, and it stays until the last of their assets is gone                        | Models bring many copies of the same material, and equal rows let draws go together. Compared exactly, nobody ever sees the color of another material                                                                                            | To compare rounded values, as before: nearly equal materials got the look of the first one. One row for each asset: simpler, but it takes away what lets draws go together                                                                                                                                                                                                                                                                        |
| D27 | Meshes are sent in pieces, up to 128 MB in a frame, and have no limit of their own                                                                         | The limit of 10 million vertices had no reason. With pieces, the memory for sending stays the same, and no single frame gets all the work                                                                                                        | Only to take the limits away: upload memory has three parts, so a mesh of 1 GB would need 3 GB of it                                                                                                                                                                                                                                                                                                                                              |
| D28 | A mesh that cannot be drawn is checked once, reported once, and counts as failed until it is replaced                                                      | The game goes on without it, and the log names it. A debug build shows the same as the game                                                                                                                                                      | To stop a debug build, as before: one bad mesh ended the work on the whole scene. To check it in each frame: the same error, 60 times a second                                                                                                                                                                                                                                                                                                    |

**D2 changes two accepted rules for lights.**

First, the design of the
[lighting service](../lighting-service.md#22-frame-selection-and-identity) says
that indices on the GPU address a copy of the lights that is made for one frame,
and shared by its views, but never the lights of the scene themselves. The rule
is about time: it protects a frame that is still drawn from a change that comes
after it. The order of the queue now gives the same protection, as it does for
materials.

Second, CR-D4 of
[camera-relative rendering](../../proposals/camera-relative-rendering/README.md#2-decisions)
has the CPU move each light to where it is seen from the camera, for each view.
Then each step of a camera would send all lights again, for each view, and
nothing of them could stay. So lights go to the other side of that rule, where
shapes are already: their place is kept as it is in the world, in the two parts
that it needs to be exact, and the GPU subtracts the camera. The record has 12
bytes that nobody uses, which is what the second part takes. What CR-D4 wants to
ensure, that a place is exact near the camera, stays.

## Limits

Times are of the machine of the maintainer, for 4,000 shapes and 1,000 lights.
"Prototype" is, for the CPU, a program with only the loops, with three draws for
each shape. It did less than the engine does. What the engine takes is in the
[benchmark results](../../../src/Oxygen/Vortex/Benchmarks/results.md#the-harbour-in-the-player):
0.03 ms with lights and shadows when nothing moves, and 0.8 to 1 ms when
everything does.

| What                                           | Before      | Prototype                                                          |
| ---------------------------------------------- | ----------- | ------------------------------------------------------------------ |
| CPU, shapes, first view, nothing changes       | 7 ms        | 0.1 ms                                                             |
| CPU, shapes, each further view                 | 6.4 ms      | 0.1 ms                                                             |
| CPU, shapes, first view, everything moves      | 7 ms        | 0.2 ms                                                             |
| A draw put into its bin or taken out           | in the 7 ms | 2 ns                                                               |
| CPU, records of all lights, for the scene      | 0.4 ms      | the same, if all change                                            |
| Sent in a frame for one view, nothing changes  | 2.3 MB      | 16 KB if its camera moves                                          |
| Sent in a frame for one view, everything moves | 2.3 MB      | 0.5 MB, once for all views. 0.7 MB with three draws for each shape |
| GPU, depth pass                                | 0.61 ms     | 0.49 ms                                                            |
| GPU, base pass                                 | 0.82 ms     | 0.73 ms                                                            |
| GPU, deferred lights                           | 10.3 ms     | 9.6 ms                                                             |

- The rows about the GPU are measured in the engine, with the same data once in
  system memory and once in video memory. For the lights, both took turns within
  one run, and the GPU was faster in each turn. The shapes were cubes: there,
  the gain grows with the vertices that are drawn.
- **The target** is less than 1 ms on the CPU for the first view, where more
  than 7 ms were spent before, and less than half of that for each further one.
  It is met.
- **The stages of scene preparation** were not in the prototype. They still go
  over all shapes, once for the scene and once for each view, to compare
  revisions and to choose LODs. When nothing changed, these two loops take 1.2
  and 8 µs for 4,000 shapes, in a program with only them.
- **Each further view** was not measured. Its times of before follow from the
  work that the code did again for it. Now,
  [scene preparation](../../../src/Oxygen/Vortex/Benchmarks/results.md#scene-preparation)
  takes 9 µs for it when nothing changes.
- **The rows do not make the lighting pass itself much faster.** They save 0.7
  of about 10 ms for 1,000 lights, because the GPU reads the records from its
  own memory. [Lighting from clusters](lighting-from-clusters.md#limits) says
  what the new pass saves: about a third to a half where many lights are, and
  little where a few lights with shadows reach everything. The 1.4 ms that the
  CPU needs for a command for each light go.
- **A changed look** costs 0.15 µs for a shape with three draws: 0.15 ms for
  1,000 of them, and 1.5 ms for 10,000 in one frame. Shapes that go and others
  that come in their place take 0.2 µs each, and 2.1 ms for 10,000. This is from
  a program with the steps of the design, but without the engine around them.
- **Nothing that somebody changed ever waits** for a later frame, however much
  it is. This also holds for the first draws of a LOD: when the camera jumps and
  10,000 shapes need some, this takes about 2 ms, once.
- **With 100,000 shapes**, comparing takes 0.06 ms for each view, the choice of
  LODs 0.2 ms, and a new place for all 2.6 ms.
- **Shadows**: only the lights in the same squares as a shape that changed are
  tested against it. The answer is for all views. Before, each light with a
  shadow looked at all 4,000 shapes in each frame, for each view.
- **Lights**: how a pixel finds the lights that reach it is decided in
  [D7 of the lighting decisions](../lighting-decisions.md#d7--how-lights-are-found).
- **Memory** on the GPU: 300 bytes for a shape with one draw, about 90 for each
  further draw, and 80 for a light. Together 1.3 MB for this scene when each
  shape has one draw, and 2 MB when it has three. Views share it.

## Proof

| #   | Shows       | Given, when, then                                                                                                                                                                                                                                                                                                                      | How                                            |
| --- | ----------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------- |
| P1  | S1          | Given a scene that was drawn, when only the camera moves and no view gets a new LOD, then no draw and no record is made, and no row is sent                                                                                                                                                                                            | Unit test, by counting                         |
| P2  | S2, S14     | Given a crane with a crate and a light, when it turns, then only these rows are written, in one batch for each kind, no draw is made, and the rows have the new places                                                                                                                                                                 | Unit test, by counting                         |
| P3  | S3          | Given a shape that moved, when it stands still, then its last place is its place one frame later. When its scene was not drawn for some frames, and it moved meanwhile, then it has no motion. [HC-P3](handling-changes.md#proof) has the other cases                                                                                  | Unit test, GPU test                            |
| P4  | S4, S5      | Given a shape or a light, when any one of its properties or flags is edited, then its rows are those of the new state. One case for each property. When a shape is hidden, then its draws leave their bins and its rows stay, and when it is shown again, then it is drawn without a motion                                            | Unit test                                      |
| P5  | S6          | Given an active light, when it is switched off, hidden with its parent, and switched on again, then the list of active lights follows in the same frame, and its index stays                                                                                                                                                           | Unit test                                      |
| P6  | S7          | Given a thing, when it is exchanged for another on the same node within a frame, then the other is drawn                                                                                                                                                                                                                               | Unit test                                      |
| P7  | S8, S9      | Given a mesh that is not there, when it arrives, is loaded again or is thrown out, then exactly the shapes that use it are made again. When a texture with holes arrives, then no draw is made, and the shadows of the shapes that use it are drawn again                                                                              | Unit test                                      |
| P8  | S10         | Given two views at different distances, then each has the draws of its own LODs, and shapes that both show at the same LOD have one row for both. Given the same scene drawn twice in a frame and edited in between, then each drawing has the rows of its time                                                                        | Unit test                                      |
| P9  | S11         | Given a light with a shadow that two views see, when nothing near it changes, then its shadow is not drawn. When a caster enters its range, leaves it, or changes in it, or the light changes, then it is, once for both. When they want different resolutions, then there are two maps                                                | Unit test, by counting                         |
| P10 | S12, S13    | Given two scenes that are drawn in turns, then nothing is made again. When one ends without a word to the renderer, then its rows are gone in the next frame. When another scene gets its address, then it begins anew                                                                                                                 | Unit test, by counting                         |
| P11 | S15         | Given a light that hangs on a node, when both are so far away that its place is no number any more, then all views of the scene that use lighting are refused and name it, a view without lighting is drawn, and all are drawn again after the correction                                                                              | Unit test                                      |
| P12 | S16         | Given a scene, when thousands of random edits are made to its shapes and lights, then after each frame all lists, the rows that they lead to, and the shadows to draw are the same as if the renderer began anew                                                                                                                       | Unit test, 16 seeds                            |
| P13 | D5          | Given rows at random indices, when a batch of them is written, then what the GPU reads is these rows, and the others as before, also when the array grows and when an earlier frame is still drawn                                                                                                                                     | GPU test                                       |
| P14 | D2, D10     | Given the reference scenes of lighting and shadows, when they are drawn with rows, then the pictures are those of before                                                                                                                                                                                                               | GPU test, reference images                     |
| P15 | Limits      | Given the harbour in the player, when nothing or everything moves, then the target is met                                                                                                                                                                                                                                              | Player with the profiler                       |
| P16 | S2          | Given a shape, when its place turns it into its mirror image and back, then its draws have the right pipeline each time                                                                                                                                                                                                                | Unit test                                      |
| P17 | D12, D21    | Given a scene, when its rows get their indices in a random order, then each view draws the same things. Given thousands of draws that are put in, taken out, hidden and mirrored at random, then each is in the bin of its pipeline exactly once, no bin has a gap, and the GPU has the same bins                                      | Unit test, 16 seeds, and GPU test for the last |
| P18 | S7, D13     | Given a crate that was hidden from a view, when another one that can be seen gets its index, then it is drawn in the same frame                                                                                                                                                                                                        | GPU test                                       |
| P19 | D14         | Given a write that fails, then no view of the scene is drawn, and the next time the same rows are written again. Given a material that changes, then only its row is written, and the tests of materials pass as before                                                                                                                | Unit test                                      |
| P20 | D15, D16    | Given the mistakes in [the table](#one-mechanism-for-each-question), then none of them compiles                                                                                                                                                                                                                                        | `static_assert` with concepts                  |
| P21 | S7, D16     | Given the writer of each kind of row, when things come and go for many frames, then no index ever stands for two things, and the handle of a thing that is gone is refused                                                                                                                                                             | Unit test, 16 seeds                            |
| P22 | S1, S8, D17 | Given a shape with three LODs, when only the coarse one is chosen for all views, then only its draws are made and only its mesh is asked for. When a view comes near, then the finer ones follow, and the shape is in the picture in every frame                                                                                       | Unit test                                      |
| P23 | D18         | Given a texture that a material, the metering mask and the sky use, then it is loaded and sent once, and all get the same index. It is evicted only when nobody holds it. Given uploads that fail, or whose thing is replaced or evicted on its way, then each of the three does what [the table](#textures-materials-and-meshes) says | Unit test                                      |
| P24 | S8, S9      | Given a shape whose new draw cannot be made, or whose mesh is not there, then its record does not say that it is. In the next run it is tried again, and nothing that was made before is lost                                                                                                                                          | Unit test                                      |
| P25 | D22         | Given shapes with each LOD policy and 1 to 8 LODs, when a camera moves to them and away, then each shows the LOD that its policy says, and one at the border does not change with each frame                                                                                                                                           | Unit test, against the rule of each policy     |
| P26 | D21         | Given a scene with all 8 pipelines, when a view is drawn, then each pass sets each pipeline once at most, gives one command for it, and draws those with holes last                                                                                                                                                                    | Unit test, by counting                         |
| P27 | D23         | Given shapes and lights at random, when the shapes move, then the grid finds the same lights as a test of each pair                                                                                                                                                                                                                    | Unit test, 16 seeds                            |

P12 is the one that counts. The compiler catches a change of a shape or a light
that the scene does not note. P12 finds the rest: a place, a flag, a mesh, a
material.

## Impact

- **Scene preparation** keeps its pipeline, its phases and its stages. What each
  of them does now is [above](#scene-preparation). `ScenePrepState`, which held
  data, helpers and caches of all phases, is gone. The data that goes from phase
  to phase takes its place, and `PreparedShapes`, once for each scene, in place
  of what it caches of each node. `ViewSceneState` has become `ShownLods`.
- **`TextureBinder`, `MaterialBinder` and `GeometryUploader`** have become
  `TextureResidency`, `MaterialResidency` and `GeometryResidency`, one of each,
  in Renderer Core, with their data [apart](#textures-materials-and-meshes).
  `PostProcessService` and `EnvironmentLightingService` have lost the
  `TextureBinder` that each had for itself.
- **`DrawMetadataEmitter`** is gone. `EmitPerVisibleSubmesh` makes the rows,
  `SortTransparent` sorts, and `PreparedScene` sends.
- **`TransformUploader` and `RigidTransformHistoryCache`** are gone.
  `TransformResolveStage` makes the rows of `ShapeRows`, which have the last
  place too.
- **`HistorySlotAllocator`** is gone. A draw keeps its index, for shadows too.
- **`ShadowCasterDependencies`** is gone, with its records and hashes.
  `ChangedShapes` and `LightReach` take its place.
- **The lists of draws for the GPU** lose their counts of vertices and
  instances. All six shaders that draw meshes take their index from
  `ResolveDrawIndex`.
- **`DepthPrepassMeshProcessor` and `BasePassMeshProcessor`** are gone. Their
  passes, and those for shadows, read the bins.
- **Merging of equal parts is gone.** Parts of one node with the same mesh and
  material became one draw with several instances. They were at the same place,
  so it drew the same triangles more than once. Each part has its row, as any
  other.
- **Revisions of textures, meshes and materials** have a type each, and one
  counter for all of a kind. So two meshes never have the same revision.
- **`TransformHandle`** is gone, since a shape has the handle of its row, and so
  is each copy of its generation. A draw has the `ShapeIndex`.
- **`PreparedSceneFrame`** gives a pass the rows and the list of the view,
  instead of copies. The index of a draw becomes that of its row, for passes and
  shaders. `render_items` is gone. Two passes looked into it with the wrong
  index, and got the material and the LOD of another draw.
- **`FrameLightSelection`** keeps the directional lights. The others come from
  `LightRows`, for the grid, the deferred pass, translucent surfaces and
  shadows. `selection_index` in the records and shaders becomes the index of the
  row.
- **Motion of materials**: five arrays with an entry for each draw, 0.7 MB in
  each frame, are empty when nothing uses such a material. They get entries only
  for draws that do. `RuntimeMotionProducerModule` publishes only these parts,
  and does not go over the scene for them.
- **The list of users in
  [Nexus](../../../src/Oxygen/Nexus/Docs/bindless-slot-reuse.md):** the rows of
  draws and lights come, with the index pool that those of shapes have.
- **Designs that changed with it:** [the architecture](../architecture.md),
  [post-processing](../post-process-service.md), [InitViews](../init-views.md),
  [upload](../upload.md), [the records of lights](../lighting-gpu-abi.md),
  [sharing of shadows](../conventional-shadow-sharing.md), and three where an
  accepted rule changes: the
  [lighting service](../lighting-service.md#22-frame-selection-and-identity)
  with D2, [occlusion](../occlusion.md) with D6 and D21, and the
  [depth prepass](../depth-prepass.md) with D21, which asked for the nearest
  first and tested it.
- **Proposals:**
  [camera-relative rendering](../../proposals/camera-relative-rendering/README.md)
  counts on one GPU scene that all views share. This is it. Its rule CR-D4 has
  changed for lights, as said [above](#decisions), and it no longer has to
  convert the matrix of a light's volume, which is gone.

## Reference

```cpp
// Vortex: a type for each kind of index
using ShapeIndex = NamedType<std::uint32_t, struct ShapeIndexTag, Comparable>;
using DrawIndex  = NamedType<std::uint32_t, struct DrawIndexTag, Comparable>;
using LocalLightIndex = NamedType<std::uint32_t, struct LocalLightIndexTag, Comparable>;

// The draws of a scene, by pipeline
enum class DrawPipeline : std::uint8_t; // 8: holes, both sides, mirrored
class DrawBins {
public:
  auto Add(DrawIndex draw, DrawPipeline pipeline) -> void;
  auto Remove(DrawIndex draw) -> void; // the last one of the bin takes its slot
  auto Draws(DrawPipeline pipeline) const -> std::span<const DrawIndex>;

private:
  struct PlaceInBin {
    DrawPipeline pipeline;
    std::uint32_t slot;
  };
  EnumIndexedArray<DrawPipeline, std::vector<DrawIndex>> bins_;
  std::vector<PlaceInBin> places_; // at the index of the draw
};

// What the choice of LODs reads of all shapes. The index is that of the shape
struct LodInputs {
  std::vector<float> center_x, center_y, center_z;
  std::array<std::vector<float>, kMaxLodCount - 1> coarser_beyond;
  std::array<std::vector<float>, kMaxLodCount - 1> finer_within;
  std::vector<std::uint32_t> by_size;
};

// The lights with shadows that reach into each square of the ground
class LightReach {
public:
  auto Rebuild(std::span<const LightSphere> lights) -> void;
  auto FindTouched(const glm::vec4& sphere,
    std::vector<LocalLightIndex>& found) const -> void;
};

// The indices of one kind of row, from Nexus
using ShapeIndices = nexus::IndexPool<ShapeIndex>;
using DrawIndices = nexus::IndexPool<DrawIndex>;
using LightIndices = nexus::IndexPool<LocalLightIndex>;

// Upload: data that stays on the GPU. A shader can write it
template <typename Row, typename Index> class PersistentStructuredBuffer {
  auto GetSrv() const -> ShaderVisibleIndex; // another one when it grew
  auto GetUav() const -> ShaderVisibleIndex;

  // For who writes it: room for the rows, the commands, and how it ended
  auto Reserve(std::uint32_t rows) -> bool;
  auto BeginWrite(CommandRecorder& recorder) const -> void;
  auto EndWrite(CommandRecorder& recorder) const -> void;
  auto Commit() -> void;
  auto Rollback() -> void;
};

// Renderer Core: writes the rows that changed
class RowWritePass {
public:
  // In upload memory. None when there is no more of it
  template <typename Row, typename Index, typename RowOf>
  auto MakeBatch(PersistentStructuredBuffer<Row, Index>& target,
    std::span<const Index> indices, RowOf row_of) -> std::optional<RowBatch>;
  // In one command list. When it is false, no row was written
  auto Write(std::span<const RowBatch> batches) -> bool;
};

// What casts a shadow. One that has never moved is a still caster
struct ShadowCaster {
  glm::vec4 sphere;
  bool has_moved;
};

// A shape that is new, different or gone, and where its shadow was and is
struct ChangedShape {
  ShapeIndex index;
  std::optional<ShadowCaster> caster_before; // none when it cast none
  std::optional<ShadowCaster> caster_now;
};

// Those of one frame. Who reads it remembers how far
class ChangedShapes {
public:
  auto Count() const -> ChangeCount;
  auto Since(ChangeCount seen) const // none when some are gone already
    -> std::optional<std::span<const ChangedShape>>;
};
```

```hlsl
// The index of the draw that this vertex belongs to. The only place that knows
// how a command says it.
uint ResolveDrawIndex(uint start_instance, uint instance);
```

| In the row of a shape                                                    | In the row of a draw                                                       | In the row of a light                                  |
| ------------------------------------------------------------------------ | -------------------------------------------------------------------------- | ------------------------------------------------------ |
| Place, last place, normals, and whether it ever moved                    | Its record for the shaders, and its passes                                 | Its record: place, direction, range, light, cone       |
| Its node, its sphere, and when it last moved and started anew. Here only | Its box, relative to the shape                                             | Its node. Here only                                    |
|                                                                          | Its shape, LOD, part, and view of the mesh. Here only: its slot in the bin | Here only: what shadows need, and whether it is active |
