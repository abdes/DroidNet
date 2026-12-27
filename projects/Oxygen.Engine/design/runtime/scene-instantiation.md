# Scene instantiation

- **Purpose:** How a loaded scene becomes one that runs, where the game begins
  in it, and what happens to the parts that cannot be made.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A loaded scene is a description that nobody can change. A running scene has
nodes that move, lamps that go out and scripts that act. Instantiation makes the
second from the first: it creates the nodes, puts the components on them, opens
the right camera, activates the keys, and starts the scripts. It applies what
the scene says and nothing else. What cannot be applied is left out and listed,
and the rest of the scene runs.

It is one library, [SceneInstantiation](../../src/Oxygen/SceneInstantiation),
that every program uses which shows a cooked scene. What a scene says is
explained in [scene asset](../content/scene-asset.md), and how scenes in scenes
come together in [scene composition](scene-composition.md).

## Why

The harbour is cooked: a quay, a crane with a script, two ships, an evening sky,
and a camera at the gate. An example program loads it and shows it. The game
that is sold later must show the same harbour.

At first, the example did this alone, with some thousand lines of its own. It
also did a few friendly things. If there was no camera, it made one. If the
camera had an odd shape, it corrected it. All that is good for an example, and
bad for a game: the designer sees a picture, thinks that the scene is ready, and
the player gets a black window. And every new program had to copy the thousand
lines, with their mistakes.

Then there is the question where the game begins. The harbour has a camera at
the gate, one on each ship, and one in the lighthouse. It has keys for walking
and keys for steering a ship. Which of them count in the first second?

## What happens

| #   | Situation                                                            | What happens                                                                                     |
| --- | -------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------ |
| N1  | The harbour starts                                                   | It looks as it was made. The picture is that of the gate, the walking keys work, the crane turns |
| N2  | The file of a ship is gone                                           | The harbour runs without the ship. The list has an entry for each place where it should be       |
| N3  | No camera was chosen as the first one                                | The first camera of the scene is taken, and the list says which                                  |
| N4  | The game is to begin on a ship, and that ship has no camera any more | The same                                                                                         |
| N5  | There is no camera at all                                            | The scene is there, and has no picture. The host decides what it shows                           |
| N6  | The harbour and a ship both have a sun                               | The harbour's own is the sun. The other lamp is left out, and the list says why                  |
| N7  | The walking keys are missing                                         | The steering keys work, if the scene starts them too. The list names the missing ones            |
| N8  | A script makes the lighthouse camera the active one                  | The next picture is taken from there                                                             |
| N9  | The active camera is destroyed                                       | The scene has no active camera, until a script or the host chooses one                           |
| N10 | The harbour is started a second time                                 | It begins as the first time. Nothing of the first run is left in it                              |
| N11 | The player leaves while the harbour is being loaded                  | The work stops, and the half-made scene is thrown away. Nobody has seen it                       |

## The idea

**Everything that the running scene needs is said in the asset. Starting it adds
nothing, and what is wrong with a part costs only that part.**

- Two programs that start the same harbour show the same harbour.
- Where the game begins is a fact about the place, like the sky. So the scene
  says it, and not the program.
- A list of problems is a result, and no failure. Whether a harbour without one
  ship is good enough is for the host to say.

```mermaid
flowchart LR
  asset[("Loaded<br/>scene")] --> sky["Sky"]
  sky --> compose["Load and<br/>compose"]
  compose --> nodes["Nodes and<br/>components"]
  nodes --> start["Camera<br/>and keys"]
  start --> scripts["Scripts"]
  scripts --> run(["Running<br/>scene"])
  scripts --> list(["List of<br/>problems"])
```

## Terms

- **Running scene**: a live tree of nodes, made for one run of the game.
- **Host**: the program that runs the engine and shows the scene, such as the
  [player](player.md).
- **Active camera**: the node through whose camera the scene is seen.
- **Starting camera**, **starting input contexts**: what the scene says about
  the first moment. An input context says
  [what the keys do](../content/input-assets.md).
- **Issue**: one entry of the list: a code, the scene and the node that it
  concerns, and a text.

## Design

### Parts

| Part                                                                      | Module             | It decides                                            | It refuses to                                  |
| ------------------------------------------------------------------------- | ------------------ | ----------------------------------------------------- | ---------------------------------------------- |
| [Instantiation](../../src/Oxygen/SceneInstantiation/SceneInstantiation.h) | SceneInstantiation | The order of the steps, and which record becomes what | Draw, or invent something that the scene lacks |
| [Environment](../../src/Oxygen/SceneInstantiation/EnvironmentHydration.h) | SceneInstantiation | What the sky, fog and exposure of the scene are       | Take the environment of an instance            |
| [Composition](scene-composition.md)                                       | Data               | Which nodes there are, with which values              | Make them                                      |
| [Script attachment](../scripting/starting-scripts.md)                     | Scripting          | What became of each script                            | Create nodes                                   |
| [Scene](../../src/Oxygen/Scene/Scene.h)                                   | Scene              | Which camera is active, and whether a node can be one | Choose one by itself                           |
| Host                                                                      | The program        | When the scene is shown, and what an issue means      | Change what the scene says while it is made    |

**What instantiation needs:** a loaded scene, and an empty running scene to put
it in. What the scene's own nodes use is in memory already, because the
[load](../content/scene-asset.md#what-a-load-brings-into-memory) has brought it.
A host can also give it the scripting. Without it, no script runs, and all else
is the same.

**What it promises:** it returns the nodes, in the order of the asset, with the
issues, with the input contexts to start, and with what became of each script.
It does not fail because of the content. The asset is not changed, so it can be
started again (N10).

It runs on the main thread, and gives way to the game while it waits for a file.

### The order

Each step can rely on the ones before it:

1. **The environment** of the outermost scene. It needs no node.
2. **The scenes that are instanced** are loaded, and those in them, each once,
   however often it is used. Then all are
   [put together](scene-composition.md#following-the-instances).
3. **The nodes**, for one occurrence after the other, the outer ones first. An
   instance needs its root to hang on. All nodes of an occurrence are created
   before the first of them gets its parent, because a parent can stand behind
   its child in the list.
4. **The components** on each node: what it shows, a camera, a light, a volume
   of fog. Each instance root also remembers
   [what it is made of](live-instances.md#what-the-root-remembers), so that it
   can be changed later.
5. **The active camera.** It may be on a ship, so all ships must be there.
6. **The input contexts** are loaded, in the order of the scene, each with its
   priority. They begin to act when the scene is shown.
7. **The scripts**, those of the instances first, and the scene's own last. They
   come at the end, so that a script finds every node and the camera. They run
   once the scene is shown, and find the keys too. A script that turns a key off
   at its start is not overruled afterwards.

### Where the game begins

The scene names one node with a camera as its starting camera. It can be one of
its own, or one that an instance brings in, such as the one on the left ship.
While the game runs, the scene has one active camera, or none. It is chosen at
the start, and afterwards by whoever calls `SetActiveCamera`: a script (N8), or
the host. A node without a camera is refused, and the old one stays.

If no starting camera was chosen, or it is gone, the first camera in the
[order of the composition](scene-composition.md#following-the-instances) is
taken (N3, N4). This is a help for whoever has just begun, and it is always
reported, because "first" changes when somebody adds a node.

The scene also lists the input contexts that work from the first moment. This
list is the only way in which a context starts by itself. Scripts turn others on
and off, with
[`activate_context` and `deactivate_context`](../../src/Oxygen/Scripting/Bindings/Packs/Input/InputBindings.cpp).

They are given to the host and not to the input, because the scene is still
behind the curtain, and the one that is shown has the keys. The
[host starts them](host.md#the-keys-of-a-scene) at the moment in which the scene
is shown, with nothing left of the scene before.

Other engines have found the same answers:

| Engine | Camera                                                                       | Keys                                              |
| ------ | ---------------------------------------------------------------------------- | ------------------------------------------------- |
| Unity  | The cameras of the scene. The one with the tag `MainCamera` is `Camera.main` | `PlayerInput` names a default action map          |
| Godot  | The camera that is marked `current`, or else the first one that was added    |                                                   |
| Unreal | The view target of the player                                                | Mapping contexts are added when the player starts |

### What is applied, and what is not

Each issue belongs to one place, and everything else goes on:

| What is wrong                                                                               | What the scene is without          | Code                                           |
| ------------------------------------------------------------------------------------------- | ---------------------------------- | ---------------------------------------------- |
| An image of the environment has no place to come from                                       | Its environment, as a whole        | `scene.environment.invalid`                    |
| A scene to instance is missing (N2), or contains itself                                     | That instance                      | `scene.instance.missing`, `.cycle`             |
| A change has [no target](scene-composition.md#what-does-not-fit)                            | That change                        | `scene.instance.change_unresolved`             |
| A geometry is not in memory                                                                 | What this node shows               | `scene.renderable.geometry_missing`            |
| The [surfaces of the geometry](../content/scene-asset.md#values-and-changes) are others now | That change                        | `scene.override.not_applied`                   |
| A light, camera or fog is refused by its node (N6)                                          | That component. The node is there  | `scene.component.not_attached`                 |
| The starting camera is gone (N4), or was never chosen (N3)                                  | Nothing. The first camera is taken | `scene.starting_camera.unresolved`, `.missing` |
| No camera (N5)                                                                              | A picture                          | `scene.camera.none`                            |
| An input context is missing (N7)                                                            | That context                       | `scene.input_context.invalid`                  |

An issue says three things: what is missing, in which scene and at which node it
was asked for, and why. "The light of `Lamp` is left out: the sky's first light
is already `Sun`" sends the designer to the right lamp. The log has each issue
too, as a warning.

The sun needs this most, because nobody has made a mistake (N6). Two scenes with
a sun each are good until one contains the other. The scene's own lamp is there
first, so it stays the sun.

Problems of scripts are not issues. They have
[a list of their own](../scripting/script-diagnostics.md), with a line in a
file, and some of them come only when a compiler has finished.

### What the host does

- **It makes the scene aside.** Loading takes several frames, and in between the
  scene is half made. So the host shows it only when all is done, and throws it
  away when somebody has left (N11).
- **It says no to a model.** The scene of a model has no start. The player
  [refuses to play it](player.md#what-happens).
- **It decides about the list.** The player shows a scene with issues, and
  passes the list on. It does not show one without a camera.
- **It gives the scene its keys** when it shows it, on top of
  [its own](host.md#the-keys-of-a-scene).
- **It may add what is its own**, once the scene is there. The examples make a
  camera when there is none, because their purpose is to show something. This is
  not part of the scene, and the game does not do it.
- **It starts the physics**, on the nodes that it got back. This is
  [physics of a scene](../physics/scene-and-simulation.md#beginning-and-end).
  The player [does not do it yet](../../ROADMAP.md#ph-01).

### Walk through: the harbour in the evening

```mermaid
sequenceDiagram
  participant loader as Loader
  participant inst as Instantiation
  participant scene as Running scene
  Note over inst: 1. Harbour,<br/>empty scene
  inst->>scene: 2. Evening sky
  inst->>loader: 3. Ship
  loader-->>inst: Ship, once
  inst->>scene: 4. Quay, crane,<br/>two ships
  inst->>scene: 5. Camera<br/>at the gate
  inst->>loader: 6. Walking keys
  loader-->>inst: Context
  inst->>scene: Scripts
  Note over inst: 7. Nodes, keys,<br/>no issues
  Note over scene: 8. Is shown
```

1. The host has loaded the harbour, and gives an empty scene with it.
2. The sky is set.
3. The harbour contains the ship twice. It is asked for once, and comes with its
   hull, its sails and its wood.
4. First come the nodes of the harbour, then those of each ship below its root.
   The hatch of the left ship is open, because the composition says so.
5. The camera at the gate becomes the active one.
6. The walking keys are loaded. Then the scripts are attached, last the one of
   the crane.
7. The host gets the nodes, the walking keys and an empty list.
8. It shows the scene and starts the keys. In the next gameplay phase the crane
   turns.

**When it fails (N2, N4).** The file of the ship is gone, and the game was to
begin at the ship's wheel. In step 3 the loader brings nothing. The composition
leaves both places empty, with an issue for each. In step 5, the starting camera
leads into the left ship, and there is no such node. So the camera at the gate
is taken, as the first one, with a third issue. The crane turns, and the host
gets a list of three. The player shows the harbour, and the log says why it is
so empty.

### What is not so yet

The code departs from this design in these places:

- **An issue does not say why a component is refused.** For a second sun, the
  list says "cannot attach the light". The reason is in the log only, in a line
  that names no scene. Scenes are named by their keys, and not by their paths
  ([#252](https://github.com/abdes/DroidNet/issues/252)).
- **The scenes are loaded one after the other.** A harbour with thirty different
  ships waits for thirty files in a row
  ([#253](https://github.com/abdes/DroidNet/issues/253)).
- **A patch that is mounted between the load and the start** mixes two versions
  ([#150](https://github.com/abdes/DroidNet/issues/150)).

## Decisions

| #   | Decision                                                        | Why                                                                                                  | Rejected                                                                                            |
| --- | --------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------- |
| D1  | A library of the engine starts scenes                           | A game cannot depend on the code of an example, and all programs show the same                       | Each program does it. It was so, and each one had other mistakes                                    |
| D2  | Nothing is invented or corrected                                | The designer must see what the player will see                                                       | Make a camera, or mend its near plane. The scene would look ready, and not be                       |
| D3  | Problems are a list, not a failure                              | One missing ship is easier to find in a harbour than in a black window                               | Refuse the scene. An artist who removes a ship would stop everyone                                  |
| D4  | The scene names its first camera                                | Which one is first is a fact about the place                                                         | A mark on the camera. Two can have it, and an instanced ship brings its own                         |
| D5  | The scene lists its input contexts                              | The same keys can work from the start in one scene, and not in the next                              | A flag in the context itself. Every context that was loaded, for whatever reason, then began to act |
| D6  | Without a choice, the first camera is taken, and it is reported | A first scene shows something at once                                                                | No picture. Whoever has just placed a camera would not understand why                               |
| D7  | Instanced scenes are loaded here, and not with the scene        | A missing ship [does not cost the harbour](../content/scene-asset.md#what-a-load-brings-into-memory) | Load all at once. Simpler for the host, who now has to wait twice                                   |
| D8  | Scripts come last                                               | They find everything, and have the last word                                                         | Attach each with its node. It would find those that are made already, and miss the others           |

## Limits

- **All at once.** A scene is made as a whole. Its nodes are created in one go
  on the main thread, so a very large scene holds a frame.
- **It adds to what is there.** If the running scene has nodes already, they
  stay. Its environment and its active camera are replaced.
- **A half-made scene** is the host's to throw away. It has touched nothing but
  itself.

## Reference

`Instantiate` starts a scene, and `InstantiateUnder` places one below a live
node ([live instances](live-instances.md)). All codes are in `issue_codes` of
the [header](../../src/Oxygen/SceneInstantiation/SceneInstantiation.h), and in
`CompositionIssueCode` of the [composition](scene-composition.md).

In a script, `oxygen.scene.active_camera()` returns the active camera, and
`oxygen.scene.set_active_camera(node)` returns whether it could be set.
