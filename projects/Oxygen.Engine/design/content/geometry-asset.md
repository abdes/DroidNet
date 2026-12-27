# Geometry asset

- **Purpose:** What a cooked geometry holds, what each part of it is for, and
  what the game may rely on.
- **Status:** Partly built. A skinned mesh is loaded with its skin, but nothing
  moves it yet ([#48](https://github.com/abdes/DroidNet/issues/48)).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A geometry is a shape that a scene can show: a ship's hull, a quay, a bollard.
It has the shape in several levels of detail, says which parts of it are one
surface, which material each surface wears, and how large everything is. It does
not hold its points. Those are in [buffers](buffer.md), or are computed when the
geometry is loaded.

How a geometry is made is [cooking geometry](../cooking/geometry.md) for one
that somebody describes, and [meshes of models](../cooking/model-meshes.md) for
one that comes with a model.

## Why

The harbour has a ship, a stone quay and thirty bollards. The hull of the ship
has a million triangles. Seen from the lighthouse it is as large as a thumbnail,
and a million triangles would be wasted on it. Seen from the deck, most of it is
behind the camera, and drawing all of it would be wasted too.

One of the thirty ships in the harbour shall have a rusty hull. The artist picks
the hull, not triangle 40,000 to 90,000, and expects the rust to be there from
near and from afar. Next week the hull is modelled again, with other triangles.
The rust must still be on the hull, and not on the sail.

A bollard is a cylinder. To store its points would take more room than to say
"cylinder, 32 sides".

## What happens

| #   | Situation                                              | What happens                                                                                |
| --- | ------------------------------------------------------ | ------------------------------------------------------------------------------------------- |
| S1  | The ship comes nearer                                  | A finer level takes over. At the border between two levels, it does not flicker             |
| S2  | Only the bow is in view                                | The rest of the hull is not drawn                                                           |
| S3  | One ship of thirty gets a rusty hull                   | The hull is rusty in all levels. The geometry does not change, and the other ships neither  |
| S4  | The hull was modelled again                            | The rust stays on it, because the hull is still the same surface                            |
| S5  | A bollard is loaded                                    | Its points are computed. No buffer is read                                                  |
| S6  | A buffer or a material of the geometry is missing      | The geometry does not load, and the error names what is missing                             |
| S7  | The file is damaged, or was made by an older version   | It is refused, with the reason. Nothing of it is drawn                                      |
| S8  | The author of a scene asks which surfaces the ship has | Each surface has a name, an identity, and its material in every level. No points are needed |
| S9  | A surface is hidden by default                         | It is not drawn, unless the scene says otherwise                                            |

## The idea

**A geometry says what belongs together. The points are somewhere else.**

- The same shape has four divisions, and each has one reason: a level for the
  distance, a submesh for the material, a view for the drawing, and a surface
  for people.
- The first three can change with every cook. The surface stays, so everything
  that somebody decides about a geometry is tied to a surface.
- Whatever is needed before the points arrive is in the geometry itself: sizes,
  names, materials.

```mermaid
flowchart TD
  geometry["Geometry"] --> level["Level<br/>of detail"]
  level --> submesh["Submesh"]
  submesh --> view["View"]
  level -->|names| buffers[("Vertices,<br/>indices")]
  view -->|part of| buffers
  submesh -->|wears| material(["Material"])
  geometry --> surface["Surface"]
  surface -.->|one in<br/>each level| submesh
```

## Terms

- **Level of detail** (LOD): the whole shape with a certain number of triangles.
  Level 0 is the finest.
- **Mesh**: the vertices and triangles of one level.
- **Submesh**: the part of a mesh that wears one material.
- **View**: a range of a submesh that is drawn in one step.
- **Surface**: a part of the shape that means something, such as "hull" or
  "sail". It has an identity, and submeshes in one or more levels.
- **Bounds**: the smallest box along the axes that is known to hold something.
- **Policy**: the rule by which a level is chosen.
- **Shape by recipe**, or _procedural mesh_: a mesh that is stored as the name
  of a generator with its parameters.

## Design

### Parts

| Part                                                        | It decides                                     | It refuses to                    |
| ----------------------------------------------------------- | ---------------------------------------------- | -------------------------------- |
| [Record](../../src/Oxygen/Data/PakFormat_geometry.h)        | What a geometry can say                        | Hold vertices                    |
| [Encoder](../../src/Oxygen/Data/GeometryEncoder.h)          | The order of the bytes, for every producer     | Judge a value                    |
| [Loader](../../src/Oxygen/Content/Loaders/GeometryLoader.h) | Which buffers and materials the geometry needs | Load them, or repair a record    |
| [`GeometryAsset`](../../src/Oxygen/Data/GeometryAsset.h)    | Whether its parts fit together                 | Change after it is published     |
| [Mesh rules](../../src/Oxygen/Data/MeshBufferRules.h)       | Whether buffers can be drawn through the views | Know where the buffers came from |
| [Generators](../../src/Oxygen/Data/ProceduralMeshes.h)      | The points of a shape by recipe                | Store them                       |
| [Surfaces](../../src/Oxygen/Data/SurfaceInventory.h)        | Whether two geometries have the same surfaces  | Look at names or at the points   |
| [Policy](../../src/Oxygen/Data/LodPolicyValidation.h)       | Which policies make sense                      | Choose a level                   |

What they promise:

- **A `GeometryAsset`** has at least one level, each level a submesh, each
  submesh a view, and each view something to draw. Every surface is listed once.
  It owns nothing on the graphics card.
- **Its buffers** are checked when they are bound to it. After that, every index
  of every view leads to a vertex of that view. Nobody has to check again while
  drawing.
- **A generator** gives the same points for the same recipe, on every machine.
- **The mesh rules** are one set of functions. The cook uses them too, so a
  geometry that the cook accepts is one that the game can draw.

### Levels, submeshes and views

A geometry has up to eight levels. They are whole shapes and do not depend on
each other: each has its own buffers, and can even be of another kind. A ship
can be a mesh near by and a box in the distance.

A submesh wears one material. This is what the graphics card needs: everything
that is drawn in one step has one material.

A view is one step of drawing. The hull has one material and a million
triangles, and is cut into many views, so that the renderer can leave out those
that are not seen (S2). Each has its own bounds for this. It is the
[unit of occlusion culling](../vortex/occlusion.md#21-culling-units-and-records)
too.

A view has a range of indices and a range of vertices. The indices count from
the first vertex of the view, and not from the first of the buffer.

### Surfaces

A surface is what a person points at. The submesh of the hull in level 0 and the
one in level 3 are the same surface, so a change reaches both (S3). A level can
also be without a surface: from afar, the ropes are left out.

A surface is known by an identity, and by nothing else. Neither the place in the
list nor the name nor the material counts, because all three change when the
ship is modelled again (S4). A [scene](scene-asset.md#values-and-changes) names
the surface by this identity when it gives it another material. Where the
identity of a surface comes from is decided where the geometry is made: by the
author of a description, or by the
[rules for models](../cooking/importing/model-imports.md#surfaces-keep-their-identity).

For each surface, the geometry says whether it is visible and whether it casts a
shadow when nobody says otherwise (S9). The material is not in this list. It is
with each submesh, because a far level may wear a simpler one.

**The layout** is the list of surfaces, each with its submeshes and their
materials. A hash over it says whether two versions of a geometry have the same
one. It leaves out names, colours and points. A tool that remembers which
surfaces it has shown compares this one value.

### Bounds

The game must know how large the ship is before its points are there, and
without looking at a million of them. So bounds are stored for the geometry, and
for every level, submesh and view. Each lies inside the one above it.

Whoever makes the geometry vouches for them. A box that is too large costs a
little time, one that is too small makes parts of the ship vanish at the edge of
the picture. A shape that moves needs room for its movement, which only its
maker knows. So a box may be larger than what is in it, and it is not computed
again when the geometry is loaded.

A box of size zero is a box, and never means "unknown". A flat sail has no
thickness.

A shape by recipe has no stored bounds for its levels. They follow from the
points that are computed.

### Which level is shown

The geometry brings a policy for this. A scene can replace it for one object.

| Policy               | Chooses by                                     | A border between two levels is      |
| -------------------- | ---------------------------------------------- | ----------------------------------- |
| `fixed`              | Nothing: always the same level                 |                                     |
| `distance`           | Distance to the camera, in radii of the object | One number, with a margin around it |
| `screen_space_error` | Radius of the object in the picture, in pixels | Two numbers, one for each direction |

A border has a margin because a ship that rocks at the exact distance would
change its level in every frame (S1).

There is one border less than there are levels. With distances, the borders
never decrease from one level to the next. With pixels, they never increase.
Both are counted in the size of the object, so that a scaled ship behaves like
the original.

### Three kinds of meshes

| Kind            | Its points                  | It also has                                                                              |
| --------------- | --------------------------- | ---------------------------------------------------------------------------------------- |
| Standard        | In two buffers              |                                                                                          |
| Skinned         | In two buffers              | Joints and weights for each vertex, the pose in which it was bound, and a list of joints |
| Shape by recipe | Computed while loading (S5) | The name of the generator and its parameters                                             |

**Skinned.** The vertices are the same as those of a standard mesh. What moves
them is in four buffers beside them, so a mesh that does not move pays nothing.
The skeleton is named by a key, and
[only as a link](asset-references.md#followed-or-only-reported): there is no
asset for skeletons yet. Until there is one, the mesh is shown as it was bound.

**By recipe.** The name of the mesh says which generator it is, as in
`Cylinder/bollard`. The parameters follow as plain numbers. If some are left out
at the end, the usual ones are taken. All generators lay the image on their
shape by [one rule](../../src/Oxygen/Core/Constants.h), "UV layout of generated
surfaces": it stands upright and is never mirrored when seen from outside. Where
a closed shape has a seam for its image, the points on both sides are at exactly
the same place, so that joining equal places closes it.

A generator may improve and give other points for the same recipe. Then a view
from an older cook may be too long for them, and the geometry is refused and
cooked again. A generator is part of the format.

### A vertex

There is one form of vertex for all meshes: place, normal, tangent and
bitangent, a colour, and two sets of image coordinates. Every pass of the
renderer reads this form.

Which of the two sets an image follows is said by the
[slot of the material](material-asset.md#slots-and-how-each-is-sampled). A mesh
with one set has it twice, so a slot that asks for the second finds something
sensible. The bitangent points down in the image, and tangent, bitangent and
normal stand at right angles.

### Walk through: the ship loads

```mermaid
sequenceDiagram
  participant buffers as Buffers
  participant loader as Asset loader
  participant materials as Materials
  Note over loader: 1. Reads the record<br/>and checks it
  loader->>buffers: 2. Four rows
  loader->>materials: 2. Two keys
  buffers-->>loader: Vertices, indices
  Note over loader: 3. Binds them,<br/>checks each view
  materials-->>loader: Hull, sail
  Note over loader: 4. Publishes
```

1. The loader reads the record: two levels, two surfaces, all names and bounds.
   Each view must have something to draw and lie inside its submesh. The list of
   surfaces must be exactly the one that the submeshes name.
2. The geometry reports what it needs: vertices and indices for each level, and
   two materials. The [asset loader](asset-loader.md) gets them.
3. The buffers are bound. They must hold whole vertices, indices of 16 or 32
   bits, and each index must lead to a vertex of its view.
4. When the materials are there, the ship is published. From here on it does not
   change, and any thread may read it.

**When it fails (S6).** The material of the sail is not in the mounted content.
A sail without a material cannot be drawn, so the ship does not load. The error
names the geometry and, inside it, the material. The scene
[fails with it](scene-asset.md).

## Decisions

| #   | Decision                                      | Why                                                               | Rejected                                                                                                        |
| --- | --------------------------------------------- | ----------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------- |
| D1  | Surfaces have an identity of their own        | Places, names and materials all change when a shape is made again | Number them. A new material in the middle would move the rust to the sail                                       |
| D2  | Views below submeshes                         | One hull is one thing for people and many for the card            | One submesh for each part to draw. The material would be repeated hundreds of times, and people would see parts |
| D3  | Each view has bounds                          | Without them, a large hull is drawn whole or not at all           | Compute them while loading. It would read each point again                                                      |
| D4  | Bounds are given, not computed by the game    | Only the maker knows how far a shape will move                    | Compute them from the points. This is wrong for all that moves, and slow for all that does not                  |
| D5  | The indices of a view count from its vertices | A view can be moved within its buffer, and the numbers stay small | Count from the start of the buffer                                                                              |
| D6  | One form of vertex                            | Every pass reads one form, and any mesh can be drawn by any pass  | A form for each mesh, with only what it has. Every shader and pass would exist in many versions                 |
| D7  | The second UV set is always there             | It costs 8 bytes for each vertex, and no pass has to ask          | A stream of its own for the meshes that have one                                                                |
| D8  | A mesh with one UV set repeats it             | An image on the second set looks the same as on the first         | Zeros. The whole surface would show one point of the image                                                      |
| D9  | Shapes by recipe are computed while loading   | A few bytes in the pak in place of many kilobytes                 | Store their points like those of any mesh. This is still possible, and is better for a shape that is very fine  |
| D10 | The policy comes with the geometry            | Who made the levels knows from where they look right              | One policy for the whole game. It would be too early for one shape and too late for another                     |
| D11 | A missing material fails the geometry         | A game that ships with a hole should not get past its first test  | Show it in grey                                                                                                 |

## Limits

- **Levels:** 1 to 8.
- **Vertices and indices** of one level fit into a [buffer](buffer.md#limits)
  each, below 4 GiB.
- **A skinned vertex** follows up to 8 joints, and a mesh knows up to 65,535.
- **A shape by recipe costs time at every load.** It is meant for simple shapes.
- **The game reads one version.** A geometry of another version is cooked again.

## Reference

The records are in
[PakFormat_geometry.h](../../src/Oxygen/Data/PakFormat_geometry.h). They follow
each other without gaps:

```text
GeometryAssetDesc                 169 bytes, with the policy
  MeshDesc                         85 bytes, for each level
    parameters                     only for a shape by recipe
    SubMeshDesc                    64 bytes, for each submesh
      MeshViewDesc                 40 bytes, for each view
SurfaceDesc                        20 bytes, for each surface
text                               all names
```

- The middle part of a `MeshDesc` has 72 bytes for each kind of mesh. What a
  kind does not use is zero, and a reader refuses anything else.
- Buffers are named by a slot in the [list of references](asset-references.md),
  materials by their key.
- The [hash](../../src/Oxygen/Data/DescriptorHash.h) in the header covers all of
  it.

The generators:

| Name             | Lies                            | Parameters, with their usual values                                                    |
| ---------------- | ------------------------------- | -------------------------------------------------------------------------------------- |
| `Cube`           | Around the origin, side 1       | None                                                                                   |
| `SubdividedCube` | The same                        | `segments` 6                                                                           |
| `Sphere`         | Around the origin, radius 0.5   | `latitude_segments` 16, `longitude_segments` 32                                        |
| `IcoSphere`      | Around the origin               | `subdivision_level` 2                                                                  |
| `Capsule`        | Along Z                         | `hemisphere_segments` 8, `radial_segments` 32, `height` 2 with both ends, `radius` 0.5 |
| `Cylinder`       | Along Z                         | `segments` 32, `height` 1, `radius` 0.5                                                |
| `Cone`           | Along Z                         | `segments` 32, `height` 1, `radius` 0.5                                                |
| `Torus`          | Around Z                        | `major_segments` 32, `minor_segments` 16, `major_radius` 0.4, `minor_radius` 0.1       |
| `Plane`          | In XY, seen from above          | `x_segments` 1, `y_segments` 1, `size` 1                                               |
| `Quad`           | In XZ, seen from the front (−Y) | `width` 1, `height` 1                                                                  |
| `ArrowGizmo`     | A pointer for tools             | None                                                                                   |
