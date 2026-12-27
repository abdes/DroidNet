# Cooking scenes

- **Purpose:** How a text that describes a place becomes a scene that the game
  can load, and what is done for the files that depend on it.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A designer arranges the harbour: the quay, two ships, lamps, an evening sky, a
camera at the gate. All of this is one text. The cook reads it, finds everything
that it names, checks that the place holds together, and stores a scene. If the
nodes have changed, the physics of the scene is cooked along with it, so that
both always fit.

What a scene holds, and why it names more than it contains, is explained in
[scene asset](../content/scene-asset.md). The scene of a glTF or FBX file is
made in [another way](model-scenes.md). How scripts come to a scene is
[scripts of a scene](scene-scripts.md). How a cook runs and publishes in general
is [importing](importing/README.md). This page has only what is special when a
described scene is cooked.

## Why

The harbour names things that other people make. The ship is imported by an
artist, the material of the quay by another one, the keys by a programmer. A
name can be misspelt, or point to something that was thrown away yesterday. If
the game found this out, a player would stand in an empty harbour.

Other mistakes are in the text itself: a lamp on a node that does not exist, two
cameras on one node, a mast that is its own parent. No game can build this.

And some mismatches are nobody's mistake. The designer has opened the hatch of
the left ship. The artist imports the ship again, and its hatch is now part of
the deck. If the cook refused the harbour for this, the work of the artist would
stop the work of the designer. If it said nothing, the designer would look for
the open hatch in the game, and never find out.

## What happens

| #   | Situation                                               | What the designer sees                                                                                                   |
| --- | ------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| S1  | The harbour is cooked                                   | One scene, at the path that the job names                                                                                |
| S2  | A lamp says only where it is                            | It gets the usual values for everything else                                                                             |
| S3  | A lamp is described as brighter than any lamp can be    | The cook refuses, with the property and its place. It does not dim the lamp                                              |
| S4  | The quay names a material that does not exist           | The cook refuses. The old harbour stays                                                                                  |
| S5  | The left ship no longer has the hatch that was opened   | A warning names the hatch. The harbour is cooked without the change, and the text keeps it                               |
| S6  | The mast is its own parent, or two cameras share a node | The cook refuses, and says which node it is                                                                              |
| S7  | The harbour contains a ship that contains the harbour   | The cook refuses. It would never end                                                                                     |
| S8  | A node is added, and the harbour has physics            | The physics is [cooked with it](physics.md#walk-through-the-courtyard-gets-another-lamp). Both are published, or neither |
| S9  | The harbour has got scripts since it was last cooked    | They [stay on their nodes](scene-scripts.md#when-the-scene-is-cooked-again)                                              |
| S10 | Five things are wrong                                   | All five are reported at once, each with its place                                                                       |
| S11 | There is only a sky                                     | It is cooked. A scene needs no node                                                                                      |

## The idea

**What the text says about its own place must be right. What it says about the
work of others may have become wrong, and is kept until it is right again.**

- A mistake in the text is an error, because the author can correct it now.
- A change to a part that is gone is a warning, because only its owner can bring
  it back.
- What the text leaves out has a usual value, in one list for the whole engine.

```mermaid
flowchart LR
  text(["Harbour<br/>.scene.json"]) --> read["Read"]
  read --> link["Find what<br/>it names"]
  cooked[("Geometry, ships,<br/>images, keys")] --> link
  link --> compose["Try the<br/>changes"]
  compose --> store["Check<br/>and store"]
  store --> scene[("Harbour<br/>.oscene")]
```

## Terms

_Node_, _component_, _instance_, _instance root_, _change_ and _environment_ are
explained in [scene asset](../content/scene-asset.md#terms). This page adds:

- **Description**: the text of a scene, `*.scene.json`.
- **Scene schema**: the
  [list](../../src/Oxygen/Data/Schema/SceneComponents.yaml) of all properties
  that nodes and components have, with the usual value, the range and the
  identity of each.

## Design

### Parts

| Part                                                                                             | It decides                                               | It refuses to                       |
| ------------------------------------------------------------------------------------------------ | -------------------------------------------------------- | ----------------------------------- |
| [Schema of the text](../../src/Oxygen/Cooker/Import/Schemas/oxygen.scene-descriptor.schema.json) | Which words exist, and of what kind each value is        | State a usual value or a range      |
| [Reader](../../src/Oxygen/Cooker/Import/Internal/SceneSource.h)                                  | Whether the text is right by itself                      | Open another file                   |
| [Job](../../src/Oxygen/Cooker/Import/Internal/Jobs/SceneDescriptorImportJob.h)                   | What each name means, and whether each change has effect | Cook what a name is missing         |
| [Pipeline](../../src/Oxygen/Cooker/Import/Internal/Pipelines/ScenePipeline.h)                    | Whether the scene holds together, and its order          | Know where the scene came from      |
| [Emitter](../../src/Oxygen/Cooker/Import/Internal/Emitters/AssetEmitter.h)                       | Whether the game would accept the bytes                  | Store a scene that the game refuses |

What they promise:

- **The reader** needs the text only. A tool can ask it about a text that was
  never saved.
- **The pipeline** serves the [scenes of models](model-scenes.md) too. So the
  same rules hold for every scene, wherever it comes from.
- **The emitter** reads the finished scene once more, with the reader of the
  game. A scene that the game would refuse is never published.

### Values

A component in the text needs one field: the node that it belongs to. All else
is taken from the scene schema when it is missing (S2). The same schema has the
range of each property. So the cook, the running scene and every tool agree on
what a lamp is when nobody said anything.

A value outside its range is refused, and never corrected (S3). The text was
written for this engine, by somebody who is there. A lamp that is silently
dimmed would only raise the question why it is so dark. The scene of a
[model](model-scenes.md#cameras-and-lights) is treated the other way, because
its file was written for no engine at all.

The usual value is stored in the cooked scene. When a usual value changes in a
new version of the engine, a harbour that is not cooked again looks as before.

### Finding what is named

Everything outside is named by a
[reference](../content/portable-references/reference-resolution.md): geometry,
materials of surfaces, other scenes, input contexts, images of the environment.
Each must be cooked already, and of the right kind. A name that leads nowhere is
an error (S4), with one exception: the [image of a sky](textures.md) that was
deleted. The scene is cooked without it, since a place with a plain sky is still
that place.

An image must also fit its use. A sky needs a cube with six square faces. The
mask that says which part of the picture counts for the exposure needs one plain
picture without sRGB.

What a scene names is stored in its
[list of references](../content/asset-references.md), so a pak can be checked
for completeness.

### Changes of what others made

The designer opened the hatch of one ship, and gave one surface of the quay
another material. Both are
[changes](../content/scene-asset.md#values-and-changes) of something that
somebody else decides.

The cook tries them. It reads each scene that is instanced, and those in it, and
puts them together in the
[same way as the game](../runtime/scene-composition.md) does. Then it knows of
each change whether it does something:

| The change                                                               | What the cook does                                       |
| ------------------------------------------------------------------------ | -------------------------------------------------------- |
| Finds its node and its property                                          | Stores it                                                |
| Names a node, a property or a surface that is gone                       | Leaves it out, with a warning (S5)                       |
| Has a value that the property can never have                             | Refuses the scene. This is the text's own mistake        |
| Does not fit the other values, such as a near plane behind the far plane | Leaves out the changes of this component, with a warning |
| Is below a scene that is not cooked yet                                  | Stores it. Nobody can know yet                           |

The starting camera can be a camera of an instanced ship. If it is gone, a
warning says so, and the game starts with the first camera that it finds.

The text itself is never changed. When the hatch comes back, cooking the harbour
again opens it.

### Whether the place holds together

What only the whole scene can show is checked at the end:

- The parents form a tree, and the first node is a root (S6).
- A node has at most one camera and one light.
- The starting camera is a camera.
- A near plane lies before its far plane, and a cone of light is a cone.
- At most one light is the sun, and one the moon.
- No scene contains itself (S7).

### Publishing with its companions

The physics of the harbour names nodes by their place in the scene. When the
nodes have changed, the job [cooks the physics again](physics.md) from its own
file, for the new nodes, and publishes both in one step (S8). If the physics no
longer fits, because a body's node is gone, the import fails and the old pair
stays.

Scripts are stored inside the cooked scene, but the text knows nothing of them.
The job takes them over from the scene that it replaces, node by node (S9).

### Walk through: the harbour in the evening

```mermaid
sequenceDiagram
  participant reader as Reader
  participant job as Job
  participant folders as Cooked folders
  job->>reader: 1. The text
  reader-->>job: Nodes, names,<br/>changes
  job->>folders: 2. Quay, ship,<br/>sky, keys
  folders-->>job: Keys, and the ship
  Note over job: 3. The ship has<br/>no hatch: warning
  Note over job: 4. Order, check,<br/>encode
  job->>folders: 5. Old harbour
  folders-->>job: Its scripts
  Note over job: 6. Publish
```

1. The reader takes the text apart. The lamps say little, so they get the usual
   values.
2. The job looks up all names. It reads the ship as a whole, because the harbour
   changes something in it.
3. It puts the two ships together with their changes. The left one was to have
   an open hatch, but the ship has no hatch any more. A warning names it, and
   the change is left out.
4. The pipeline puts the components in the order of their nodes, checks the
   place as a whole, and encodes it.
5. The scene that is to be replaced had a script on a crane. It goes to the
   crane of the new scene.
6. The nodes are the same as before, so the physics still fits. The harbour is
   published.

**When it fails (S6).** The designer has moved the crane below its own hook. All
names are found, and step 4 sees that hook and crane form a circle. The cook
refuses, and names both nodes. The harbour of yesterday is still there, with the
crane where it was.

### What is not so yet

The code departs from this design in these places:

- **The environment has no usual values, and hardly any ranges.** A fog must
  state 38 of its 39 properties. One with an opacity of 5 is cooked
  ([#224](https://github.com/abdes/DroidNet/issues/224)).
- **Only the first fault is reported once the words are right** (S10): one of
  two missing geometries, one of two impossible cameras
  ([#225](https://github.com/abdes/DroidNet/issues/225)).
- **A fault of the whole place does not say where it is** (S6). A circle of
  parents ends in `import.exception`, "node 0 is not a root". Two cameras on one
  node are reported without the node
  ([#226](https://github.com/abdes/DroidNet/issues/226)).
- **Two parts of the text do nothing.** `name` must be there, and is not in the
  cooked scene, whose name comes from its path. What stands under `references`
  is looked up and then forgotten
  ([#227](https://github.com/abdes/DroidNet/issues/227)).
- **Changes that do not fit together pass.** An instanced lamp whose inner cone
  is made wider than its outer one is cooked without a word, and is dark in the
  game ([#249](https://github.com/abdes/DroidNet/issues/249)).

## Decisions

| #   | Decision                                                  | Why                                                                                      | Rejected                                                                               |
| --- | --------------------------------------------------------- | ---------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| D1  | A change that finds nothing is a warning                  | Models change. A designer must be able to work while the artist does                     | An error. Each import of a ship could stop every harbour                               |
| D2  | Such a change is left out of the cooked scene             | It would do nothing there. The text still has it                                         | Store it. The game would report it at each start, to a player                          |
| D3  | Values out of range are refused                           | The author is there                                                                      | Take the nearest one. The author would not learn why the lamp is dark                  |
| D4  | Usual values and ranges stand in the scene schema only    | The running scene uses the same list                                                     | Repeat them in the schema of the text. Two lists disagree one day                      |
| D5  | Usual values are stored                                   | A cooked scene does not change by itself                                                 | Leave them open. A new version of the engine would change the light in every old scene |
| D6  | One pipeline for described scenes and scenes of models    | One set of rules, one order of bytes                                                     | One for each. The rules would drift apart                                              |
| D7  | The cook puts instances together, but stores only changes | The author gets the answer now, and a new ship still appears without cooking the harbour | [Copy the nodes of the ship](../runtime/scene-composition.md#following-the-instances)  |
| D8  | A physics that must follow is cooked in the same job      | Nothing between the two can be published                                                 | Report that it is out of date. Until somebody acts, the scene would have no physics    |

## Limits

- **65,535 nodes** in one description.
- **A scene that is not cooked yet** cannot be instanced. Two scenes that a
  batch cooks together are put in order by its
  [manifest](importing/import-jobs.md#order-between-jobs).
- **Clouds** cannot be described. The game
  [does not draw them](../../ROADMAP.md#volumetric-clouds) either.

## Reference

The
[schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.scene-descriptor.schema.json)
has every field. A small harbour:

```json
{
  "schema_version": 16,
  "name": "Harbour",
  "nodes": [
    { "id": "6d3f6c1e-3b1f-4b0e-9a59-0c1d9a3a1a01", "name": "Quay" },
    {
      "id": "6d3f6c1e-3b1f-4b0e-9a59-0c1d9a3a1a02",
      "name": "Lamp",
      "parent": 0,
      "transform": { "translation": [0, 4, 3] }
    },
    {
      "id": "6d3f6c1e-3b1f-4b0e-9a59-0c1d9a3a1a03",
      "name": "Left ship",
      "instance": {
        "scene_ref": "Ship.glb/Ship.oscene",
        "overrides": [
          {
            "path": ["0f6f3c52-7f43-4f52-8a4f-5b1f6a7d2b10"],
            "components": {
              "transform": { "values": { "/local_position/2": 1.2 } }
            }
          }
        ]
      }
    },
    { "id": "6d3f6c1e-3b1f-4b0e-9a59-0c1d9a3a1a04", "name": "Gate" }
  ],
  "renderables": [{ "node": 0, "geometry_ref": "Quay.ogeo" }],
  "lights": { "point": [{ "node": 1 }] },
  "cameras": { "perspective": [{ "node": 3 }] },
  "starting_camera": { "node": 3 },
  "starting_input_contexts": [
    { "context_ref": "Player.input/Walking.oimap", "priority": 100 }
  ]
}
```

Within the text, a node is meant by its place in the list. From outside, it is
meant by its `id`, which must therefore never change.

Its job in a manifest has the type `scene-descriptor`:

```json
{
  "id": "harbour",
  "type": "scene-descriptor",
  "source": "/Content/Harbour.scene.json",
  "virtual_path": "/Content/Harbour.oscene",
  "depends_on": ["quay", "ship", "player-input"]
}
```
