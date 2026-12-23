# Scripts of a scene

- **Purpose:** How the nodes of a cooked scene get their scripts, and how the
  scripts stay with them when the scene is cooked again.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

The harbour has two cranes. One text says that both run the script `crane`, one
with a speed of 0.5 and one with 2. The cook takes the harbour that is cooked
already, puts the scripts on the nodes, and stores it again. Before that, it
checks that the script has a speed, that it is a number, and that the nodes are
there.

How the script itself is cooked is [cooking scripts](scripts.md). How a scene is
cooked is [cooking scenes](scenes.md). What scripts do while the game runs is in
[scene script hosting](../scripting/scene-script-hosting.md).

## Why

A programmer decides how the cranes move, while the designer moves the quay. If
both had to change one file, they would wait for each other. So the scripts of
the harbour are in a text of their own.

But the game wants one answer: which nodes are there, and what runs on them. Two
files that must be read together can disagree. The cranes could turn in a
harbour that no longer has them.

The programmer also changes `crane`: the speed is now called `rate`. In twenty
scenes, somebody has set a speed. If nobody says anything, twenty cranes turn at
the usual speed, and it takes a while until this is noticed.

## What happens

| #   | Situation                                                     | What the person sees                                                                                              |
| --- | ------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| B1  | Two cranes run one script with different speeds               | Names the nodes, the script and the two values                                                                    |
| B2  | The script has no parameter `speed`, or it is no number       | The cook refuses, with the place                                                                                  |
| B3  | The crane shall hold the hook of a ship that the scene places | Names the node that stands for the ship, and the hook in it                                                       |
| B4  | A lamp in the ship blinks too fast in this harbour            | Changes the parameter of its script, for this ship and this harbour only                                          |
| B5  | The ship has no such lamp any more                            | A warning. The change is left out, and the text keeps it                                                          |
| B6  | The second crane shall stand still                            | Takes its entry out of the text and cooks it. The crane has no script                                             |
| B7  | The designer cooks the harbour again                          | The scripts are still there, on the same nodes                                                                    |
| B8  | The designer removes a crane                                  | Its script goes with it. A warning says so                                                                        |
| B9  | The designer adds a node before the cranes                    | Nothing. The scripts stay on the cranes, now and after the next cook of the scripts                               |
| B10 | The scripts name the scene of an imported ship                | The cook refuses, and says to [place the ship in a scene](model-scenes.md#what-a-model-scene-never-has)           |
| B11 | Scene and scripts are cooked in one batch                     | Both are in the result, [in whichever order they came](importing/publishing-results.md#two-jobs-change-one-scene) |

## The idea

**Two texts for two people, and one scene for the game.**

- The text of the scripts belongs to one scene, and says all about its scripts.
- The result is stored in the scene. The game never sees the text.
- A node is known by its identity. So scripts find it, whatever else changes.

```mermaid
flowchart LR
  text(["Scripts of<br/>the harbour"]) --> check["Check and<br/>put in"]
  scene[("Harbour,<br/>cooked")] --> check
  scripts[("Scripts,<br/>cooked")] --> check
  check --> result[("Harbour with<br/>scripts")]
```

## Terms

- **Script file**: the text with the scripts of one scene. The code calls it the
  _scripting sidecar_.
- **Slot**: a place on a node where one script runs. It has an identity, so that
  another scene can name it.
- **Parameter**: a value that a script [declares](scripts.md#terms).

## Design

### Parts

| Part                                                                                           | It decides                                                            | It refuses to                     |
| ---------------------------------------------------------------------------------------------- | --------------------------------------------------------------------- | --------------------------------- |
| [Reader](../../src/Oxygen/Cooker/Import/Internal/ScriptingSidecarSource.h)                     | Whether the script file is right by itself                            | Know the scene                    |
| [Pipeline](../../src/Oxygen/Cooker/Import/Internal/Pipelines/ScriptingSidecarImportPipeline.h) | Whether it fits the scene and the scripts                             | Cook either of them               |
| [Scene scripts](../../src/Oxygen/Cooker/Import/Internal/SceneScripts.h)                        | Where scripts belong in a scene, and which node is which after a cook | Change anything else in the scene |

What they promise:

- **The pipeline** changes the scene only if the whole script file is right. All
  faults are reported at once.
- **Scene scripts** changes nothing but scripts. All other bytes that mean
  something stay as they are, so the [physics](physics.md) of the scene still
  fits.

### Putting scripts on nodes

1. The script file is read and checked.
2. The scene is locked, and read as it is now. This includes what other jobs of
   the same batch have done to it.
3. Each script that is named is looked up, and what it declares is read with the
   same code that the game uses.
4. Each entry is compared: the node is there, the parameter is declared, and the
   value is of the right kind (B2). An asset must exist and be of the kind that
   the script asks for. It is written as a
   [reference](../content/portable-references/reference-resolution.md) relative
   to the folder of the scene.
5. The scripts in the scene are replaced by those of the file.
6. The scene is stored under the same path. Its
   [list of references](../content/asset-references.md) loses the scripts that
   it no longer runs, and gets the new ones.

A script can hold a node: the crane holds its load. The node can be in a ship
that the scene places. Then it is named by the node that stands for the ship,
and the [path](../content/scene-asset.md#how-a-scene-names-things) below it
(B3).

### Changing scripts inside a placed scene

The lamp of the ship has its script from the scene of the ship. The harbour can
change the parameters of this script, but it cannot add a script to the ship, or
take one away. It names the ship, the path to the lamp, the slot and the value
(B4).

The cook tries each change as the game would, and what it finds decides:

| It finds                                             | What the cook does                                         |
| ---------------------------------------------------- | ---------------------------------------------------------- |
| The slot, and the value fits                         | Stores it                                                  |
| No such node, or no such slot                        | Leaves it out, with a warning (B5)                         |
| A value of the wrong kind, or an unknown parameter   | Refuses                                                    |
| The ship or its script is not cooked here            | Stores it, with a warning. The game checks it at the start |
| The ship or its script is cooked, and cannot be read | Refuses. No later cook of the harbour would change this    |

### When the scene is cooked again

The text of the scene does not know the scripts. If the new scene were stored
without them, the cranes would stop each time the designer moves a lamp. So
[every cook of a scene](scenes.md#publishing-with-its-companions) takes the
scripts over from the scene that it replaces (B7):

- They go to the node with the same identity, whatever its place is now.
- The scripts of a node that is gone are dropped, with a warning (B8). So are
  changes below a ship that is gone.
- If a script held a node that is gone, it now holds none, with a warning.

If the scene that is to be replaced cannot be read, the cook fails. It would
otherwise lose the scripts without a word.

What a script declares is not compared here. If `speed` became `rate`, the scene
is cooked, and the
[game reports](../scripting/scene-script-hosting.md#5-scene-script-attachment) a
value that the script does not have. The next cook of the script file refuses
it.

### Walk through: two cranes

```mermaid
sequenceDiagram
  participant folders as Cooked folders
  participant pipeline as Pipeline
  participant scene as Scene scripts
  Note over pipeline: 1. Read the<br/>script file
  pipeline->>folders: 2. Harbour, locked
  pipeline->>folders: 3. crane.oscript
  folders-->>pipeline: speed: a number
  Note over pipeline: 4. Both cranes and<br/>both speeds are right
  pipeline->>scene: 5. Put them in
  scene-->>pipeline: The new harbour
  pipeline->>folders: 6. Store it
```

1. The file has two entries, each with a node, a slot, a script and a speed.
2. Nobody else changes the harbour until step 6.
3. The script says that it has a `speed`, and that it is a number.
4. Nothing is wrong.
5. The nodes, lamps and ships are taken as they are, and the scripts are put in.
6. The new harbour replaces the old one, and the lock is given back.

**When it fails (B2).** `speed` is now `rate`. The programmer cooks the script,
and then the script file of the harbour. Step 4 refuses it, at
`/bindings/0/params/0/key`: the script declares no parameter `speed`. The
harbour stays as it is, so the cranes still stand there. The programmer corrects
the name.

### What is not so yet

The code departs from this design in these places:

- **A script never leaves its node** (B6). If its entry is taken out of the
  file, or all entries are, the script stays in the scene
  ([#233](https://github.com/abdes/DroidNet/issues/233)).
- **Nodes are named by their place in the scene** (B9). When a node is added
  before the cranes and the script file is cooked again, the second script is on
  the new node, and also still on its crane. For physics, this is
  [#158](https://github.com/abdes/DroidNet/issues/158)
  ([#234](https://github.com/abdes/DroidNet/issues/234)).
- **The scene of an imported ship is accepted** (B10).

## Decisions

| #   | Decision                                            | Why                                                                                         | Rejected                                                                                                       |
| --- | --------------------------------------------------- | ------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------- |
| D1  | Scripts have a file of their own                    | Two people work on one scene                                                                | Write them into the scene. Whoever moves a lamp and whoever tunes a crane would change one file                |
| D2  | The result is in the scene                          | The game loads one thing, which cannot disagree with itself                                 | An asset beside the scene, as for [physics](../content/scene-asset.md#decisions). Scripts depend on no backend |
| D3  | The script file is all there is to say              | What the scene runs can be read in one place, and does not depend on what was cooked before | Add to what is there. Nothing could ever be removed                                                            |
| D4  | A cook of the scene keeps the scripts               | Moving a lamp must not stop a crane                                                         | Ask for both to be cooked, always. Whoever forgets it loses the scripts                                        |
| D5  | Nodes and slots are named by identity               | Places change with each node that is added                                                  | By place, or by name. Names are not unique                                                                     |
| D6  | An unknown parameter is refused                     | It is a misspelt word, or a script that has changed. Both must be seen                      | Ignore it. The crane would turn at the usual speed                                                             |
| D7  | What cannot be checked yet is stored with a warning | A ship can be cooked tomorrow                                                               | Refuse. The order of cooking would matter to the designer                                                      |

## Limits

- **One script file** for a scene.
- **Script files are applied on the import thread.** They are small.

## Reference

The
[schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.scripting-sidecar.schema.json)
has every field. As the code reads it today, with places instead of identities:

```json
{
  "bindings": [
    {
      "node_index": 4,
      "slot_id": "f2ed0ffc-0449-5078-9ed5-c5c0a740930b",
      "script_virtual_path": "Scripts/crane.oscript",
      "execution_order": 0,
      "params": [
        { "key": "speed", "type": "float", "value": 0.5 },
        { "key": "load", "type": "node", "value": { "node": 6 } }
      ]
    }
  ],
  "instance_bindings": [
    {
      "node_index": 2,
      "node_path": ["0f6f3c52-7f43-4f52-8a4f-5b1f6a7d2b10"],
      "slot_id": "a7a4a1de-0f0b-4c1c-9b0a-3f7a5d9b1c22",
      "params": [{ "key": "period", "type": "float", "value": 2 }]
    }
  ]
}
```

The kinds are `bool`, `int32`, `float`, `string`, `vec2`, `vec3`, `vec4`,
`asset` and `node`. `execution_order` says which script runs first; the lower
number does.

Its job names the scene. The script file can also stand in the manifest itself,
as `bindings`:

```json
{
  "id": "harbour-scripts",
  "type": "script-sidecar",
  "source": "/Content/Harbour.script-sidecar.json",
  "target_scene_virtual_path": "/Content/Harbour.oscene",
  "depends_on": ["harbour", "crane"]
}
```

The
[`script-sidecar` command](../../src/Oxygen/Cooker/Tools/ImportTool/README.md#script-sidecar)
applies a single file.
