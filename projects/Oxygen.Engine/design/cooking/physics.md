# Cooking physics

- **Purpose:** How the files that describe the physics of a scene are checked,
  prepared for a physics engine, and kept in step with their scene.
- **Status:** Partly built. Only Jolt can be cooked for
  ([#133](https://github.com/abdes/DroidNet/issues/133)), and the slow work
  still [holds up other imports](#three-jobs-and-their-pipelines)
  ([#194](https://github.com/abdes/DroidNet/issues/194)). What the cook does not
  refuse yet, though it should, is [listed below](#what-the-cook-refuses).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

The physics of a scene is written in three kinds of files: how a surface feels,
which form an object has, and what each object of the scene does. The cook reads
them, refuses what cannot work, and does the slow part of the work, so that the
running game only builds what it is given. A scene and its physics come from two
files, but they are published as a pair: never one that fits the other no
longer.

What the physics of a scene is and means, is physics:
[physics scene](../physics/physics-scene.md) and
[physics authoring](../physics/physics-authoring.md). How a cook runs and
publishes in general is [importing](importing/README.md). This page has only
what is special when physics is cooked.

## Why

A designer finishes a courtyard: twenty crates, a stone arch, an iron gate on a
hinge, a flag on a mast. The physics file says how each of them behaves.

Working out the surface of the arch for quick searches takes time. If the game
did it, the player would wait at every start. If the flag turns out to be made
of two loose pieces, the player would be the first to see it, and the person who
could mend it went home long ago. In the cook, both happen while the author is
there.

Then the designer adds a lamp to the courtyard. The physics names the objects by
their position in the scene. If only the scene were cooked again, a crate's
physics could end up on the lamp, and the lamp would fall over.

## What happens

| #   | Situation                                        | What the person does and sees                                                                              |
| --- | ------------------------------------------------ | ---------------------------------------------------------------------------------------------------------- |
| S1  | The courtyard is cooked for the first time       | Cooks materials, then shapes, then the physics of the scene. A manifest finds this order by itself.        |
| S2  | A lamp is made brighter, or a crate is moved     | Cooks the scene. The physics is not cooked again.                                                          |
| S3  | A node is added to the scene                     | Cooks the scene. Its physics is cooked again with it. Both are published, or neither.                      |
| S4  | The same, but the physics has no file of its own | The cook refuses with `physics.sidecar.stale` until both are cooked together. The old pair is still there. |
| S5  | The artist changes the geometry of the arch      | Cooks its shape again. Until then, the arch collides as before.                                            |
| S6  | The flag is made of two loose pieces             | The cook refuses, and gives the place and the reason. The old physics is still there.                      |
| S7  | The gate should break under a heavy blow         | The cook refuses, and says that the engine cannot do this yet.                                             |
| S8  | A binding names a material where a shape belongs | The cook refuses, and says what was found and what was expected.                                           |
| S9  | Three settings are wrong                         | All three are reported at once, each with its place in the file.                                           |
| S10 | The physics is asked for another physics engine  | The cook refuses an engine that it cannot cook for.                                                        |
| S11 | Two scenes use the same hinge                    | The hinge is stored once.                                                                                  |

## The idea

**What takes time or can fail is done by the cook. What comes out fits one scene
and one physics engine.**

- The author's files are in the engine's own terms, and stay valid for any
  physics engine. What the cook writes does not.
- The cook does not repair. A physics file is written for this engine, so the
  person who can correct it is there.
- A scene and its physics are one unit when it comes to publishing, even though
  they are two assets.

```mermaid
flowchart LR
  material(["Physics<br/>material"]) --> shape(["Collision<br/>shape"])
  geometry[("Cooked<br/>geometry")] --> shape
  shape --> bindings(["Physics of<br/>the scene"])
  material --> bindings
  scene[("Cooked<br/>scene")] --> bindings
  geometry -->|soft bodies| bindings
```

## Terms

_Binding_, _backend_, _node layout_ and _physics scene_ are explained in
[physics scene](../physics/physics-scene.md#terms). This page adds:

- **Physics file**: the author's file with the bindings of one scene. The code
  calls it the _physics sidecar_.
- **Prepared data**: bytes that the backend wrote during the cook and reads back
  in the game. The engine never looks inside. The code calls it a _physics
  resource_.
- **Follow**: a scene is cooked again, and its physics is cooked with it in the
  same import.
- **Stale**: physics that was cooked for another node layout than the one of its
  scene.

## Design

### Parts

| Part                                                                                              | It decides                                       | It refuses to                              |
| ------------------------------------------------------------------------------------------------- | ------------------------------------------------ | ------------------------------------------ |
| [Material reader](../../src/Oxygen/Cooker/Import/Internal/PhysicsMaterialSource.h)                | Whether a physics material is valid              | Correct a value                            |
| [Shape reader](../../src/Oxygen/Cooker/Import/Internal/CollisionShapeSource.h)                    | Whether a described shape makes sense            | Look up what it names                      |
| [Shape cook](../../src/Oxygen/Cooker/Import/Internal/Jobs/CollisionShapeDescriptorImportJob.h)    | What the shape is for the backend                | Know who uses the shape                    |
| [Bindings reader](../../src/Oxygen/Cooker/Import/Internal/PhysicsSidecarSource.h)                 | Whether the bindings are right by themselves     | Know the scene                             |
| [Bindings cook](../../src/Oxygen/Cooker/Import/Internal/Pipelines/PhysicsSidecarImportPipeline.h) | Whether they fit their scene and the backend     | Cook the scene, a shape or a material      |
| [Followers](../../src/Oxygen/Cooker/Import/Internal/ScenePhysicsFollowers.h)                      | Which physics must be cooked again with a scene  | Leave a changed scene with its old physics |
| [Publication](../../src/Oxygen/Cooker/Import/Internal/LooseCookedWriter.h)                        | Whether a scene and its physics may be published | Publish a pair that does not fit           |

What they promise:

- **The cook** publishes a material, a shape or a physics scene only when all of
  it is good. On an error, what was cooked before stays, and no part of the new
  one appears.
- **Publication** never leaves a scene in a cooked folder beside physics for
  other nodes. It cannot see a scene that lies in another folder.

The readers open no file and look nothing up. So any tool can ask them about a
text that was never saved, and get the same answer as the cook.

### What is written

| The author's file  | Kind of job                   | Result                                          |
| ------------------ | ----------------------------- | ----------------------------------------------- |
| Physics material   | `physics-material-descriptor` | A material, `.opmat`, at the path the job names |
| Collision shape    | `collision-shape-descriptor`  | A shape, `.ocshape`, at the path the job names  |
| Physics of a scene | `physics-sidecar`             | A physics scene, `.opscene`, beside its scene   |

The physics scene has the name of its scene, so there is one for each, and it is
found without a search. All prepared data goes into the table and the data file
for physics of the cooked folder. The fields of the files are explained in
[physics authoring](../physics/physics-authoring.md#reference), and the order of
the jobs of one manifest follows from what the files name.

A file names a shape, a material or a geometry by its
[path](../content/portable-references/reference-resolution.md), in its own mount
or in another one. The cook looks it up in what is already cooked. It never
cooks what a file names: a missing shape is an error, not a new job.

### Three jobs and their pipelines

Each kind of file has its own [import job](importing/import-jobs.md), and each
job has a pipeline. A job cooks one file, so its pipeline gets one piece of
work.

| Job                                                                                           | The job itself                                                                          | Its pipeline                                                                                                                                                  |
| --------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| [Material](../../src/Oxygen/Cooker/Import/Internal/Jobs/PhysicsMaterialDescriptorImportJob.h) | Checks the file, and fills in the usual values                                          | [`PhysicsMaterialImportPipeline`](../../src/Oxygen/Cooker/Import/Internal/Pipelines/PhysicsMaterialImportPipeline.h) turns the material into bytes            |
| [Shape](../../src/Oxygen/Cooker/Import/Internal/Jobs/CollisionShapeDescriptorImportJob.h)     | Checks the file, looks up material and geometry, prepares and stores the backend's data | [`CollisionShapeImportPipeline`](../../src/Oxygen/Cooker/Import/Internal/Pipelines/CollisionShapeImportPipeline.h) turns the shape into bytes                 |
| [Physics of a scene](../../src/Oxygen/Cooker/Import/Internal/Jobs/PhysicsSidecarImportJob.h)  | Reads the file, or takes the bindings from the request                                  | [`PhysicsSidecarImportPipeline`](../../src/Oxygen/Cooker/Import/Internal/Pipelines/PhysicsSidecarImportPipeline.h) does all the rest, up to the physics scene |

```mermaid
flowchart LR
  file(["Author's<br/>file"]) --> check["Check<br/>the file"]
  check --> lookup["Look up<br/>its names"]
  lookup --> prepare["Prepare the<br/>backend's data"]
  prepare --> encode["Turn into<br/>bytes"]
  encode --> publish[("Published<br/>together")]
```

The steps are the same for a shape and for a scene. A material names nothing and
has nothing to prepare, so it goes from the check to the bytes. What differs is
only which class does a step.

Prepared data is stored by one part for all of them, the
[emitter](../../src/Oxygen/Cooker/Import/Internal/Emitters/PhysicsResourceEmitter.h)
for physics. It compares the content with what the cooked folder has, and
returns the key of the data that is there or that it has added.

Preparing data is heavy work, which
[belongs on the thread pool](importing/import-jobs.md#the-idea). Today it runs
on the import thread, for shapes and for scenes. While Jolt works on a large
mesh, no other import goes on, and a wish to cancel is not heard:
[#194](https://github.com/abdes/DroidNet/issues/194).

### Shapes

A box is three numbers, and any backend builds it at once. The surface of the
arch is thousands of triangles that must be sorted into a structure for quick
searches. The backend does this during the cook and saves the result. In the
running game it only reads it back.

| Described by numbers                                                                | Needs prepared data                      |
| ----------------------------------------------------------------------------------- | ---------------------------------------- |
| Sphere, capsule, box, cylinder, cone, plane, world boundary, compound of any others | Convex hull, triangle mesh, height field |

- **A hull or a mesh** names a cooked geometry, and takes the triangles of its
  first level of detail. It is a copy, made when the shape is cooked. A later
  change of the geometry does not reach the shape until the shape is cooked
  again (S5). Points that no triangle uses do not count for a hull.
- **A height field** has its heights in the author's file. A place without a
  height is a hole.
- **A compound** is a list of other shapes, each with its place. Only those of
  its parts that need prepared data have it.

All parts of a shape are prepared before any of them is stored. If one fails,
nothing of the shape is written.

### Bindings

The file is first read by itself: its form, its values, and what the chosen kind
of joint can use. Then the bindings meet their scene:

1. The scene is the one that is being cooked in the same import, or else one
   that is already cooked.
2. Every node must exist in it. Every name must lead to an asset of the right
   kind.
3. Joints, vehicles and soft bodies are built as the backend knows them, and
   saved as prepared data. As with shapes, all are built before one is stored.
4. The physics scene is written, with the key of its scene, the number of nodes
   and the hash of the
   [node layout](../physics/physics-scene.md#how-physics-names-nodes).

### Prepared data belongs to one backend

Shapes with prepared data, joints, vehicles and soft bodies are stored as the
backend writes them. Each piece of data says which backend and which kind it is,
and is never handed to another. The rest of a physics scene is in the engine's
own terms, except for a few settings that exist in one backend only. They are
kept apart in each binding, and the physics scene records once which backend
they are for.

So a physics scene is cooked for one backend. To support a second one, the same
sources are cooked a second time into another package. One package for both
would carry data that no player uses, and a scene must have only one physics.

Prepared data is named by its content. Two scenes with the same hinge use one
copy (S11). A shape can never be paired with data that was made for an older
version of it, because other data has another name.

The backend trusts what it reads: damaged bytes can crash it. So the
[loader](../content/asset-loader.md) compares each prepared data with the
SHA-256 of its row, and refuses it when they differ. When the version of the
backend changes, the engine does not build until somebody has raised the
versions of shapes and physics scenes. Content of the old version is then
refused, and cooked again.

### Soft bodies

The author names a geometry, and the cook turns its surface into points that are
held together. A geometry made for drawing is not a good body as it is, so the
cook cleans it and checks the rest.

**Points at the same place become one.** A drawn mesh repeats a point wherever
its texture has a seam or an edge is sharp. As separate points they would drift
apart, and the flag would tear along every seam. Triangles without an area, and
points that no triangle uses, are left out.

**The surface must be one sound piece:**

- An edge belongs to at most two triangles, and the two face the same side.
  Otherwise nobody can say which side is out.
- All triangles are connected. Two loose pieces are two bodies, and it is not
  known which of them the author meant (S6).
- If the body is filled with pressure, it is closed and faces outward. Pressure
  needs a volume to push against.

**Pins name points of the author's mesh**, not of the reduced one. They stay
right, however many points were joined. A pin on a point that no triangle uses
is refused, since it would hold nothing. If the artist exports the flag again
with its points in another order, the pins must be chosen again.

### What the cook refuses

The cook refuses what it can know to be wrong, so that the running game does not
have to look for it:

- a name that leads to nothing, or to an asset of another kind;
- a node that the scene does not have;
- a second binding of the same kind on a node, except joints;
- a value out of its range, or too large for the cooked form;
- a value that the chosen kind does not use, such as a radius for a box, or a
  limit on an axis around which a hinge does not turn;
- a soft-body surface or a pin that breaks the rules above;
- settings for another backend than the one that is cooked for;
- a feature that the engine does not have (S7).

The last one matters most to the author. A setting that is accepted and does
nothing is found much later, by someone who watches a gate that never breaks.
Refused today for this reason: joints that break
([#132](https://github.com/abdes/DroidNet/issues/132)), the starting state of a
motor ([#134](https://github.com/abdes/DroidNet/issues/134)), whether joined
bodies collide ([#135](https://github.com/abdes/DroidNet/issues/135)) and
skinned soft bodies ([#137](https://github.com/abdes/DroidNet/issues/137)).

Not refused yet, though they should be: a second body on a node, with which the
physics does not start in the game
([#173](https://github.com/abdes/DroidNet/issues/173)), a layer above 31
([#159](https://github.com/abdes/DroidNet/issues/159)), and
[settings that nothing obeys](../physics/physics-scene.md#what-has-no-effect-yet).

A message carries a code: `physics.material.…`, `physics.shape.…` or
`physics.sidecar.…`. When the fault is in one entry of the file, it also gives
the place in the file. The faults of one step are all reported at once.

The reader in the game checks the rules of the format again, because it cannot
know who wrote the bytes.

### Walk through: the courtyard gets another lamp

The designer adds a lamp at the end of the scene. No crate has changed, but the
node layout has.

```mermaid
flowchart TD
  lamp([Lamp added]) --> cook{"Physics in the<br/>same folder?"}
  cook -->|from a file| again["1. Cooked again,<br/>published together"]
  cook -->|without a file| stale["2. Refused,<br/>old pair stays"]
  cook -->|none here| other["3. Scene is<br/>published"]
```

1. **The usual case (S3).** The physics was cooked from a file in the project.
   The cooked folder remembers which. The cook of the scene reads that file
   again and checks it against the new nodes. The designer has nothing to do. If
   the file no longer cooks, the scene is not published either, and the message
   is the one of the physics.
2. **Physics without a file (S4).** A tool handed the bindings over with its
   request, and nobody kept them. The cook says which physics is stale, and the
   folder keeps the pair that fits.
3. **Physics in another folder.** The cook of this scene does not know about it,
   so the scene is published. The two are compared again
   [before the physics starts](../physics/physics-scene.md#how-physics-names-nodes),
   and the physics is refused there. Cooking it again repairs this.

If only the light of a lamp changes, the layout stays as it was, and the physics
is not touched (S2).

A package is never built with a physics scene that lacks its scene, and a patch
that replaces one of the two
[carries both](packaging/patches-and-dependencies.md#what-a-patch-carries).

## Decisions

| #   | Decision                                                   | Why                                                                               | Rejected                                                                                                                                                  |
| --- | ---------------------------------------------------------- | --------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Slow work is done by the cook                              | The player does not wait, and a bad mesh fails in front of its author             | Let the backend build hulls and meshes from the geometry at load. No second format would be needed, but it would take that time at every start            |
| D2  | Prepared data is the backend's own                         | The game reads it back as it is                                                   | A neutral form of our own. It would have to be converted at load, which is the slow work that the cook is there to remove                                 |
| D3  | A scene that changes takes its physics along               | The folder never holds a pair that does not fit                                   | Warn, and leave the second cook to the author. Until then the folder would hold a scene whose physics is refused                                          |
| D4  | What the engine cannot do is refused                       | The author learns it at once                                                      | Accept it and ignore it, so that files are ready for later. The author believes that the gate can break                                                   |
| D5  | Soft bodies join points, and pins name the author's points | The author sees the points of the own mesh, and no seam tears                     | Use the drawn mesh as it is: it tears at every seam. Or pins on the joined points: the author cannot see their numbers                                    |
| D6  | Authors describe, only the cook makes prepared data        | A file in the engine's terms can be read, checked, and cooked for another backend | Files of the backend that an author names in a binding. Nobody could read or check them, and they would be worthless with the next version of the backend |

## Limits

- **Only an authored scene takes its physics along.** The cook of a scene file
  does it. An imported model does not: when its nodes change and physics was
  cooked for its scene, the import is refused as stale. Physics belongs to
  [authored scenes](../runtime/scene-composition.md), not to models.
- **Nodes are named by position in the author's file too.** If a lamp is
  inserted before the crates, the physics is cooked again and fits the new
  layout, but the numbers in the file still count the old one. Whoever writes
  the scene must write its physics along with it
  ([#158](https://github.com/abdes/DroidNet/issues/158)).
- **A new version of a backend** can mean that prepared data must be cooked
  again. The engine cannot convert it, since it does not know what is inside.
- **Versions.** Materials, shapes and physics scenes each have one version. A
  reader accepts only its own, and content is cooked again from its sources.
