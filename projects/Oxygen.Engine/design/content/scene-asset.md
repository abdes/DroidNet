# Scene asset

- **Purpose:** What a cooked scene holds, what it only names, and what that
  means for the people who make scenes and the game that runs them.
- **Status:** Built.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

A scene is a place that a designer arranges and a game runs: objects in a
hierarchy, with lights, cameras, scripts and a sky. The cooked scene holds only
what was decided in it. Everything decided elsewhere, such as the shape of a
gate or the parts of a car, it names, and where it wants something different it
records that one difference. So a better car appears in every place that uses
it, and the differences stay. In return, a scene is never complete on its own:
what it names can change or disappear, and the design says what happens then.

## Why

A designer builds a courtyard. It has an iron gate, a lamp that flickers, an
evening sky and a camera at the entrance. Two cars are parked in it. They are
the same car, which an artist made in another program, and the door of the right
one stands open. The gate is the one used all over the town, but here it is
rusted.

If the courtyard kept its own copy of all this, it would be out of date the next
day. The artist gives the car new wheels, and the courtyard still shows the old
ones. If the designer copies the new car in, the open door is lost. If the
courtyard only pointed at the car, it could not say that one door is open.

The game has the opposite worry. It gets the courtyard long after the designer
has gone, together with a car, a gate and a wood that were cooked on other days.
It must know whether they still fit, and what to do when they do not.

In scope: what a cooked scene says, how it refers to things, what loading it
brings into memory, when it is refused, and how the format grows.

Out of scope, and who owns it:

| Subject                                              | Owner                                                                                              |
| ---------------------------------------------------- | -------------------------------------------------------------------------------------------------- |
| How nested scenes and their changes combine          | [Scene composition](../runtime/scene-composition.md)                                               |
| Building the running scene, and how it starts        | [Scene instantiation](../runtime/scene-instantiation-and-player.md)                                |
| How a load works and fails                           | [Asset loader](asset-loader.md)                                                                    |
| Who keeps loaded content alive                       | [Identity, ownership and caching](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md) |
| How a name in a source file becomes a key            | [Reference resolution](portable-references/reference-resolution.md)                                |
| How records are packed                               | [Binary packing](binary-packing.md)                                                                |
| The list of all that an asset refers to              | [Asset references](asset-references.md)                                                            |
| The physics of a scene                               | [Cooked physics](../physics/cooked-physics.md)                                                     |
| Uploading to the GPU, and what stays in memory there | [Vortex](../../src/Oxygen/Vortex/Upload)                                                           |

The files that authors and tools edit are not part of this design. The game
never reads them: the cooked scene is all it knows.

## What happens

| #   | Situation                                                   | What the person does and sees                                                                         |
| --- | ----------------------------------------------------------- | ----------------------------------------------------------------------------------------------------- |
| S1  | The artist imports the car                                  | Gets one scene with the car's parts. It can be placed in other scenes.                                |
| S2  | The designer parks it twice and opens one door              | Adds two nodes and one change. Only the right car has an open door.                                   |
| S3  | The designer wants this gate rusted                         | Names another material for its surface. Other gates in the town keep theirs.                          |
| S4  | The artist imports the car again, with new wheels           | At the next load both cars have them. The door is still open. The courtyard is not cooked again.      |
| S5  | The new car has no such door                                | The game runs, and the log names the change without effect. The next cook warns the designer.         |
| S6  | The gate is cooked again with other surfaces                | The gate shows its own material, and the log says why. Cooking the courtyard again fits it, or warns. |
| S7  | The car is missing or damaged when the game runs            | The courtyard runs without the cars. The log names both places.                                       |
| S8  | The gate's geometry is missing when the game runs           | The courtyard does not load. The log names the gate.                                                  |
| S9  | The image of the sky is missing when the game runs          | The courtyard runs with the error texture in the sky.                                                 |
| S10 | The designer asks for the impossible: two cameras on a node | The cook refuses, and says what is wrong and where. The courtyard cooked before is still there.       |
| S11 | The cooked courtyard is damaged, or of an older format      | It does not load. The error says which rule it breaks. Cooking it again repairs it.                   |
| S12 | Someone starts the car as if it were a level                | The player refuses, and says to play a scene that contains it.                                        |
| S13 | A scene has a sky and nothing else                          | It cooks and loads. The log says that it has no camera.                                               |
| S14 | A tool shows the tree of the courtyard                      | It shows all nodes, those of the cars included, without loading a mesh or an image.                   |

## The idea

**A scene stores what was decided in it, and names what was decided elsewhere.**

What follows:

- Each fact has one place. The car decides its wheels, the gate its materials,
  the courtyard where they stand. Nobody has to keep two copies equal.
- To differ from somebody else's fact, a scene stores a change: whose, which
  one, and the new value. The rest still comes from its owner.
- Names must last as long as the two sides can drift apart. Inside one scene
  nothing drifts, so a position in a table is enough. Between two assets that
  are cooked on different days, only an identity will do.
- A fault inside the scene and a mismatch with something outside it are two
  different things. The first is a broken file. The second is normal life, and
  has a defined outcome.

```mermaid
flowchart LR
  subgraph yard ["Courtyard"]
    nodes["Nodes, lights,<br/>cameras, sky"]
    changes["Changes:<br/>door, rust"]
  end
  nodes -->|names| gate["Gate<br/>geometry"]
  nodes -->|names twice| car["Car scene"]
  nodes -->|names| script["Flicker<br/>script"]
  changes -->|names| rust["Rusted<br/>material"]
  gate -->|names| iron["Iron<br/>material"]
```

## Terms

- **Scene**: an asset that holds a hierarchy of nodes, what is attached to them,
  and facts about the whole place, such as its sky.
- **Description**: the file in which an author or a tool writes a scene. The
  cook reads it; the game never does.
- **Node**: a named place in the hierarchy, with a position, rotation and scale
  relative to its parent. It has an ID that is unique in its scene. A node
  without a parent is a root, and a scene can have several.
- **Component**: what a node carries: a geometry to draw, a camera, a light, a
  fog volume, scripts.
- **Instance**: a node that stands for another scene. That node is the _instance
  root_, and the nodes of the other scene appear under it when the game runs.
- **Own node**: a node that this scene defines, as opposed to one that an
  instance brings in.
- **Value**: a fact that this scene decides, stored with the node it belongs to.
- **Change**: another value for a fact that something else decides: a geometry,
  or an instanced scene.
- **Model scene**: a scene written by the import of a model. **Authored scene**:
  any other. Only an authored scene is played.
- **Environment**: the sky, clouds, fog, sky light, exposure and background of
  the whole scene.

## Design

### Parts

| Part                                                                            | Module             | It decides                                                    | It refuses to                           |
| ------------------------------------------------------------------------------- | ------------------ | ------------------------------------------------------------- | --------------------------------------- |
| [Format](../../src/Oxygen/Data/PakFormat_world.h)                               | Data               | What a cooked scene can say                                   | Hold a copy of another asset            |
| [Scene schema](../../src/Oxygen/Data/Schema/SceneComponents.yaml)               | Data               | Which properties exist, their defaults, ranges and change IDs | Reuse an ID                             |
| [Scene cook](../../src/Oxygen/Cooker/Import/Internal/Pipelines/ScenePipeline.h) | Cooker             | What a description or a model file means as a scene           | Publish a scene that the reader refuses |
| [Scene reader](../../src/Oxygen/Data/SceneAsset.h)                              | Data               | Whether bytes are a valid scene                               | Look at any other asset                 |
| [Scene loader](../../src/Oxygen/Content/Loaders/SceneLoader.h)                  | Content            | Which named assets must be in memory with the scene           | Load them: it only reports their names  |
| [Composition](../../src/Oxygen/Data/SceneComposition.h)                         | Data               | The value of each node once all changes are applied           | Build nodes                             |
| [Instantiation](../../src/Oxygen/SceneInstantiation/SceneInstantiation.h)       | SceneInstantiation | How the asset becomes a running scene                         | Change the asset, or invent a camera    |

What they promise:

- **The reader** takes all the bytes of one scene. It returns a scene in which
  every internal reference is good, or an error that names the broken rule. It
  never returns a part of a scene. The scene does not change afterwards, so any
  thread can read it.
- **The cook** publishes a scene only when the whole description is good. On an
  error, the scene cooked before stays.
- **The loader** hands the scene out when everything that its own nodes need is
  in memory, and not before.
- **Instantiation** applies what can be applied, and returns a list of what
  could not. The host decides whether that is good enough. The asset stays as it
  is, so it can be instantiated again.

### What a scene holds

A scene needs very little to be a scene: nodes, each with an ID, a parent and a
transform. Even that can be empty (S13). All else is optional:

- components, one kind to a table, each entry with the node that it belongs to;
- instances of other scenes;
- changes;
- how the game starts here: the starting camera, and the input contexts to
  activate, which say what the keys do;
- the environment.

A scene that has no fog volume has no table for fog volumes. Most nodes carry
one thing or nothing, so a record with room for everything would be mostly
empty, and each new kind of component would make every node of every scene
larger.

A node carries at most one camera and one light, because a node of the running
scene has room for one of each. A second lamp is a second node. An import does
the same: it adds a child node where a camera of the model needs a direction of
its own.

A component is stored complete, with the defaults of the schema written into it.
A scene therefore looks the same after a default changes, until it is cooked
again. A change is the opposite: it stores one property and nothing else,
because its purpose is to let the rest follow its owner.

What a scene never holds:

- **A copy of what it uses**: no mesh, material, image, script, or node of an
  instanced scene.
- **A result.** A node can say that it takes its visibility from its parent. It
  stores that decision, and never the answer, which exists only while the game
  runs. The same goes for positions in the world.
- **Anything about the machine or the project**: where files lie, how a tool
  shows the scene, or what the GPU does with it.
- **Its physics.** That is an asset of its own that names the scene. It is
  cooked for one physics backend, and a host without physics can run the
  courtyard and leave it unloaded.

### How a scene names things

There are four kinds of names. Each is as strong as it has to be.

**An own node: its position.** The node table and everything that points into it
are written together, in one file. They cannot disagree unless the file is
broken, and the reader checks that. A position is small and needs no search.

**A node of an instance: a path of IDs.** The car is cooked without the
courtyard. When the artist adds a wheel, positions in the car shift, and the
change that opened the door would open the bonnet. So the courtyard names the
door by the ID that the car gave it. The path has one ID for each scene on the
way down, because the same ID can occur in two scenes, and the instance root
says which of the two cars is meant.
[Scene composition](../runtime/scene-composition.md#4-node-identity-and-changes-inside-an-instance-sc-2-sc-5)
says how IDs survive a new import.

This is why every node has an ID: it is the name that others know it by. The
scripts of a scene rely on it too. They are described apart and put into the
cooked scene, and when the scene is cooked again they
[return to the nodes with the same IDs](../../src/Oxygen/Cooker/Docs/Import/scripting-pipelines.md#scene-recooks).
The name that people read is only a label. It can be empty, repeated or changed,
and nothing here depends on it.

Everything in a scene that points at a node uses these two forms: changes, the
starting camera, and script parameters. The courtyard can start in a camera that
an instance brings in, and a script on the lamp can hold the door.

**An asset: its key.** A key says which asset, and not where it is. The gate can
be in the same pak as the courtyard, in another one, or in a patch that was
mounted later. The unchanged courtyard finds the
[one that wins](patch-resolution.md#assetkey-resolution).

**An image: a position in a list.** An image has no descriptor of its own to
load. It is a row in a table of the pak or folder that holds it, and rows move
when a pak is built. The scene therefore points into its own
[list of references](asset-references.md#the-kinds-of-references), and that list
says which row it is, or gives a key when another source holds the image.
Building a pak rewrites the list and leaves the scene alone. Only the
environment uses images directly. Those of the gate belong to its materials.

A property is named too, by an ID from the schema, and a surface of a geometry
by the ID that the geometry declares. Neither depends on order or spelling.

### Values and changes

One question tells the two apart: who decides this fact?

| Fact                             | Decided by | In the courtyard                        |
| -------------------------------- | ---------- | --------------------------------------- |
| Where the gate stands            | Courtyard  | A value of the gate's node              |
| The brightness of the lamp       | Courtyard  | A value of the lamp's light             |
| The material of the gate         | Geometry   | Nothing, or a change on the gate's node |
| The angle of the car's door      | Car        | Nothing, or a change below the car      |
| The speed of a script on the car | Car        | Nothing, or a change below the car      |

A component that draws a geometry is therefore only a node and a key. The
materials are not listed, since the geometry has them. The rust is a change, and
so are another visibility or shadow for one surface, or another choice of levels
of detail.

An own node cannot have a change of a fact that the scene decides itself. The
lamp would then have two brightnesses, and each reader would have to know which
one counts. The reader refuses such a scene.

Below an instance, a change can set any property that the schema knows and the
node has, and any parameter of a script there. It cannot add or remove a node of
the car, or give it another parent: a change is a value for something that
exists. To add to the car, the designer hangs an own node under the instance
root.

The change of a surface also records which layout of surfaces it was made for.
If the gate is cooked again with other surfaces, the rust is not put on whatever
now carries the ID. It has no effect, and that is reported (S6).

### Model scenes and authored scenes

The car and the courtyard have the same format. The import writes nodes,
geometry, cameras and lights, and no start or environment, since a model file is
not a place to play. It marks the result as a model scene.

One format means that one mechanism places both. A courtyard can be instanced in
a town exactly as a car is in the courtyard, and every tool that reads scenes
reads both.

The mark is there because the two have different owners. An import writes its
model scene again each time, so what people decide belongs in the scene that
instances it. And a host that is asked to run a scene can refuse a model with a
clear reason (S12), instead of showing something without a start.

### What a load brings into memory

A loaded scene has everything that its **own** nodes need. What belongs to
another scene, or is only used at the start, comes with instantiation.

| The courtyard names         | With the load                  | If it is missing            |
| --------------------------- | ------------------------------ | --------------------------- |
| Geometry, with all it needs | Yes                            | The scene does not load     |
| Materials of its changes    | Yes                            | The scene does not load     |
| Its scripts                 | Yes                            | The scene does not load     |
| Assets in script parameters | Yes, except scenes and physics | The scene does not load     |
| Images of its environment   | Yes                            | The error texture is shown  |
| Instanced scenes            | No                             | That instance stays empty   |
| Input contexts to activate  | No                             | That context does not start |

The line follows from two needs:

- **A fault stays where it is.** The gate is part of the courtyard. Without it
  the courtyard is not what the designer made. The car is a scene of its own,
  and its loss costs the cars and nothing else.
- **A load cannot wait for itself.** The loader relies on dependencies that
  [form no cycle](asset-loader.md#limits). If scenes were dependencies of
  scenes, a courtyard inside a town inside the courtyard would never finish.
  Composition walks the instances one by one, sees the circle, and ends it
  there. Scenes and physics assets named by a script parameter stay out too.

The instances and input contexts are still in the scene's list of references. A
pak can thus be checked for completeness, and a tool can say what a scene uses,
without loading anything.

The price is that a loaded scene is not all in memory. Instantiation can wait
for the disk again, and a host that hides loading must hide both steps.

The load also finds out which physics asset targets the scene. It does not load
it. That is the [caller's decision](asset-loader.md#dependencies).

### When a scene is refused

A fault inside the scene and a mismatch with something outside it get opposite
answers.

**Inside, everything must be right** (S10, S11). Two nodes with one ID, a
component of a node that does not exist, parents that form a circle, a light
brighter than its range allows: all this can be seen in the scene's bytes alone,
and none of it can come from a good cook. The reader refuses the whole scene. It
does not skip a bad record, because the designer would then look for a lamp that
nobody says is gone.

**Outside, things change** (S5, S6, S7). The car was good when the courtyard was
cooked, and it is good now. They only no longer match. To refuse the courtyard
would let every import by an artist stop the scenes of others, so the change
waits without effect. The description keeps it, and it works again when the door
returns. The cook warns at the same place, because it is there that the designer
can act.

The cook is stricter than the game about missing assets. It refuses a reference
that it cannot find, of any kind, because at that moment the author is present
and a wrong name is the likely cause.

The person in front of the game sees a message instead of the scene when the
load fails, and the scene with less in it otherwise. The
[player](../runtime/scene-instantiation-and-player.md#behavior) shows the first.
The details are in the log and in the list that the host gets from
instantiation.

### How the format grows

- **A new kind of component** is a new table with its own type. Scenes that do
  not use it do not get larger.
- **A new property** gets an entry in the schema, with a default, a range and an
  ID of its own. It can then be changed below an instance like any other,
  without a new kind of record. IDs are never renumbered or reused.
- **A new part of the environment** is a new kind of record there.
- **A new fact about the whole scene** goes beside the start of the game, not
  onto a node that happens to be the root.

Each of these raises the one version of the format. A reader accepts its own
version and nothing else, and refuses types that it does not know. Content is
cooked again from its sources (S11). To read older scenes would keep every past
form alive in the reader and in its checks. To skip unknown parts would hide
what the designer placed.

### Walk through: the courtyard with the open door

```mermaid
sequenceDiagram
  participant C as Scene cook
  participant L as Asset loader
  participant I as Instantiation
  Note over C: 1. names to keys,<br/>door is there
  C->>L: 2. cooked courtyard
  Note over L: 3. read and check
  Note over L: 4. load gate, rust,<br/>script, sky image
  L->>I: 5. courtyard
  I->>L: 6. car, by key
  L-->>I: car scene, loaded
  Note over I: 7. compose: one<br/>door changes
  Note over I: 8. build the nodes,<br/>then start
```

1. The cook turns each name in the description into a key. It reads the cooked
   car and finds the door that the change names.
2. It publishes a scene with a gate, a lamp and two instances of one key. The
   change says: below the node of the right car, the door, its rotation, this
   value.
3. The game asks for the courtyard. A worker reads the whole file, and the
   reader accepts it.
4. The loader loads what the own nodes need. The car is in the list of
   references, but nobody loads it yet.
5. The game gets the courtyard and asks for it to be instantiated.
6. Instantiation asks for the car once, although it stands there twice. The
   loader brings it with its geometry and materials.
7. Composition gives the nodes of the car twice. Only below the right one does
   the door get another rotation.
8. The nodes are built, the camera at the entrance becomes active, the input
   contexts start, and last the scripts.

### Walk through: the door is gone

The artist joins the doors to the body of the car and imports it again. Nobody
cooks the courtyard.

```mermaid
sequenceDiagram
  participant L as Asset loader
  participant I as Instantiation
  participant H as Host
  participant C as Scene cook
  Note over L: 1. courtyard loads<br/>as before
  L->>I: courtyard
  I->>L: 2. car, by key
  L-->>I: new car
  Note over I: 3. no node has<br/>the ID of the door
  I->>H: 4. scene, one issue
  Note over C: 5. next cook:<br/>a warning
```

1. The courtyard did not change, and its own nodes have all they need. The load
   succeeds.
2. The key of the car now leads to the new car, which is valid.
3. Composition follows the path of the change and finds no such node. It does
   not look for a similar name, or for the node now at that position.
4. Both cars stand in the courtyard with closed doors. The host gets an issue
   with the instance and the path, and the log has a warning.
5. When the designer cooks the courtyard again, the cook warns at the change and
   leaves it out of the cooked scene. The description still has it. The designer
   removes it, or asks the artist for the door.

Had the file of the courtyard been damaged instead, the first step would have
ended it: the reader refuses the scene, and the game gets an error and no scene.

## Decisions

| #   | Decision                             | Reason                                  | Rejected                                                              |
| --- | ------------------------------------ | --------------------------------------- | --------------------------------------------------------------------- |
| D1  | A scene names what others decide     | A better car reaches every scene.       | One complete file for each scene: simplest to load, soon out of date. |
| D2  | A change stores one property         | The rest follows its owner.             | A copy of the component: an open door would also be frozen in place.  |
| D3  | Own facts are values, never changes  | One fact has one place.                 | Changes for everything: each fact could be stated twice.              |
| D4  | Positions inside, IDs between scenes | Order lasts within one cook only.       | IDs everywhere: a search for each use. Names: not unique.             |
| D5  | Assets by key                        | A patch or another pak can supply one.  | Paths or file positions: they tie the scene to one package.           |
| D6  | One format for models and places     | Placing and inspecting work for both.   | A format for models: a second path in every reader.                   |
| D7  | Components in optional tables        | A scene pays only for what it uses.     | One large record for each node: mostly empty.                         |
| D8  | Instances load at instantiation      | A lost car does not cost the courtyard. | Load all at once: simpler for the host, but one fault stops it all.   |
| D9  | A broken scene is refused whole      | The fault shows where it is.            | Skip bad records: parts would be missing without a word.              |
| D10 | A mismatch outside is reported       | Assets change at different times.       | Refuse: one removed part would stop every scene with the car.         |
| D11 | Physics is an asset beside the scene | It is cooked for one backend.           | Tables in the scene: every host would carry them.                     |
| D12 | One version, no older readers        | Content can be cooked again.            | Readers for old versions: each must be kept right for good.           |

The base is not special to Oxygen. In glTF, Unity and Godot too, a scene is a
tree of nodes whose transforms are relative to their parents. An imported model
therefore keeps its hierarchy. A transform is stored as position, rotation and
scale, one of the two forms that
[glTF](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#transformations)
allows. The other, a matrix, would not let a change move the door without also
restating its rotation.

## Limits

- **A scene is loaded whole.** It is read, checked and decoded in one piece, on
  a worker thread, so the work grows with its nodes and components and never
  stops a frame. A world that is too large for that is several scenes, and the
  host decides which are loaded. The format has no parts that load on their own.
- **Counts:** a description can hold 65,535 nodes. The format itself has room
  for far more, and instances can be nested without limit.
- **Changes are values.** A scene that needs another structure than its model
  needs another model, or own nodes beside it.
- **Lights of the sky:** the sky has a fixed number of places for a sun or a
  moon. In one scene each place has at most one light, or the scene is refused.
  When two scenes that meet through an instance claim the same place, neither is
  broken, so instantiation reports it.
