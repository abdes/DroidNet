# Cooking geometry

- **Purpose:** How a geometry that somebody describes becomes one that the game
  draws.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

Most shapes come with a model. Some do not: a program computes them, or they are
as simple as a box. For these, somebody writes a short text. It names the
buffers with the points, or a generator that makes them, and says what is drawn
from them, with which material. The cook finds everything that is named, checks
that it fits together and can be drawn, and stores the result.

What a geometry holds is explained in
[geometry asset](../content/geometry-asset.md). How the meshes of a model are
built is [meshes of models](model-meshes.md). How a cook runs and publishes in
general is [importing](importing/README.md). This page has only what is special
when a described geometry is cooked.

## Why

A program of the studio has computed the quay of the harbour. It wrote the
vertices and the indices, [ready for the graphics card](buffers.md). The quay
has steps of old stone and a wall of new stone, and a simple version for the
view from the sea.

Bytes do not say any of this. Which part is the steps? Which material do they
wear? Which of the two versions is the simple one, and from where is it good
enough? The program knows, and must be able to say it in a text that any
language can write.

The bollards on the quay need even less: a cylinder, so high and so thick. To
open a modelling program for that would be absurd.

And whoever writes such a text makes mistakes. An index that leads past the last
vertex makes the card read foreign memory. That must be found on the author's
desk.

## What happens

| #   | Situation                                                | What the author sees                                                                                     |
| --- | -------------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| S1  | The quay is cooked                                       | Describes two levels, two surfaces and their materials. A scene can use it                               |
| S2  | A bollard is wanted                                      | Names the generator and the measures. No buffer, no bounds                                               |
| S3  | The buffers are of no use to anybody else                | Describes them in the same text. One job cooks everything                                                |
| S4  | An index leads to a vertex that does not exist           | The cook refuses, and names the view                                                                     |
| S5  | The material of the wall does not exist                  | The cook refuses. The old quay stays                                                                     |
| S6  | The program has computed a new quay                      | Cooks the buffers and the geometry again. The [old one is whole](buffers.md#the-quay-changes) until then |
| S7  | A box is too small for what is in it                     | The cook refuses. The game would let the steps vanish at the edge of the picture                         |
| S8  | Three things in the text are wrong                       | All three are reported at once, each with its place                                                      |
| S9  | A geometry of another folder has the same vertices       | They cannot be borrowed. The author uses that geometry, or cooks the bytes here too                      |
| S10 | The quay shall not cast a shadow, unless a scene says so | Says so for the surface                                                                                  |

## The idea

**The author says what belongs together. The cook proves that it can be drawn.**

- The author's numbers are taken as they are. The cook neither improves nor
  completes a mesh: whoever computed it had a reason.
- What the game would refuse, the cook refuses, by the same rules and with the
  place in the text.
- For a shape that is made by a generator, the cook knows everything, so the
  author states nothing that could be wrong.

```mermaid
flowchart LR
  text(["Description"]) --> read["Read the<br/>text"]
  read --> find["Find buffers<br/>and materials"]
  read --> make["Make shapes<br/>by recipe"]
  find --> fit["Do they fit<br/>together?"]
  make --> fit
  fit --> store[("Geometry")]
```

## Terms

_Level_, _submesh_, _view_, _surface_, _bounds_, _policy_ and _shape by recipe_
are explained in [geometry asset](../content/geometry-asset.md#terms), _buffer
view_ in [buffer](../content/buffer.md#terms). This page adds:

- **Description**: the text about one geometry, `*.ogeo.json`.
- **Own buffer**: one that is described in the text of the geometry.

## Design

### Parts

| Part                                                                              | It decides                                              | It refuses to                         |
| --------------------------------------------------------------------------------- | ------------------------------------------------------- | ------------------------------------- |
| [Reader](../../src/Oxygen/Cooker/Import/Internal/GeometrySource.h)                | Whether a text is valid by itself                       | Open a buffer, or look for a material |
| [Job](../../src/Oxygen/Cooker/Import/Internal/Jobs/GeometryDescriptorImportJob.h) | What each name leads to, and whether all fits together  | Change a vertex                       |
| [Submitter of buffers](buffers.md#parts)                                          | Whether the bytes of an own buffer fit their text       | Know that a geometry asked            |
| [Mesh rules](../../src/Oxygen/Data/MeshBufferRules.h)                             | Whether a view can be drawn                             | Know if the cook or the game asks     |
| [Defaults](../../src/Oxygen/Cooker/Import/Internal/GeometryDefaults.h)            | What holds for a surface or a policy that is not stated | Know where the geometry comes from    |
| [Last step](../../src/Oxygen/Cooker/Import/Internal/Pipelines/GeometryPipeline.h) | Which references the geometry has                       | Judge what it is given                |

What they promise:

- **The reader** opens no other file. A tool can ask it about a text that was
  never saved.
- **The job** publishes a geometry with its own buffers, or nothing.
- **The last step** is shared with models. It puts the numbers of the buffers
  into the record, lists all references, and gives it to the one
  [encoder](../../src/Oxygen/Data/GeometryEncoder.h). So both kinds of geometry
  have the same bytes for the same content.

### What the author states

| About     | States                                               | If it is absent                          |
| --------- | ---------------------------------------------------- | ---------------------------------------- |
| A level   | Its kind, and its two buffers or its generator       | Refused                                  |
|           | Its bounds, if it has buffers                        | Refused                                  |
| A submesh | The identity of its surface, its material, its views | Refused                                  |
|           | Its bounds                                           | Those of the level                       |
| A view    | The name of a buffer view                            | Refused                                  |
|           | Its bounds                                           | Those of the submesh                     |
| A surface | Whether it is visible, and casts a shadow            | What the scene says for any object: both |
| The whole | A policy for its levels                              | Always the finest level                  |
|           | Its bounds                                           | A box around all levels                  |

**A view is one name.** The steps are called `steps` in the vertex buffer and
`steps` in the index buffer. The geometry says `steps` and means both ranges.
`__all__` is all of both, and the only name for a shape by recipe.

**The identity of a surface** is made once, by the author or their program, and
is kept in the text. This is the only thing in it that must never be changed
without a reason: a scene that gave the wall another material finds it by this.
Two submeshes with one identity are one surface, also in different levels.

**Bounds.** The steps are drawn as one view with one box. A program that knows
the box of each part should say so, because the renderer
[leaves out](../content/geometry-asset.md#levels-submeshes-and-views) what is
not in the picture. A box that is not stated is the one above it, which is right
and not tight.

### Finding what is named

**Buffers** must be in the folder that the job writes, because the geometry
[names their rows](../content/buffer.md#names-and-views). One in another folder
is refused (`geometry.buffer.foreign_root`), and the message says what to do
instead (S9). If two folders have a buffer of this name, the cook does not
choose: it reports both.

**Materials** may come from any folder that the job can read, since they are
named by a key. Here a missing one is an error (S5), while a
[missing image](materials.md#names-become-images) of a material is a warning. A
wall without an image is a grey wall. A wall without a material is nothing that
can be drawn.

So buffers and materials are cooked first, and the manifest
[states this](importing/import-jobs.md#order-between-jobs).

### What is checked, and when

1. **The text by itself.** Its form; each box inside the one above it; surfaces
   that exist and are listed once; a policy whose borders are in order, and that
   fits the number of levels.
2. **Each buffer by itself.** It says that it is for vertices, or for indices. A
   vertex has [the one form](../content/geometry-asset.md#a-vertex), and no
   place, normal or image coordinate that is not a number. An index has 16 or 32
   bits. The four buffers of a skin fit the number of vertices and of joints.
3. **Each view.** Its ranges lie in the buffers, it holds whole triangles, each
   index leads to one of its vertices (S4), and its box holds its points (S7).

The last two read every vertex and every index. For a large mesh this takes
longer than all the rest. It is done here because here somebody can correct it.
The game checks the same when it
[binds the buffers](../content/geometry-asset.md#walk-through-the-ship-loads),
because a file can be damaged on its way.

In each step, all faults are reported before the job ends (S8).

### Shapes by recipe

The cook makes the shape once, to count its points and to measure it, and then
throws it away. Stored are the name of the generator and its numbers. So the
text has no bounds (S2), and one that states them is refused: there would be two
answers to one question.

A generator that cannot make the shape says so here. A capsule that is shorter
than it is thick is an example.

### Walk through: the quay

```mermaid
sequenceDiagram
  participant buffers as Submitter
  participant job as Job
  participant index as Cooked folders
  Note over job: 1. Reads the text
  job->>buffers: 2. Four own buffers
  buffers-->>job: Rows and bytes
  Note over job: 3. Checks buffers<br/>and views
  job->>index: 4. Two materials
  index-->>job: Two keys
  Note over job: 5. Encodes, emits<br/>and publishes
```

1. The job reads `Quay.ogeo.json`: two levels, each with the submeshes `steps`
   and `wall`.
2. The text describes four buffers, two for each level. The
   [submitter](buffers.md) reads, checks and stores them, and gives back their
   rows. It keeps the bytes of vertices and indices for the next step, so they
   are not read twice.
3. The job checks the buffers and the four views.
4. It finds the two materials in the index of the folder.
5. The last step binds the rows and encodes the geometry. Geometry and buffers
   are published together (S1).

**When it fails (S4).** The program counted the indices of the wall from the
start of the buffer, and not from the first vertex of the wall. Step 3 finds an
index of 40,100 in a view of 9,000 vertices, and refuses with
`geometry.buffer.view_invalid` at `/lods/0/submeshes/1/views/0/view_ref`.
Nothing was published, so the buffers that step 2 stored belong to nobody, and
the harbour keeps its old quay.

### What is not so yet

The code departs from this design in these places:

- **A box is not compared with the points in it** (S7). A quay of one metre with
  a box of ten centimetres is cooked, and vanishes when the box leaves the
  picture ([#215](https://github.com/abdes/DroidNet/issues/215)).
- **A view may end within a triangle.** Four indices are accepted, and the last
  one is never drawn ([#216](https://github.com/abdes/DroidNet/issues/216)).
- **A policy is not compared with the levels.** A fixed level 5 of a geometry
  with one level is cooked, and so are borders for only two of three levels. The
  third is then never shown
  ([#217](https://github.com/abdes/DroidNet/issues/217)).
- **Only the first fault is reported** when it is one that the schema cannot
  find. Two missing materials take two cooks (S8)
  ([#218](https://github.com/abdes/DroidNet/issues/218)).
- **Two names are dropped without a word:** that of a view, and that of a level
  with a shape by recipe ([#219](https://github.com/abdes/DroidNet/issues/219)).

## Decisions

| #   | Decision                                        | Why                                                                                | Rejected                                                                                                           |
| --- | ----------------------------------------------- | ---------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------ |
| D1  | The mesh is taken as it is                      | Its maker ordered and split it for a reason, and may count on it                   | Improve it like the meshes of models. The author could not find their own numbers again                            |
| D2  | A fault is refused, never repaired              | The author is there                                                                | Drop bad triangles with a warning, as for models. A program that writes wrong indices would never be corrected     |
| D3  | The author gives the identity of each surface   | Only the author knows that it is the same wall as last week                        | Compute it from the name or the place. It would change when nobody meant it to                                     |
| D4  | One name for the ranges of vertices and indices | They belong together, and two names could be mixed up                              | Two names, or four numbers, in the geometry                                                                        |
| D5  | Bounds of a mesh are stated, and checked        | The author may know that it will move. The check finds a box that is wrong         | Compute them always. A mesh that moves would be cut                                                                |
| D6  | Bounds of a recipe are never stated             | The cook knows them exactly                                                        | Allow them, and compare                                                                                            |
| D7  | Buffers of another folder cannot be borrowed    | A row means something only in its own folder. Sharing whole geometry does the same | Copy the bytes on the way. The same quay would be in two folders, and [each would age alone](buffers.md#decisions) |
| D8  | A missing material is an error                  | The geometry could not be [loaded](../content/geometry-asset.md#decisions)         | A grey one in its place. Nobody would look for it again                                                            |
| D9  | No command for a single geometry                | It needs buffers and materials first, and only a manifest can state this           | A command that works for those who remember the order                                                              |

## Limits

- **The buffers of the text are in memory** together with the ones that are read
  again to be checked. A quay with 2 GiB of vertices needs that much.
- **The text may name 8 levels.** Submeshes and views have no limit of their
  own.

## Reference

The
[schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.geometry-descriptor.schema.json)
has all fields, those of a skin included. The
[policies](../../src/Oxygen/Cooker/Import/Schemas/oxygen.lod-policy.schema.json)
have a schema of their own, because scenes use them too. The
[generators](../content/geometry-asset.md#reference) are listed with their
parameters.

The nearer level of the quay, in the folder `Geometry`, with buffers that a
[container](buffers.md#reference) describes:

```json
{
  "name": "Quay",
  "lods": [
    {
      "name": "near",
      "mesh_type": "standard",
      "bounds": { "min": [-40, -6, -3], "max": [40, 6, 2] },
      "buffers": { "vb_ref": "quay_vb.obuf", "ib_ref": "quay_ib.obuf" },
      "submeshes": [
        {
          "surface_id": "018f8f8f-1111-7111-8111-111111111111",
          "name": "steps",
          "material_ref": "../Materials/OldStone.omat",
          "views": [{ "view_ref": "steps" }]
        }
      ]
    }
  ],
  "surfaces": [
    {
      "surface_id": "018f8f8f-1111-7111-8111-111111111111",
      "casts_shadows": false
    }
  ]
}
```

A bollard:

```json
{
  "name": "Bollard",
  "lods": [
    {
      "name": "only",
      "mesh_type": "procedural",
      "procedural": {
        "generator": "Cylinder",
        "mesh_name": "bollard",
        "params": { "segments": 24, "height": 0.6, "radius": 0.15 }
      },
      "submeshes": [
        {
          "surface_id": "018f8f8f-2222-7222-8222-222222222222",
          "material_ref": "../Materials/Iron.omat",
          "views": [{ "view_ref": "__all__" }]
        }
      ]
    }
  ]
}
```

The job has the kind `geometry-descriptor`, with the `virtual_path` of the
geometry.
