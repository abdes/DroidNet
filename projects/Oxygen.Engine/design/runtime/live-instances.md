# Live instances

- **Purpose:** How a scene is placed into one that is running, changed there,
  and taken away again.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

The harbour is running. Somebody puts another ship at the quay, opens its hatch,
closes it again, and takes the ship away. None of this stops the harbour or
loads it again. This works because each instance in a running scene remembers
what it was made of and who has changed what. So a change can be taken back, and
what appears then is what would have been there without it.

Which value counts is decided by the same [composition](scene-composition.md)
that puts a scene together at the start. How a whole scene starts is
[scene instantiation](scene-instantiation.md).

## Why

A tool shows a harbour while a designer works on it. The designer turns the
lantern of the left ship red, then green, then back to what it was. If each step
started the harbour again, the cranes would jump back, and the designer would
wait each time.

So the tool could change the node itself: it finds the lamp and sets the colour.
Red and green are easy. But "back to what it was"? The lamp does not know that
it was white, and it was not white: the harbour had made it yellow. The tool
would have to read the cooked scenes and find out who says what. Then there
would be two answers to the same question, one in the tool and one in the
engine, and one day they differ.

## What happens

| #   | Situation                                                                 | What happens                                                                                                  |
| --- | ------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------- |
| L1  | A ship is placed below a node at the quay                                 | It appears there when it is loaded, with its scripts. The node is now an instance root                        |
| L2  | Its lantern is made red                                                   | The lantern is red. The rest of the ship goes on as it was                                                    |
| L3  | The change is taken back                                                  | The lantern has the colour that the next one gives it: a scene further in, or the ship                        |
| L4  | The ship is changed, but the town around it speaks about the same lantern | Nothing to see. The town has the last word. The change is there when the town's is taken back                 |
| L5  | The change names a hatch that the ship does not have                      | Nothing changes, and the caller is told                                                                       |
| L6  | A crane on the ship is to lift a crate of the harbour                     | The caller names the live crate, and the script of the crane gets it                                          |
| L7  | The ship is taken away                                                    | Its nodes are gone, and its scripts have ended. The node at the quay stays, with what others have hung on it  |
| L8  | The node at the quay is destroyed while the ship is loaded                | The ship is not made, and the caller is told                                                                  |
| L9  | Two callers place a ship below the same node                              | The first one gets it. The other is told that the place is taken                                              |
| L10 | A ship is placed on a ship that is the same scene                         | It is refused, since this would never end                                                                     |
| L11 | A script copies the ship                                                  | The copy is an instance too, with all changes so far. It knows its own nodes, and not those of the first ship |

## The idea

**The root of an instance remembers what it is made of, and everything that was
said about it.**

- To change something is to add a sentence to this memory, and to take it back
  is to remove one. The value is then worked out again, from all that is left.
- The memory is on the node. It is there as long as the instance is, and no list
  elsewhere has to be kept in step.

```mermaid
flowchart LR
  set(["Set or<br/>take back"]) --> root["Memory of<br/>the root"]
  root --> compose["Compose<br/>one node"]
  outer["Memory of the<br/>roots above"] --> compose
  compose --> write["Write one<br/>component"]
  write --> node(["Live node"])
```

## Terms

_Instance root_, _change_, _path_, _level_ and _occurrence_ are explained in
[scene composition](scene-composition.md#terms), _host_ and _issue_ in
[scene instantiation](scene-instantiation.md#terms). This page adds:

- **Source**: the cooked scene that an instance was made from.
- **Address** of a change: the path to the node, and the property or the script
  parameter there. A root holds one change for each address.

## Design

### Parts

| Part                                                                        | Module             | It decides                                               | It refuses to                                  |
| --------------------------------------------------------------------------- | ------------------ | -------------------------------------------------------- | ---------------------------------------------- |
| [Instance component](../../src/Oxygen/Scene/SceneInstanceComponent.h)       | Scene              | What a root remembers                                    | Apply it                                       |
| [`GetInstance()` of a node](../../src/Oxygen/Scene/SceneNode.h)             | Scene              | Which live node a path leads to                          | Change anything                                |
| [Live operations](../../src/Oxygen/SceneInstantiation/SceneInstantiation.h) | SceneInstantiation | Whether a change is good, and which component is written | Have rules of its own about whose value counts |
| [Composition](scene-composition.md)                                         | Data               | The value                                                | Know that a node is alive                      |

What the four operations promise:

- **Place** (`InstantiateUnder`) makes the instance, or leaves the scene as it
  was. It waits for files, and what it was told must still be true afterwards:
  the root is alive, and is not an instance already (L8, L9). The result is the
  same as if the scene had contained the instance from the start.
- **Set** (`SetChange`) either takes the change and writes the component that
  the property belongs to, or changes nothing and says why (L5). It is done when
  it returns. A change that has its target, and cannot be applied yet, is kept
  and reported.
- **Take back** (`ClearChange`) removes the change with this address, and writes
  the component again.
- **Remove** (`Detach`) destroys the first nodes of the source, with everything
  below them. What others have put directly below the root stays, and so does a
  lantern that somebody has hung elsewhere since.

All four run on the main thread, as everything that touches the scene.

### What the root remembers

- **The source**, which stays in memory. The value below all changes is read
  from it when one is taken back.
- **Who asked for the instance**: another scene, or a host.
- **The changes**, each with who made it.
- **Its nodes**, by the ID that the source gives them. A ship on a ship has a
  root of its own, so each root knows one level only. A path is followed from
  root to root.

The ID counts, and not where the node hangs. If a script moves the lantern to
the quay, it is still the lantern of this ship.

### Two kinds of values

A change that a scene makes can point into the tables of this scene: its crate
is node 7, its levels of detail are row 2. A host has no tables. So it gives the
live crate itself (L6), and the levels of detail as they are, and the root keeps
both for it. Beside each change stands whose it is, so that a 7 is never looked
up in the wrong place.

A host gives its values in the units of the
[scene schema](../../src/Oxygen/Data/Schema/SceneComponents.yaml), such as
degrees, and they are checked against its ranges. So a host needs to know
nothing about how a value is stored. A material that a change names must be
loaded already, because setting a change does not wait.

### One component is written

A change concerns one property, and it is applied to one component, as a whole:
the light, the camera, the place of the node, its visibility, or what it shows.
The component gets all its values from the composition. The others are not
touched.

This has a price. If a script has made the lantern brighter, and then a tool
makes it red, the brightness is again that of the scenes. The engine cannot know
which of the two the tool meant to keep, and the sentence "the light of this
lantern is what the scenes say" can at least be relied on.

What was written stays until something else writes it. A change is part of the
running scene, and ends with it. To keep it, a tool also writes it into the
[description](../cooking/scenes.md) of the scene.

### When values depend on each other

The tool widens both cones of a lamp: first the inner one, and then the outer.
After the first step, the inner cone is wider than the outer one, and the two do
[not fit together](scene-composition.md#what-does-not-fit). The lamp stays as it
was, the caller is told, and the root keeps the change. With the second step,
both are good, and the lamp gets both. So the order does not matter, and the
tool need not know that it could.

### Walk through: red, and back

The town contains the harbour, and the harbour has made the lantern of its left
ship yellow.

```mermaid
sequenceDiagram
  participant tool as Tool
  participant live as Live operations
  participant lamp as Lantern
  tool->>live: 1. Red
  Note over live: 2. Is there a light?
  Note over live: 3. Root keeps: red
  Note over live: 4. Compose: red
  live->>lamp: 5. The light
  tool->>live: 6. Take it back
  Note over live: 7. Compose: white
  live->>lamp: 8. The light
```

1. The tool sets the colour at the root of the left ship. At this root, the
   harbour's yellow is stored too, under the same address.
2. The path leads to a node that has a light, and red is a colour.
3. The change is kept. There is one for each address, so it takes the place of
   yellow.
4. The value is worked out from all roots above the lantern: that of the ship,
   and that of the harbour in the town. The town says nothing about it.
5. The light is written, and nothing else.
6. The tool takes the change back.
7. Now nobody speaks about the colour except the ship itself.
8. The lantern is white.

A tool that wants yellow again must set yellow. It has replaced what the harbour
said, because it spoke in the harbour's place. A tool that wants to speak over
the harbour speaks further out: at the root of the harbour in the town, with a
path that goes through the ship. Taking this back brings the yellow.

**When it fails (L5).** The tool names a hatch, and the artist has removed it
since. In step 2, the path leads nowhere. Nothing is kept and nothing is
written. The tool gets an issue with the path, and can tell its user.

### What is not so yet

The code departs from this design in these places:

- **To hide a node also puts it back.** Place and visibility are written
  together. A ship that a script has moved returns to its first place when a
  tool hides it ([#250](https://github.com/abdes/DroidNet/issues/250)).
- **The place is looked at before the load only** (L8, L9). If the root is
  destroyed meanwhile, the ship is there all the same, at the origin of the
  world. If two callers are quick, there are two ships below one root, and only
  one of them can be taken away
  ([#251](https://github.com/abdes/DroidNet/issues/251)).
- **A near plane behind the far plane is written.** For a lamp, the node itself
  refuses values that do not fit together. For a camera, nobody does
  ([#249](https://github.com/abdes/DroidNet/issues/249)).

## Decisions

| #   | Decision                                      | Why                                                                                  | Rejected                                                                                            |
| --- | --------------------------------------------- | ------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------------------------- |
| D1  | The memory is a component of the root         | Only roots have it, and it ends with the instance                                    | A list beside the scene. It would have to follow each node that is destroyed                        |
| D2  | The value is composed again after each change | One rule says whose word counts, at the start and later                              | Remember the old value and write it back. It is wrong as soon as two scenes speak about one lantern |
| D3  | The source stays in memory                    | A change can be taken back at once                                                   | Load it again. The caller would wait, and could get another version of the ship                     |
| D4  | A whole component is written                  | One path makes a component, at the start and later, and checks its values together   | Write one value. Each property would need its own code, and pairs could not be checked              |
| D5  | Setting and taking back do not wait           | A caller can do both in one step, and nothing comes between                          | Load a material when it is named. A quick second change could overtake the first one                |
| D6  | The operations are not methods of the node    | They need the loader, the composition and the scripts, which the scene does not know | Methods. The scene would depend on everything                                                       |

## Limits

- **An instance follows its own copy of the source.** If the ship is cooked
  again while the harbour runs, the ship at the quay stays the old one. A host
  removes it and places it again.
- **The sky and its sun, the start and the keys** of a scene that is placed do
  not count, as for every
  [instance](scene-composition.md#what-an-instance-does-not-bring).
- **Nodes and levels of detail that a host gave** are kept until the instance
  ends, also when the change is gone.

## Reference

`node.GetInstance()` tells whether a node is a root, its source and its changes,
and finds the live node at a path. The codes of the issues are in
[scene instantiation](scene-instantiation.md#what-is-applied-and-what-is-not).
Two exist for these operations only:

| Code                          | Means                                                                 |
| ----------------------------- | --------------------------------------------------------------------- |
| `scene.instance.root_invalid` | The node is not alive, not of this scene, or an instance root already |
| `scene.instance.not_root`     | A change was given to a node that is no instance root                 |
