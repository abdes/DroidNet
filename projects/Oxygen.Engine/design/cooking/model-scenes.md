# Scenes of models

- **Purpose:** How the nodes, cameras and lights of a glTF or FBX file become a
  scene that others can place.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A model is more than its meshes. The hull carries the masts, a mast carries the
lantern, and in the lantern is a light. This order is kept: importing a ship
also gives a scene, with a node for each node of the file. The harbour places
this scene, and can open a hatch in it.

What a scene holds is explained in [scene asset](../content/scene-asset.md). How
the meshes are built is [meshes of models](model-meshes.md), and how everything
of a file is cooked in the right order is
[cooking a model](importing/cooking-a-model.md). A scene that a person writes is
[another subject](scenes.md).

## Why

The file was written by a modelling program, for no engine in particular. It
says where the lantern is, but in its own directions: which way a camera looks
differs from format to format. It counts light in other units, or in none.

It also holds things that make no sense in a game. The artist's own camera
stands five kilometres away. A light has a cone that is wider inside than
outside. Between the parts stand empty nodes, by the dozen, that only served as
handles.

The artist who imports the ship is not the author of all this, and often cannot
correct it: the file was bought. So one bad camera must not cost the ship.

## What happens

| #   | Situation                                   | What the artist sees                                                                                                                                            |
| --- | ------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | The ship is imported                        | A scene `Ship.glb/Ship.oscene`, with the nodes of the file under their names                                                                                    |
| S2  | The file has a camera and a lantern         | Both are in the scene, and look and shine in the same direction as in the modelling program                                                                     |
| S3  | Neither is wanted                           | Turns off cameras or lights in the settings                                                                                                                     |
| S4  | A light has a value that no light can have  | It gets the nearest possible value, or the usual one. A warning says which                                                                                      |
| S5  | A camera or a light makes no sense at all   | It is left out, with a warning. Its node and the ship are imported                                                                                              |
| S6  | The empty handles are in the way            | Asks for them to be dropped. All that is left stays where it was, below the part that carried it                                                                |
| S7  | Two nodes are both called `Mast`            | The second becomes `Mast_1`. A warning says that they are [told apart by their place only](importing/model-imports.md#the-parts-of-a-model-keep-their-identity) |
| S8  | The glTF file has three scenes              | Gets the one that the file calls its own, or the one that the settings name. The others are reported                                                            |
| S9  | A mesh of the ship could not be used        | Its node is there, and shows nothing                                                                                                                            |
| S10 | Somebody wants the ship to move by a script | Places the ship in a scene of the project, and [puts the script there](scene-scripts.md)                                                                        |
| S11 | The file has no node at all                 | Gets a scene with one node, `root`                                                                                                                              |

## The idea

**Keep the order of the file, turn its directions into ours, and lose a part
rather than the ship.**

- A node of the file is a node of the scene. The harbour can name each of them.
- What the engine sees differently is put on a node of its own, so nothing else
  is turned with it.
- Every loss is told.

```mermaid
flowchart LR
  file(["Nodes of<br/>the file"]) --> names["Name and<br/>identify"]
  names --> drop["Drop empty<br/>nodes"]
  drop --> place["Place meshes,<br/>cameras, lights"]
  place --> scene[("Ship.glb/<br/>Ship.oscene")]
```

## Terms

- **Model scene**: a scene that an import wrote. It is
  [marked as such](../content/scene-asset.md#model-scenes-and-authored-scenes).
- **Empty node**: one without a mesh, a camera or a light that is imported.
- **Helper node**: a node that the import adds below a node of the file, such as
  `Lantern_Light`.

## Design

### Parts

| Part                                                                                                                                                | It decides                                                                                                    | It refuses to                  |
| --------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------- | ------------------------------ |
| Adapter, for [glTF](../../src/Oxygen/Cooker/Import/Internal/gltf/GltfAdapter.h) and [FBX](../../src/Oxygen/Cooker/Import/Internal/fbx/FbxAdapter.h) | What each node, camera and light of the file means                                                            | Write bytes                    |
| [Node identities](../../src/Oxygen/Cooker/Import/Internal/ModelNodeIdentity.h)                                                                      | [Which node is which](importing/model-imports.md#the-parts-of-a-model-keep-their-identity) at the next import | Use the place of the model     |
| [Dropping nodes](../../src/Oxygen/Cooker/Import/Internal/ModelSceneNodes.h)                                                                         | Which nodes go, and where their children belong                                                               | Move anything that can be seen |
| [Pipeline](scenes.md#parts)                                                                                                                         | Whether the scene holds together                                                                              | Know the format of the file    |

What they promise:

- **Both adapters** drop nodes, clean values and name nodes with the same code.
  The same ship gives the same scene, from either format.
- **An adapter** hands over a scene that the pipeline accepts. What it cannot
  make acceptable, it leaves out.

The scene is the last piece of an import, because it needs the
[keys of all geometries](importing/cooking-a-model.md#writing-the-plan).

### Nodes

A node takes its name, its parent and its transform from the file. The transform
is in the [axes and the unit](model-meshes.md#axes-and-unit) of the engine, and
is stored as position, rotation and scale. A node without a name becomes
`Node_7`. If a name occurs again, a number is added.

Three kinds of nodes are not taken over: the invisible root that FBX puts above
everything, unless something is attached to it; the nodes of coarser
[levels](model-meshes.md), which belong to the geometry; and what belongs to
another scene of a glTF file (S8).

A node inherits from its parent whether it is seen and casts a shadow. So the
harbour can hide a ship by hiding one node. A node that the file hides is hidden
itself.

If the settings ask that transforms are put into the meshes, the nodes of these
meshes stay, without a transform of their own.

### Dropping empty nodes

This is only done when the settings ask for it. An empty node can be a pivot
that the harbour wants to turn, and after it is gone nobody can name it.

When a node goes, its children move to the nearest ancestor that stays, and get
the transform that keeps them where they are (S6):

$$
T_{local}' = T_{ancestor}^{-1} \cdot T_{world}
$$

- If a hidden node goes, its children are hidden themselves.
- If no ancestor stays, the child becomes a root.
- If the ancestor is scaled unevenly, the result can be slanted, which position,
  rotation and scale cannot say. Then the child becomes a root too, with a
  warning. The same holds for an ancestor that is scaled to nothing.

### Cameras and lights

In glTF, a camera looks along its −Z. An FBX camera looks along its +X. A node
of the engine looks along −Y. If the import turned the node, everything below it
would turn too. So it adds a helper node with only the camera on it, turned the
right way (S2). A light with a direction gets the same. The helper inherits from
the node of the file, so hiding the lantern puts out its light. A light that
shines everywhere needs no helper.

| The file                                | The scene                                                                       |
| --------------------------------------- | ------------------------------------------------------------------------------- |
| glTF states sunlight in lux             | Taken as it is                                                                  |
| glTF states a lamp in candela           | Turned into lumens, by the space that the lamp lights                           |
| FBX states a brightness without a unit  | Turned into lumens by a fixed factor. A brighter light stays the brighter one   |
| A lamp has no range                     | Gets the range that the settings state                                          |
| A light has another falloff than nature | Falls off like nature, with a warning                                           |
| An area or a volume shines              | Becomes a [point](https://github.com/abdes/DroidNet/issues/116), with a warning |
| A camera states no aspect ratio         | Follows the window                                                              |
| A camera sees without an end            | Gets the usual far plane, or one behind its near plane                          |

The settings have a factor for all lights, because FBX files disagree about what
"100" means.

A file can say whether a light [lights the world](../../src/Oxygen/Scene/Light)
and casts shadows: glTF in `extras.oxygen`, FBX in the properties
`Oxygen.AffectsWorld` and `Oxygen.CastsShadows`. What the node says counts more
than what the light says.

### Values that cannot be

| What is wrong                         | What the import does                                           |
| ------------------------------------- | -------------------------------------------------------------- |
| A value is a little outside its range | Takes the nearest bound, where the scene schema allows it (S4) |
| A value makes no sense                | Takes the usual one (S4)                                       |
| Values contradict each other          | Leaves out the camera or the light (S5)                        |
| A transform has a number that is none | Takes no transform                                             |
| A transform is slanted                | Keeps the nearest one without a slant                          |
| Two parents claim one node            | The import fails. This is no tree, and the format forbids it   |

Every line but the last ends in a warning with the name of the node.

### What a model scene never has

Scripts, a starting camera, input contexts and an environment. They are
decisions of a project, and an import writes its scene anew each time. Somebody
who wants to script the ship places it in a scene of the project, and puts the
script on the node that stands for the ship (S10). A script file that names a
model scene is refused.

### Walk through: the ship with its lantern

```mermaid
sequenceDiagram
  participant ids as Node identities
  participant adapter as Adapter
  participant pipeline as Pipeline
  Note over adapter: 1. Walk the nodes
  adapter->>ids: 2. Deck/Mast/Lantern
  ids-->>adapter: The same ID<br/>as last week
  Note over adapter: 3. Drop handles
  Note over adapter: 4. Lantern_Light,<br/>turned
  adapter->>pipeline: 5. Nodes, meshes,<br/>one light
  Note over pipeline: Check, encode
```

1. The adapter walks from the roots of the file to the leaves.
2. Each node gets its identity from its path of names.
3. The settings ask to drop empty nodes. A handle between mast and lantern goes,
   and the lantern now belongs to the mast, at the same place.
4. The lantern shines downwards. Its light goes on a helper node, turned from
   the direction of glTF to that of the engine.
5. The pipeline gets a scene like any other.

**When it fails (S5).** The file also has the artist's camera. Its near plane
lies behind its far plane, so it can see nothing. The adapter leaves it out and
warns: the camera of node `Cam` was dropped, and why. The ship is imported.

### What is not so yet

The code departs from this design in these places:

- **A camera that makes no sense fails the whole model** (S5). This also happens
  to a correct glTF camera without a far plane, if its near plane lies behind
  the usual far plane ([#228](https://github.com/abdes/DroidNet/issues/228)).
- **Dropping empty nodes takes children away from a turned ancestor** (S6). They
  become roots, although only an uneven scale makes this necessary. When the
  mast is turned afterwards, the lantern stays behind
  ([#229](https://github.com/abdes/DroidNet/issues/229)).
- **When a hidden empty node is dropped, its children can be seen.**
  ([#230](https://github.com/abdes/DroidNet/issues/230))
- **A slanted transform loses its slant without a warning.**
  ([#231](https://github.com/abdes/DroidNet/issues/231))
- **A script file that names a model scene is accepted** (S10), and an import
  keeps its scripts ([#232](https://github.com/abdes/DroidNet/issues/232)).

## Decisions

| #   | Decision                                                  | Why                                                                                        | Rejected                                                                                           |
| --- | --------------------------------------------------------- | ------------------------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------------- |
| D1  | An import gives a scene                                   | Without it, somebody would place each part of the ship by hand                             | Meshes only                                                                                        |
| D2  | A camera or a light that needs turning gets a helper node | The meshes and children of its node keep their place                                       | Turn the node, and turn everything below it back. Whoever moves the node later sees odd directions |
| D3  | Values are repaired or dropped, never fatal               | The person at the desk did not write the file                                              | Refuse, as for [described scenes](scenes.md#values). One camera would cost the ship                |
| D4  | Empty nodes stay, unless somebody asks                    | A handle is the best place to turn a part of the ship                                      | Drop them always. Smaller scenes, and changes that no longer find their node                       |
| D5  | Nothing that is seen moves when nodes are dropped         | It is a clean-up, and not a change of the ship                                             | Keep the local transforms. Simple, and the ship falls apart                                        |
| D6  | One scene for each file                                   | A model is one thing with one identity                                                     | One for each glTF scene. They would share all meshes, and nobody knows which one is "the ship"     |
| D7  | A model scene has no scripts                              | An import owns its scene and writes it anew. What a project decides belongs to the project | Keep scripts across imports. The scene would have two owners                                       |

## Limits

- **Animations** are not imported. A warning names each. The
  [skeleton of a mesh](model-meshes.md#skeletons) is, but nothing moves it.
- **Lights with a size** are not supported yet
  ([#116](https://github.com/abdes/DroidNet/issues/116)).
- **The scene is as deep and as large** as the file. There is no limit of its
  own.

## Reference

| Setting in a manifest   | Usual value    | It says                                                       |
| ----------------------- | -------------- | ------------------------------------------------------------- |
| `node_pruning`          | `keep`         | Whether empty nodes go: `drop-empty`                          |
| `gltf_scene`            | The file's own | Which scene of a glTF file: a name, or `#2` for the third one |
| `import_cameras`        | Yes            | Whether cameras are taken over                                |
| `import_lights`         | Yes            | Whether lights are                                            |
| `light_intensity_scale` | 1              | A factor for all lights                                       |
| `omitted_light_range_m` | 4096           | The range of a lamp that states none                          |

The
[guide of the import tool](../../src/Oxygen/Cooker/Tools/ImportTool/README.md)
has the same settings for the command line.
