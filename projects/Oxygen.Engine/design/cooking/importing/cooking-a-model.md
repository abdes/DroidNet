# Cooking a model

- **Purpose:** How one file with hundreds of images, meshes and materials is
  cooked in the right order, fast, and within bounded memory.
- **Status:** Built.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

This is the part of [importing content](README.md) for glTF and FBX files. A
model becomes many cooked things that refer to each other. The job first writes
down all of them with what each one waits for, and then cooks whatever is ready.
Nothing waits without need, nothing starts too early, and a full pipeline slows
the job down instead of filling the memory.

## Why

The ship has forty images, twelve materials and thirty meshes. A material holds
the number of the row in which its image was stored, so the image must be stored
first. A mesh holds the key of its material. The scene that puts the ship
together holds the keys of all meshes.

One after the other would be correct, and slow: the meshes would wait while
forty images are compressed, although they do not need them. All at once would
be wrong, because a material would ask for the row of an image that is not there
yet. And whoever writes the order by hand in code writes it again for each new
kind of content.

## What happens

| #   | Situation                                                 | What the artist sees                                                                                   |
| --- | --------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| M1  | The ship is imported                                      | Images and meshes progress side by side. The scene comes last.                                         |
| M2  | An image is missing or damaged                            | A warning. The ship is imported, with the error texture there.                                         |
| M3  | Two materials use the same image in the same way          | It is cooked once.                                                                                     |
| M4  | The artist wants the hull to use the project's own steel  | The material of the file is replaced by that one. It is not cooked, nor is an image that only it used. |
| M5  | Only the meshes are wanted                                | Only they are made, with the default material.                                                         |
| M6  | A mesh cannot be cooked                                   | The import fails and names the mesh. The published ship stays.                                         |
| M7  | The model has one image of 8,192 by 8,192 pixels          | It takes long. Everything that does not need it goes on.                                               |
| M8  | The scene was given scripts by hand after the last import | They are still there.                                                                                  |

## The idea

**First write down what there is to do and what it waits for. Then do whatever
is ready.**

- The list knows the order and nothing of ships. The adapters know the file
  formats and nothing of order.
- Each finished piece makes others ready. So the order comes from the model
  itself.

```mermaid
flowchart LR
  sail["Image:<br/>sail"] --> canvas["Material:<br/>canvas"]
  wood["Image:<br/>wood"] --> planks["Material:<br/>planks"]
  hullmesh["Mesh:<br/>hull"] --> hull["Geometry:<br/>hull"]
  planks --> hull
  sailmesh["Mesh:<br/>sail"] --> sailgeo["Geometry:<br/>sail"]
  canvas --> sailgeo
  hull --> scene["Scene:<br/>ship"]
  sailgeo --> scene
```

## Terms

- **Adapter**: the code that understands one file format. It turns the file into
  pieces of work that no longer depend on the format.
- **Piece**: one thing to cook: an image, a material, a mesh, a geometry or a
  scene.
- **Plan**: all pieces of one import, with what each one waits for.
- **Mesh**: the vertices and indices, cooked. **Geometry**: the asset that names
  the mesh data and the materials of its surfaces.
- **Ready**: all that a piece waits for is finished.
- **Emit**: hand a cooked result over to be written, and learn its number or
  key.

## Design

### Parts of this part

| Part                                                                                                                                                      | It decides                            | It refuses to                     |
| --------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------- | --------------------------------- |
| Adapter, for [glTF](../../../src/Oxygen/Cooker/Import/Internal/gltf/GltfAdapter.h) and [FBX](../../../src/Oxygen/Cooker/Import/Internal/fbx/FbxAdapter.h) | What the file means                   | Cook, or decide an order          |
| [Planner](../../../src/Oxygen/Cooker/Import/Internal/ImportPlanner.h)                                                                                     | Which piece is ready                  | Know what a piece holds           |
| [Dispatcher](../../../src/Oxygen/Cooker/Import/Internal/WorkDispatcher.h)                                                                                 | What is handed to which pipeline next | Know the format of the source     |
| [Pipelines](import-jobs.md#parts-of-this-part)                                                                                                            | How a piece is cooked                 | Write files, or know other pieces |

What they promise:

- **An adapter** reads the file once. All that is made from the file comes from
  that one reading. Adding a format means adding an adapter.
- **The planner** guesses nothing. The job tells it each dependency. Its order
  is the same for the same model at every import. A circle, or a piece of a kind
  that nobody can cook, is a mistake in the code and ends the program; no file
  of an artist can cause one.
- **The dispatcher** hands in a piece only when it is ready and its pipeline has
  room. It returns when every piece is finished, or when the first one has
  failed and all work in flight has ended.

### Writing the plan

1. The adapter lists the images and the materials.
2. The settings are applied: materials that the artist replaced, and kinds of
   content that are not wanted. What nothing needs any more leaves the list.
3. The meshes are added. Each becomes two pieces: the mesh and its geometry.
4. The scene is added.
5. The dependencies are stated.

| Piece    | Waits for                                                   |
| -------- | ----------------------------------------------------------- |
| Image    | Nothing                                                     |
| Mesh     | Nothing                                                     |
| Material | The images that it uses                                     |
| Geometry | Its mesh, and the materials of its surfaces that are cooked |
| Scene    | All geometries                                              |

A mesh and its geometry are apart because the mesh is the slow half and needs no
material. While images are compressed, meshes are optimised. The geometry only
puts the material keys into a small record, which takes no time.

### Doing the work

```mermaid
stateDiagram-v2
  [*] --> Waiting
  Waiting --> Ready: last need finished
  Ready --> Cooking: pipeline has room
  Cooking --> Written: result emitted
  Cooking --> Failed: cannot be cooked
  Written --> [*]
  Failed --> [*]
```

The dispatcher takes ready pieces from each kind in turn, not all images first.
Otherwise forty images would fill the threads while a mesh that could go beside
them waits.

When a result arrives, it is emitted at once and its memory is given back, and
the pieces that waited for it are told. They need its number or key only, never
its bytes.

If nothing is in work, nothing is ready and something is still missing, the plan
can never finish. If something is ready and no pipeline will ever take it, the
same is true. Both end the import with an error (`import.plan.deadlock`,
`import.plan.capacity_blocked`) instead of waiting for ever.

### What a failure costs

| What fails                | What happens                                                                                             |
| ------------------------- | -------------------------------------------------------------------------------------------------------- |
| An image                  | A warning. The materials that use it get the error texture, or a plain one when the settings ask for it. |
| A material, mesh or scene | The import fails. Work in flight ends, and nothing is published.                                         |
| The file of the model     | The same. This includes a separate file that holds its meshes.                                           |

An image can be wrong without harm to the shape of the ship, and the error
texture shows where it belongs. A ship without its hull is not a ship.
Publishing it would replace a good one by a broken one.

### What the last import left

Importing the ship again makes its scene anew from the file. But someone may
have given it scripts since, from a file beside it. The new scene takes them
over from the one that it replaces. How this stays safe when both happen at the
same time is part of
[publishing](publishing-results.md#two-jobs-change-one-scene).

The nodes of the ship keep their identity as well, see
[model imports](model-imports.md#the-parts-of-a-model-keep-their-identity).

## Decisions

| #   | Decision                                            | Why                                                                                             | Rejected                                                                                    |
| --- | --------------------------------------------------- | ----------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------- |
| D1  | A plan that is written before the work              | The whole amount is known, for the progress and for finding what can never finish.              | Start pieces while the file is read. It begins earlier, and nobody knows how much there is. |
| D2  | The job states dependencies, the planner finds none | Only the job knows that a replaced material needs no image.                                     | Let the planner look into the pieces. It would have to know every kind.                     |
| D3  | Kinds take turns                                    | Images and meshes load the machine in different ways, and the longest chain gets started early. | First come, first served. Images are listed first, so meshes would come last.               |
| D4  | The plan orders one model only                      | Between jobs, other rules hold: a job can be skipped, repeated, or run on another day.          | One plan for a whole batch. A failure in one model would touch all others.                  |
| D5  | The scene waits for all geometries                  | It is one small piece at the end. Waiting only for those that it uses would save nothing.       | Exact dependencies.                                                                         |

## Limits

- The data of the source stays in memory until the plan is done.
- What is cooked and not yet written is bounded by the
  [room of each pipeline](import-jobs.md#room-for-work).
- The order in which results are written differs from one import to the next.
  Nothing may depend on it.
