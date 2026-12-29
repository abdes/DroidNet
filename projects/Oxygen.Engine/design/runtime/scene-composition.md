# Scene composition

- **Purpose:** How scenes that contain other scenes become one, and whose word
  counts when two of them speak about the same thing.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A town contains a harbour, the harbour contains two ships, and each ship has a
lantern. Each of these is a scene of its own, made by somebody else, on another
day. Composition puts them together: it follows the instances, applies what each
scene wants to be different, and gives one tree in which every value is final.
When a part has changed or is gone, the rest still comes together, and the
result says what did not fit.

What a scene can say about another one is explained in
[scene asset](../content/scene-asset.md#values-and-changes). How the result
starts to live is [scene instantiation](scene-instantiation.md).

## Why

The artist makes the ship, with a lantern that shines white. The harbour master
parks it twice and wants the lantern of the left ship red. Then somebody builds
a town around the harbour. It is a feast day, and that same lantern has to be
green.

What colour is it? The answer is needed in many places. The cook has to say
whether the change still does something. The game has to light the lamp. A tool
wants to show that the lantern is green, and that the town said so. If each of
them worked it out alone, the tool would one day show red while the game shows
green.

And the answer has to be found again and again. The artist gives the ship a
better hull, and both ships in the harbour of the town must have it, although
nobody has touched the harbour or the town.

## What happens

| #   | Situation                                                              | What happens                                                                                  |
| --- | ---------------------------------------------------------------------- | --------------------------------------------------------------------------------------------- |
| C1  | The harbour contains the ship twice                                    | There are two ships. Each can be changed alone                                                |
| C2  | The harbour makes the left lantern red                                 | Only the left one is red. All else comes from the ship                                        |
| C3  | The town makes the same lantern green                                  | It is green in the town. The harbour alone still shows it red                                 |
| C4  | The artist changes the ship                                            | It is new in every harbour and town, except for what they had changed                         |
| C5  | The artist removes the lantern                                         | The change has no effect, and is reported. Ships, harbour and town are there                  |
| C6  | The harbour widens the inner cone of a lamp beyond the ship's outer    | The two do not fit together. The lamp shines as the ship says, and this is reported           |
| C7  | The ship is missing                                                    | The harbour has two empty places, and this is reported                                        |
| C8  | The ship contains the harbour                                          | The circle ends where the harbour would come again, and this is reported                      |
| C9  | The ship has a sky with a sun, a starting camera or keys of its own    | They do not count. The outermost scene decides them                                           |
| C10 | A script on the ship's crane is to lift a crate that is in the harbour | The harbour says so with a change. It means its own crate, although the script is on the ship |

## The idea

**The way to a node is its name, and the outermost scene that speaks about it
has the last word.**

What follows:

- "The lantern of the left ship" is always one node, however many ships and
  lanterns there are.
- Whoever puts a thing somewhere can say how it should be there. Whoever puts
  _that_ into something larger can say it again.
- A scene stores only what it says itself. So everything it does not speak about
  follows its owner (C4).

```mermaid
flowchart TB
  town["Town:<br/>lantern green"] -->|contains| harbour["Harbour:<br/>lantern red"]
  harbour -->|contains| left["Left ship:<br/>lantern white"]
  harbour -->|contains| right["Right ship:<br/>lantern white"]
  left --> green(["Green"])
  right --> white(["White"])
```

## Terms

_Instance_, _instance root_, _own node_, _change_, _model scene_ and
_environment_ are explained in [scene asset](../content/scene-asset.md#terms).
This page adds:

- **Occurrence**: one scene at one place of the tree. The ship is one scene, and
  has two occurrences in the harbour.
- **Path**: the IDs that lead from an instance root to a node, one for each
  scene on the way.
- **Level**: how deep an occurrence is. The outermost scene has level 0.
- **Supplier**: who has given a value: the occurrence whose scene owns it or has
  changed it, or a program that has asked for the composition.

## Design

### Parts

| Part                                                                       | Module | It decides                                            | It refuses to                            |
| -------------------------------------------------------------------------- | ------ | ----------------------------------------------------- | ---------------------------------------- |
| [Composition](../../src/Oxygen/Data/SceneComposition.h)                    | Data   | Which nodes there are, and every value of each        | Load a scene, or make a live node        |
| [Record writers](../../src/Oxygen/Data/SceneRecordFields.h)                | Data   | How one property is written into a record             | Know where the value comes from          |
| [Generated changes](../../src/Oxygen/Data/Schema/Generated.SceneChanges.h) | Data   | Which properties exist, and which values each accepts | Leave out a property that the schema has |

Four callers use it, and none of them has rules of its own:

| Caller                                                                       | What it wants to know                              | Where its scenes come from    |
| ---------------------------------------------------------------------------- | -------------------------------------------------- | ----------------------------- |
| [The cook of a scene](../cooking/scenes.md#changes-of-what-others-made)      | Which changes do something                         | The cooked folders            |
| [Instantiation](scene-instantiation.md), [live instances](live-instances.md) | What to build, and what one node is now            | The loader                    |
| [Scene queries](../content/asset-loader.md#parts)                            | What a tool can show of a scene that is not loaded | The descriptors in the mounts |
| [Inspector](../../src/Oxygen/Cooker/Tools/Inspector/README.md)               | Everything, with the supplier of each value        | One cooked folder             |

What composition promises:

- It gets a scene, and a function that finds other scenes by their key. It
  returns all occurrences with all their nodes and scripts, each value final and
  with its supplier. It also returns two lists: the changes that found nothing,
  and what else went wrong.
- It always returns. A scene that is missing, or a change that does not fit,
  costs its own place and nothing else.
- The same scenes give the same result, on any thread. It reads files no more
  than it makes nodes, so a test can do without either.
- It can work out a single node again, with the same steps and the same result.

### Following the instances

The outermost scene is the first occurrence. Then each of its instances is
followed to the end before the next one: the left ship with all that it
contains, and then the right ship. This order is part of the promise. "The first
camera of the scene" means the first one in this order, with the nodes of a
scene before those of its instances.

The instances are followed when the game runs, and not when the harbour is
cooked. A harbour that had copied the ships would show the old hull until it is
cooked again (C4). It also would have to be cooked again whenever a node of the
ship moves to another place in the ship's list, since the scripts and physics of
the harbour count its own nodes.

A scene that contains itself is found by looking at the way back to the
outermost scene, and not by counting levels (C8). Two ships in one harbour are
no circle. A harbour in a ship in the harbour is.

### The way to a node

The town means the lantern like this:

```text
instance root   harbour             a node of the town
path            left ship           a node of the harbour
                lantern             a node of the ship
```

Each element is the ID that the scene in question has given to its node. A name
would not do, because names repeat and are corrected. A position in the list
would not do either, because it changes when somebody adds a node. An ID stays:

- In a described scene, the [description](../cooking/scenes.md#reference) says
  it, and it moves with its node.
- In the scene of a model, it is
  [computed at each import](../cooking/importing/model-imports.md#the-parts-of-a-model-keep-their-identity)
  from the names in the model file, and stays the same as long as they do.
- A script on a node has an ID [of its own](../cooking/scene-scripts.md), so a
  change of its speed does not move to the next script when their order changes.

A path that is wrong at one place leads nowhere. Composition never takes the
nearest one: a wrong guess would open another hatch, and nobody would know why.

### Whose word counts

The owner of the node speaks first. Then the scenes around it, from the inside
to the outside, and each can replace what was said before:

| Colour of the left lantern | Said by | In the harbour alone | In the town |
| -------------------------- | ------- | -------------------- | ----------- |
| White                      | Ship    | Replaced             | Replaced    |
| Red                        | Harbour | **Counts**           | Replaced    |
| Green                      | Town    | -                    | **Counts**  |

This is decided for each property alone. The town says nothing about the
brightness, so the brightness is that of the harbour, or else that of the ship.

What can be changed is every property that the
[scene schema](../../src/Oxygen/Data/Schema/SceneComponents.yaml) has for a
component of the node, and every parameter of its scripts:

- **Place and size** change one axis at a time. A ship that lies 2 m further to
  the left still follows the artist in height.
- **A rotation** changes as a whole. It is stored as one quaternion, and a
  single angle can be read out of it in more than one way.
- **What the geometry decides**, such as the material of a surface, is not in
  the node. The change is kept beside it, and applied when the geometry is
  there.
- **A parameter** keeps its kind. Where the script expects a number, a text is
  refused. Whether the script still has this parameter is seen when it
  [starts](../scripting/starting-scripts.md).

A value can point to a node (C10), or to a row in a table, such as the levels of
detail. Then it is read in the scene that has said it. This is what the supplier
is for: the crate is looked for in the harbour, although the crane belongs to
the ship.

### What does not fit

Ships change without the harbour. So a mismatch is a normal result, and has one
of these outcomes:

| What is found                                       | What happens                                            | Reported as                     |
| --------------------------------------------------- | ------------------------------------------------------- | ------------------------------- |
| No such node, or one on the way that is no instance | The change has no effect (C5)                           | Change without a target         |
| The node has no such component, or no such script   | The same                                                | The same, with this reason      |
| A value of the wrong kind                           | The value from the inside stays                         | `scene.instance.change_invalid` |
| Values that are good alone, and not together        | The component stays as its owner made it (C6)           | `scene.instance.change_invalid` |
| The scene is missing or unreadable                  | The instance root stays, without anything below it (C7) | `scene.instance.missing`        |
| The scene is one of those around it                 | The same (C8)                                           | `scene.instance.cycle`          |
| The scene's script parameters cannot be read        | Its nodes are there. The parameters are not             | `scene.instance.record_invalid` |

The fourth row needs a word. An inner cone must be narrower than the outer one,
and a near plane lies before the far plane. The harbour has changed the inner
cone only, and both were good, until the artist made the outer cone smaller. So
the pair is judged when all changes are in, and not one by one: a harbour that
widens both cones is right, whichever it names first. When a pair does not fit,
none of the changes of this component count. To take half of them would make a
lamp that nobody has asked for.

### What an instance does not bring

An instance is a thing at a place. What concerns the whole place is decided by
the outermost scene alone (C9):

- the environment, since there is one sky;
- which light is the sun, and which the moon;
- the starting camera and the input contexts, since the game starts once.

The lights themselves come with the instance, like all of its nodes. A light
that is the sun of the ship is an ordinary directional light in the harbour.
Nothing is reported, because nobody has made a mistake. Which lights shine is
for the harbour to say: it turns off one that it does not want with a change of
_affects world_. The engine does not guess.

The harbour can also make a light of the ship its sun, with a change of the
[atmosphere slot](../content/scene-asset.md#limits). Only the outermost scene
can: when a town contains this harbour, the town decides again.

### Walk through: the lantern in the town

```mermaid
sequenceDiagram
  participant caller as Caller
  participant comp as Composition
  participant find as Finds scenes
  caller->>comp: 1. Town
  Note over comp: 2. Own nodes.<br/>One change
  comp->>find: 3. Harbour?
  find-->>comp: Harbour
  Note over comp: 4. Pass on: green.<br/>Add: red
  comp->>find: 5. Ship?
  find-->>comp: Ship
  Note over comp: 6. White, red,<br/>green
  comp-->>caller: 7. Tree, no issues
```

1. The game wants to start the town, and has loaded all three scenes.
2. The town has a square and an instance. Its one change is: harbour, then left
   ship, then lantern: green.
3. The harbour is asked for by its key.
4. The change names a node of the harbour that is an instance root, and goes on
   from there. So it is passed on to the left ship. The harbour's own change,
   red, goes the same way.
5. The ship is asked for. It is the same scene for both.
6. At the left ship, both changes have arrived at a node. The lantern begins
   white, becomes red, and then green, because the town is further out. At the
   right ship nothing arrives.
7. The tree has four occurrences: the town, the harbour and two ships. Each
   value knows who gave it.

**When it fails (C5).** The artist has thrown the lantern away. In step 6, the
last element of both paths names no node of the ship. Both changes go to the
list of changes without a target, one for the town and one for the harbour, each
with its instance root and path. The ships are there, without a lantern. The
harbour and the town keep their changes, so if the lantern comes back, it is
green again.

### What is not so yet

The code departs from this design in these places:

- **Values that do not fit together are not noticed** (C6). The cook accepts an
  inner cone that is wider than the outer one, without a warning. In the game,
  the lamp then has no light at all. A near plane behind the far plane reaches
  the camera ([#249](https://github.com/abdes/DroidNet/issues/249)).
- **An instance has no physics.** The physics of the ship is not looked for
  ([#165](https://github.com/abdes/DroidNet/issues/165)).

## Decisions

| #     | Decision                                                 | Why                                                                                            | Rejected                                                                                                                                                                          |
| ----- | -------------------------------------------------------- | ---------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| SC-1  | Instances are followed when the game runs                | A new ship appears without cooking a harbour, and the harbour's own nodes keep their positions | Copy the nodes at the cook. Faster to start, and out of date the next day                                                                                                         |
| SC-2  | A node is named by a path of IDs                         | Names repeat, and positions shift                                                              | A path of names: a corrected name would open another hatch                                                                                                                        |
| SC-4  | An instance brings nodes and scripts, no sky or start    | There is one sky, and one start                                                                | Mix them. Nobody could say which sky wins                                                                                                                                         |
| SC-5  | A change without a target is reported, and has no effect | Models come with errors, and get better                                                        | An error. One missing hatch would stop a town                                                                                                                                     |
| SC-6  | The outermost scene has the last word                    | Whoever uses a thing knows the place where it stands                                           | The innermost. Then nobody could change what a harbour has changed                                                                                                                |
| SC-7  | One composition for cook, game and tools                 | They cannot disagree                                                                           | One for each. The first one was hidden in the game, and the cook could not use it                                                                                                 |
| SC-8  | Each property is changed alone                           | The rest still follows its owner                                                               | Replace the whole component. A red lantern would keep yesterday's brightness                                                                                                      |
| SC-9  | Values that depend on each other are judged at the end   | The order in which changes are written must not matter                                         | Judge each one when it is applied. Two good changes could fail                                                                                                                    |
| SC-10 | A light of an instance shines, and is no sun             | There is one sky. Which lights a place needs is known to its designer only                     | Report a second sun: it is no mistake, and the light was gone. Take the first sun that is found: the order would decide. Leave the light out: the engine would decide what is lit |

Two other ways to use a model were considered. The import could have written
scripts and a start into the scene of the model. Then an import result would be
a level by a side door, and the next import would throw the work away. Or the
harbour could have placed each mesh of the ship by hand. That loses its
hierarchy, its cameras and its lights.

## Limits

- **An instance changes values, not structure.** It cannot take a mast away or
  hang it elsewhere. It can hide it. To add something, a scene puts an own node
  below the instance root.
- **All is held at once.** The result has every node of every occurrence, with
  its records. A harbour with a hundred ships is a hundred times the ship.
- **There is no limit to the depth.** A scene that contains another one twice,
  which contains another one twice, doubles at each level.

## Reference

Every property that can be changed has a number, `OverrideId`, that is never
used again for another one. In the scene schema, each property with a `wire`
entry must have one, and the code that applies it is generated.

`ComposeScene` composes a scene. `ComposeInstance` composes one instance, with
the changes of whoever asks. `ComposeNode` and `ComposeSlots` work out one node,
or the scripts of one occurrence, again. `CheckChange` says how one change would
fare.
