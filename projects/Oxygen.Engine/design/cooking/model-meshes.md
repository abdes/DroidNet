# Meshes of models

- **Purpose:** How the meshes of a glTF or FBX file become geometry: what is
  kept, what is computed, and what happens to damaged data.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so. Movement is not
  imported yet ([#48](https://github.com/abdes/DroidNet/issues/48)).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

A model file holds meshes as its program needed them: faces with any number of
corners, its own axes, normals or none, sometimes a triangle that leads nowhere.
The cook makes geometry of them that the graphics card draws fast. The shape is
the artist's and stays. The order, the division and the missing parts are the
cook's work. What cannot be drawn is left out with a warning, and the rest of
the ship arrives.

What a geometry holds is explained in
[geometry asset](../content/geometry-asset.md). The order in which images,
materials and meshes of a model are cooked is
[cooking a model](importing/cooking-a-model.md). A geometry that somebody
describes by hand is [another subject](geometry.md).

## Why

The ship comes from a modelling program. Its hull has a million triangles, in
the order in which the artist drew them. The program counts height along Y, the
engine along Z. The sail has normals; the rope has none, because the artist
relied on what the program shows. The hull has a normal map that was made for
exact directions along its surface. Four triangles of the anchor were lost in a
crash and have corners at "not a number".

The renderer refuses a mesh for one such corner. It draws a million triangles in
a bad order at half the speed. Without the right directions along the surface,
the normal map lights the planks from the wrong side.

The artist knows none of this, and sees the ship look right in their program.
They expect to see the same in the harbour.

## What happens

| #   | Situation                                                 | What the artist sees                                                                                     |
| --- | --------------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| S1  | The ship is imported                                      | It stands upright, in its real size, and looks as in the program                                         |
| S2  | The rope has no normals                                   | FBX: smooth, with the hard edges that the file states. glTF: flat faces, as that format demands          |
| S3  | A normal map needs directions that the file does not have | They are computed as the programs do that make normal maps                                               |
| S4  | The directions in the file contradict its image           | They are computed again, with a warning                                                                  |
| S5  | Triangles of the anchor are damaged                       | They are left out, with a warning that counts them                                                       |
| S6  | A mesh has nothing left that could be drawn               | It is left out, with a warning. The rest of the ship is imported                                         |
| S7  | The artist made three levels of the hull                  | One geometry with three levels. No scene has to be told                                                  |
| S8  | The artist made one level, and wants more                 | Asks for it in the settings. Up to seven simpler ones are made                                           |
| S9  | A mesh cannot be simplified as far as asked               | It gets fewer levels, with a note that says why                                                          |
| S10 | One part of a mesh has normals and another has none       | Each part keeps what it has                                                                              |
| S11 | A sailor has a skeleton                                   | The mesh keeps its joints. It is shown as it was bound, with a warning                                   |
| S12 | A mesh is imported again after a change                   | What a scene decided for its surfaces [is kept](importing/model-imports.md#surfaces-keep-their-identity) |

## The idea

**The shape is the artist's. Everything else is made anew, by one way for all
formats.**

- An adapter says what the file means and nothing more. After it, a hull from
  FBX and one from glTF are treated alike.
- What the file states is kept if it can be used. What it does not state is
  computed. What it states wrongly is dropped with a warning.
- Whatever is computed is computed last, on the triangles that will be drawn.

```mermaid
flowchart LR
  file(["Model file"]) --> adapter["Adapter"]
  adapter --> corners["Take apart<br/>into corners"]
  corners --> levels["Simplify<br/>for levels"]
  corners --> complete["Normals,<br/>tangents"]
  levels --> complete
  complete --> weld["Join equal<br/>corners"]
  weld --> split["Split and<br/>order"]
  split --> geometry[("Geometry<br/>and buffers")]
```

## Terms

_Level_, _submesh_, _view_ and _surface_ are explained in
[geometry asset](../content/geometry-asset.md#terms). This page adds:

- **Corner**: one corner of one triangle, with all that belongs to it. Two
  triangles that meet have corners of their own at the same place.
- **Join**: make one vertex of corners that are equal in everything.
- **Tangent frame**: the two directions along a surface that belong to the right
  and to the bottom of an image. A normal map is read in them.
- **Bake**: apply the place and turn of a node to the points of its mesh, so
  that the node needs neither.

## Design

### Parts

| Part                                                                                                                                               | It decides                                               | It refuses to                       |
| -------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------- | ----------------------------------- |
| Adapter for [glTF](../../src/Oxygen/Cooker/Import/Internal/gltf/GltfAdapter.h) and [FBX](../../src/Oxygen/Cooker/Import/Internal/fbx/FbxAdapter.h) | Which meshes there are, and what their numbers mean      | Compute what the file does not have |
| [Names of levels](../../src/Oxygen/Cooker/Import/Internal/ModelLodNames.h)                                                                         | Which nodes are levels of one shape                      | Know the format                     |
| [Baking plan](../../src/Oxygen/Cooker/Import/Internal/MeshTransformBake.h)                                                                         | Which geometry a node shows, and what is baked into it   | Touch a point                       |
| [Mesh build](../../src/Oxygen/Cooker/Import/Internal/Pipelines/MeshBuildPipeline.h)                                                                | Every step from corners to buffers                       | Know the format, or write files     |
| [Tangents](../../src/Oxygen/Cooker/Import/Internal/Pipelines/GeometryPipeline_tangents.h)                                                          | The tangent frames, and whether those of a file are good | Change a normal                     |
| [Levels](../../src/Oxygen/Cooker/Import/Internal/LodGeneration.h)                                                                                  | Which triangles a simpler level has, and how wrong it is | Move a point                        |
| [Joining and ordering](../../src/Oxygen/Cooker/Import/Internal/MeshOptimization.h)                                                                 | Which corners are one vertex, and the order for the card | Change what is seen                 |
| [Surfaces](../../src/Oxygen/Cooker/Import/Internal/SurfaceAllocation.h)                                                                            | The identity of each surface                             | Look at points or at materials      |
| [Last step](geometry.md#parts)                                                                                                                     | Which references the geometry has                        | Judge the mesh                      |

What they promise:

- **An adapter** gives points in the axes and the unit of the engine, and
  triangles only. It says for each range of triangles which material of the file
  it wears.
- **The mesh build** runs on the thread pool, one mesh for each worker. The same
  source gives the same bytes. It listens to a cancellation between its steps,
  and then gives nothing.
- **The last step** reads the finished geometry with the loader of the game. A
  geometry that the game would refuse is never published.

A mesh is cooked in two pieces, buffers first. The
[reason](importing/cooking-a-model.md#writing-the-plan) is the order of work in
a model.

### Axes and unit

The engine has Z up, looks along −Y, and counts in metres. The adapter turns the
points themselves, and the nodes accordingly. It would be easier to put one turn
at the top of the scene. But then the hull alone, without its nodes, would lie
on its side.

glTF states its axes and its unit in the format. An FBX file states them in the
file. If it does not, the import takes what is usual for FBX, height along Y and
centimetres, and warns. The settings can overrule the file. An artist whose
program writes a wrong unit can state a factor, or keep the numbers as they are.

An image begins at its top in the engine and at its bottom in FBX, so the
adapter turns these coordinates too, and with them the direction that points
down in the image.

### From corners to vertices

1. **Take apart.** Each triangle gets three corners of its own. All that follows
   can treat a corner without asking who else uses it.
2. **Bake**, if there is something to bake.
3. **Normals and tangents**, for those that are missing.
4. **Join.** Corners that are equal in every number become one vertex. A hard
   edge has two normals at one place, so its corners stay apart without anybody
   deciding so.
5. **Split.** A submesh with more than 4,096 triangles is cut into views. The
   triangles are sorted along a
   [curve](https://en.wikipedia.org/wiki/Z-order_curve) that keeps neighbours
   together, and cut every 4,096. Each view is then a compact piece of the hull
   that the renderer can
   [leave out](../vortex/occlusion.md#21-culling-units-and-records). A mesh with
   a skeleton is not cut, because its pieces move apart.
6. **Order.** In each view, triangles and then vertices are ordered so that the
   card finds in its cache what it needs next.

Only the order and the number of vertices change in steps 4 to 6, never the
picture.

### Normals

| Setting       | What the file has is | What it lacks is                                             |
| ------------- | -------------------- | ------------------------------------------------------------ |
| `generate`    | Kept                 | Computed. This is the usual setting                          |
| `preserve`    | Kept                 | Left at "up". For glTF it is computed, as the format demands |
| `recalculate` | Ignored              | Computed for everything                                      |
| `none`        | Ignored              | Left at "up"                                                 |

A normal is computed from the triangles around a point. Two of them share it if
they share an edge there and the angle between them is at most 60 degrees, or
the angle in the settings. Large triangles count more. So a cube keeps its
edges, and a ball is round.

What the format says goes before the angle (S2). glTF demands flat faces for a
mesh without normals, so the angle is 0, unless the artist asks for
`recalculate`. An FBX file may state which edges are hard; then this counts.

What is missing is decided for each part of a mesh that wears one material
(S10). A sail that has normals keeps them, also when the rope in the same mesh
has none.

### Tangent frames

A normal map holds directions relative to its image. To use them, the renderer
must know for each vertex which way the image runs along the surface. If this is
computed in another way than by the program that made the image, faint seams
appear. All these programs use one method, MikkTSpace, so the import uses its
[original code](../../src/Oxygen/Cooker/Import/Internal/mikktspace), unchanged
(S3). glTF demands the same.

The settings are the same four as for normals. The frames follow the UV set that
the normal map of this surface is read with.

**Those of the file are tested** (S4). Some programs write frames that belong to
another image or to no image. A frame is right for a triangle if both its
directions are within 45 degrees of how the image really runs. If this is so for
90% of the triangles, the file is trusted. If not, frames are computed for
comparison, and are taken if they are right for at least another 10% of all
triangles. Without this second look, a mesh whose normals lean far from its
faces would be changed for nothing: there, no frame can be right.

In the end, each frame is put at right angles, and a corner without a usable one
gets any that fits its normal.

### Levels

**Made by the artist (S7).** glTF has a list of nodes for this, `MSFT_lod`; FBX
has groups. In both, meshes beside each other with names such as `Hull_LOD0` and
`Hull_LOD1` count too. The group becomes one geometry, shown by the node of the
group or of the first level. Each level is brought into the space of this node,
since artists often place the levels side by side.

A level counts if it has a mesh without a skeleton, and no children, camera or
light. The import takes the levels in order, up to the first that does not
count, at most eight, and names those that it leaves out. If there is no usable
first level, the nodes are imported one by one.

A material that is used in several levels is one surface in all of them.

**Made by the import (S8).** If the settings ask for it, each geometry with one
level gets simpler ones: three by default, each with half the triangles of the
one before.

- Each level is made from the original, and not from the level before, so errors
  do not add up.
- Triangles are removed where it is seen least. Normals, image coordinates and
  colours count beside the shape. No point moves, and the open edges of a
  surface stay, so that no crack opens to its neighbour.
- Normals and tangents that the import computes are computed again for each
  level. They belong to its triangles.
- If a level saves less than half of what was asked, it is not worth its place,
  and the row ends there (S9).

A geometry whose levels the artist made is left as it is, with a note.

**When each is shown.** For levels of the import, the error is known: the
largest distance between the simple and the original shape. A level is used when
this distance is smaller than one pixel. For those of an artist nothing is
known. The first border is where the object has a radius of 256 pixels in the
picture, the next at 128, and so on. The way back to the simpler level comes at
80% of the size in both cases. The settings can state another
[policy](../content/geometry-asset.md#which-level-is-shown) for a geometry.

### Baking

By default, a node keeps its place and turn, and the mesh its own middle. An
artist who placed a hundred separate stones may want the stones where they are,
and no nodes with numbers. The setting `bake_transforms_into_meshes` does this.

Two nodes that show one mesh in two places then need two geometries. If they
have the same place, they share one. The names say which node each belongs to.
So baking changes the identity of geometries, and is a choice to make at the
start.

A node is not baked if something depends on it: children, a camera, a light, a
movement, a skeleton. It keeps its transform, with a note. If a node mirrors its
mesh, the triangles are turned round once, or the ship would be seen from
inside.

### Skeletons

The mesh keeps, for each vertex, up to four joints with their weights, and the
pose in which it was bound (S11). If the file has more, FBX keeps the strongest
four and glTF its first set, with a warning.

If the data of a skeleton cannot be right, such as a joint that does not exist,
the mesh is imported without it. A sailor who does not move is better than none.

### Damaged data

The renderer refuses a whole mesh for one bad vertex, and the loader a whole
geometry for one view without triangles. So what is bad is taken out here:

| Found                                    | What happens to it                               | Code                                     |
| ---------------------------------------- | ------------------------------------------------ | ---------------------------------------- |
| A place that is not a number (S5)        | Its triangles are left out                       | `mesh.invalid_positions`                 |
| A corner that does not exist             | The same                                         | `mesh.invalid_indices`, `mesh.index_oob` |
| A normal of length zero, or not a number | The computed one is taken, for this corner only  | `mesh.invalid_normals`                   |
| Image coordinates that are not numbers   | They become zero                                 | `mesh.invalid_uvs`                       |
| A surface without triangles              | It is left out. Its identity is remembered       | `mesh.surface_empty`                     |
| A level without triangles                | It is left out, and the next ones take its place | `mesh.lod_dropped`                       |
| A mesh without triangles (S6)            | It is left out. Its node stays and shows nothing | `mesh.dropped`                           |
| Points, lines, curves, Draco compression | They are left out, by name                       | Several                                  |

This is the [rule of all model imports](importing/cooking-a-model.md): what is
damaged is lost, and nothing else.

### Walk through: the hull

1. The adapter finds a mesh with two materials: `Paint` for the hull and `Rope`.
   It turns the points, and hands over two ranges of triangles.
2. The build gives the surfaces their identities. `Paint` was there last time
   and keeps its own.
3. It takes the triangles apart. `Rope` has no normals and gets them. `Paint`
   has a normal map, but no tangent frames, and gets those.
4. Equal corners are joined: three million become six hundred thousand.
5. `Paint` has a million triangles, and becomes 245 views. `Rope` stays one.
6. The artist asked for levels. The first has half of the triangles, an error of
   2 millimetres, and goes through steps 3 to 5 like the original. The third
   would save only 10%, so there are two.
7. The buffers are hashed and stored. When the materials are ready, the last
   step puts everything into one record, and the loader of the game reads it as
   a test.

**When something is damaged (S5).** Four triangles of the anchor have corners
that are not numbers. Step 3 leaves them out, and the warning says "Dropped 4
triangles". The anchor has a small hole, and the ship is in the harbour. If the
whole anchor were like this, the ship would be there without it (S6).

### What is not so yet

The code departs from this design in these places:

- **A mesh without a single good triangle fails the whole model** (S6). The same
  holds for one level of a mesh
  ([#212](https://github.com/abdes/DroidNet/issues/212)).
- **A surface that is left without triangles fails the import.** The warning
  comes, and then the publication ends with "Surface provenance inventory is
  inconsistent" ([#213](https://github.com/abdes/DroidNet/issues/213)).
- **A glTF mesh loses all its normals if one of its parts has none** (S10). The
  others are then drawn with flat faces, without a warning. Its tangents are
  lost in the same way, and are computed
  ([#214](https://github.com/abdes/DroidNet/issues/214)).

## Decisions

| #   | Decision                                                                                                | Why                                                                                                                                                                                               | Rejected                                                                                                                 |
| --- | ------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| D1  | One build for all formats                                                                               | A hull looks the same from any program, and each improvement helps all                                                                                                                            | A build in each adapter                                                                                                  |
| D2  | The points are turned, not the top of the scene                                                         | A geometry is used without its scene, too                                                                                                                                                         | One turn at the root. Every geometry that is used alone would lie on its side                                            |
| D3  | Everything goes through single corners                                                                  | No step has to ask who shares a vertex                                                                                                                                                            | Work on shared vertices. Each step would have to split some and repair the rest                                          |
| D4  | MikkTSpace, in its original code                                                                        | The images were made with it. "Nearly the same" is seen as seams                                                                                                                                  | A simple method of our own, which is shorter and faster                                                                  |
| D5  | Frames of a file are tested                                                                             | Wrong ones light the ship from the wrong side, and the artist cannot see why                                                                                                                      | Trust them, or never use them. The first shows errors of other programs, the second loses what an artist made on purpose |
| D6  | Views of at most 4,096 triangles                                                                        | Small enough to leave much out, large enough that a million triangles are some hundred steps                                                                                                      | One view for each submesh. A hull would be drawn whole when its bow is in view                                           |
| D7  | Levels are made from the original                                                                       | Errors do not add up                                                                                                                                                                              | From the level before, which is faster                                                                                   |
| D8  | Open edges are not simplified                                                                           | Two surfaces that meet stay together                                                                                                                                                              | Simplify them too. Cracks would open between hull and deck                                                               |
| D9  | Levels are made only when asked                                                                         | They cost time and room, and not each model needs them                                                                                                                                            | Always                                                                                                                   |
| D10 | A level that saves little is dropped                                                                    | It would cost memory for nothing                                                                                                                                                                  | Keep to the number that was asked for                                                                                    |
| D11 | Baking is off by default                                                                                | The middle of an object is where the artist put it, and a door must turn around its hinge                                                                                                         | On, which gives simpler scenes                                                                                           |
| D12 | Damaged parts are left out                                                                              | The file comes from elsewhere, and the rest is worth having                                                                                                                                       | Refuse the model, as for a [description](geometry.md#decisions). There the author is present                             |
| D13 | The finished geometry is read with the loader of the game                                               | It is the only sure proof that the game accepts it                                                                                                                                                | Rules of its own in the cook, which would drift apart                                                                    |
| D14 | A mesh keeps two UV sets. For glTF these are 0 and 1, for FBX the first and the one that an image names | [Vertices hold two](../content/geometry-asset.md#a-vertex). glTF counts its sets, so moving one would make its materials wrong. FBX names them, and the one that is used is not always the second | The first two in both formats                                                                                            |
| D15 | Tangent frames follow the UV set of the normal map                                                      | The directions in the map belong to that set                                                                                                                                                      | Always the first. A normal map on the second would be lit wrongly                                                        |

## Limits

- **A mesh is held several times in memory** while it is built, mostly as single
  corners of 80 bytes. Two are built at a time by default, and 32 can wait. The
  [concurrency](importing/import-jobs.md#room-for-work) of the import can change
  both.
- **A corner where thousands of triangles meet** is slow when normals are
  computed, because each pair of them is compared.
- **Movement, morphing and skeletons** as such are not imported, only their
  traces in the mesh.
