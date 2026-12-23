# Physics backends

- **Purpose:** What the engine asks of the library that simulates, and what it
  never lets that library decide.
- **Status:** Partly built. Jolt is the only backend, and PhysX is
  [put off](https://github.com/abdes/DroidNet/issues/133). An articulation is a
  list of links that [nothing holds together yet](#several-bodies-as-one).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

The engine does not simulate by itself. A library does, and today it is Jolt.
Everything that knows this library is in one folder. The rest of the engine
speaks of bodies, shapes and joints in its own units and axes, and holds them by
handles that are safe to keep and safe to lose. The model behind it is the one
of Jolt: what an engine of this kind usually offers, without inventing a common
denominator for libraries that nobody uses here.

## Why

The courtyard has crates, a gate and a flag. The code that makes the gate swing
asks for a hinge between two bodies. It does not want to know that Jolt counts
height along Y, locks its bodies while it computes, or moves them in memory.

Later a crate is smashed. A script that wanted to push it still remembers it. If
it remembered a place in the memory of the library, the push would hit whatever
lies there now, and the game would fail somewhere else, minutes later.

In scope: where the border to the library runs, how things are named across it,
what a backend must promise, and how another one would be added. Out of scope,
and who owns it:

- Who moves an object, and when a step happens:
  [scene and simulation](scene-and-simulation.md).
- Contact events and questions: [contact and queries](contact-and-queries.md).
- What a backend prepares while content is cooked:
  [cooking physics](../cooking/physics.md#prepared-data-belongs-to-one-backend).

## What happens

| #   | Situation                                      | What the caller gets                                                 |
| --- | ---------------------------------------------- | -------------------------------------------------------------------- |
| S1  | A script pushes a crate that is gone           | An error that says that there is no such body. Nothing else moves.   |
| S2  | Twenty crates use one shape, and it is removed | It is refused as long as one of them uses it.                        |
| S3  | A second shape is added to a body              | The body has it before the next step.                                |
| S4  | A value is not a number                        | The call is refused, and nothing has changed.                        |
| S5  | The game is built without a backend            | A host without physics runs. One that asks for physics cannot start. |
| S6  | Content was cooked for another backend         | It is refused before anything is built.                              |
| S7  | Somebody adds another library                  | One new folder, and new cooked data. No game code changes.           |

## The idea

**The border is drawn around the library, and only handles, numbers and errors
cross it.**

```mermaid
flowchart LR
  game([Game code]) --> module["Physics<br/>module"]
  module -->|handles, numbers| api["Physics<br/>interfaces"]
  api --> jolt["Jolt<br/>folder"]
  jolt --> lib["Jolt<br/>library"]
  module -->|nodes| scene["Scene"]
```

- To the right of the interfaces, nobody knows that there is a scene.
- To the left of them, nobody knows that there is Jolt.

## Terms

- **Backend**: the library that simulates, and the code that adapts it.
- **World**: one closed simulation, with its bodies and its gravity.
- **Handle**: a number that names one thing in a world, with a type of its own
  for each kind of thing.
- **Domain**: one group of functions, such as bodies, joints or queries.
- **Aggregate**: several bodies that are created and removed as one thing: a
  vehicle, an articulation, a soft body or a plain group.

## Design

### Parts

| Part                                                               | Module        | It decides                           | It refuses to                  |
| ------------------------------------------------------------------ | ------------- | ------------------------------------ | ------------------------------ |
| [Physics system](../../src/Oxygen/Physics/System/IPhysicsSystem.h) | Physics       | Which domains there are              | Do the work of a domain        |
| [Domains](../../src/Oxygen/Physics/System)                         | Physics       | What can be asked of a backend       | Name a node, or a type of Jolt |
| [Handles](../../src/Oxygen/Physics/Handles.h)                      | Physics       | How a thing is named                 | Say where it is in memory      |
| [Jolt folder](../../src/Oxygen/Physics/Jolt)                       | Physics       | How Jolt does what a domain promises | Show its types to anybody      |
| [Physics module](../../src/Oxygen/PhysicsModule/PhysicsModule.h)   | PhysicsModule | Which node belongs to which handle   | Compute a movement             |

What they promise:

- **A domain** does all that a call says, or returns an error of its own type
  and changes nothing (S4). _Not built:_ only the creation of a thing refuses a
  value that is not a number.
- **A handle** names one thing, or nothing. It never names another thing than
  the one it was given for.
- **The Jolt folder** gives the engine its own units and axes. Jolt builds a
  capsule along Y and the engine along Z, so the shape is turned before anything
  else is done to it.

### The border

These rules keep it where it is:

1. A domain takes and returns handles, numbers, shapes and errors. A node or any
   other type of the scene never appears in it.
2. A type or a pointer of the library never leaves its folder.
3. Which node belongs to which body is known by the physics module alone.
4. Something new gets a domain of its own, reached through the physics system. A
   domain does not grow until it does the work of two.
5. A place that is given to a domain is a place in the world. A domain knows no
   parents.

### Handles

A handle is valid from the creation of its thing until the thing is removed. It
is never saved, and never kept for the next scene. The physics module removes
everything of a scene when another one comes, and its handles end with it.

A thing can go earlier, for example with its node. Whoever kept the handle gets
an error from the next call (S1). For bodies this needs some care, because their
places are used again: a body handle holds the place and a counter that changes
with each use. The counter comes round after 256 uses of the same place, so a
handle that is long dead could match again. Other handles are counted up and
never used twice.

A joint goes with either of its bodies, and its handle with it.

The handles of the four kinds of aggregate come from separate ranges, so a
vehicle is never taken for a flag. An aggregate keeps its handle when the
backend has to build it anew, as a soft body with other settings.

### Shapes in the running game

Most bodies get their shape from [cooked content](physics-scene.md) and never
name it. Code and scripts can also make a shape, and get a handle. They can
attach it to any number of bodies, each time at a place of its own.

A shape does not change once it exists. Whoever needs another one makes it and
exchanges the two. That is how Jolt works, and it is what makes sharing safe:
nobody can make twenty crates larger by changing one. A shape that is in use
cannot be removed (S2).

A body can have several shapes. They move as one, and the body is in one layer
and is a sensor or not as a whole. The settings for this on a shape are
[not used](physics-authoring.md#which-setting-wins) by Jolt.

### Changes that wait

Some changes are expensive, such as another shape for a body, which is built
anew from all of its shapes. A domain notes them, and does them all when it is
told to. The physics module tells it once in a frame, after game code and before
the next step (S3). Ten changes to one body cost as much as one. _Not built_
([#273](https://github.com/abdes/DroidNet/issues/273)) for changes that are made
while the scene changes: the module has told the domains before, in gameplay,
and does so again only after the steps of the next frame. While the game is
paused it does not tell them at all.

Creating and removing a body does not wait. Neither does a push, a speed or the
gas pedal of a cart: these are commands and not changes of the structure.

### Several bodies as one

A crate is one node and one body. Three things are more than that:

| Thing        | Its bodies                          | Its nodes                            |
| ------------ | ----------------------------------- | ------------------------------------ |
| Vehicle      | A chassis, and one for each wheel   | The one of the chassis stands for it |
| Articulation | A root, and links that hang from it | One for each body                    |
| Soft body    | One, made of many points            | One, at the centre of the body       |
| Plain group  | Any number                          | One above the nodes of its bodies    |

An aggregate knows its members, and a body can be asked for through it. Removing
the aggregate removes what belongs to it alone. The bodies of a group or a
vehicle have nodes of their own and stay.

An **articulation**, such as a ragdoll, is a set of bodies held by joints. That
is also how Jolt makes a ragdoll. _Not built:_ the
[backend](../../src/Oxygen/Physics/Jolt/JoltArticulations.cpp) keeps the list of
the links, and makes no joints for them. Until it does, whoever makes the bodies
adds the joints.

### What a backend must provide

- All domains. A domain that cannot do something says so with an error, and
  never does something else instead.
- Bodies that are static, dynamic or kinematic, and fall asleep.
- One layer with a mask for each body, and sensors.
- All [forms](physics-authoring.md#its-form) that an author can choose, for
  collision and for every kind of question.
- Steps of a fixed length. It may use as many threads as it likes, but no call
  into the game comes from one of them.
- Events in the order in which they happened, collected until they are fetched.
- Data that is prepared during the cook, and read back without being computed
  again.

The backend is chosen when the engine is built, with `OXYGEN_PHYSICS_BACKEND`.
The value `none` builds the interfaces without a simulation (S5).

To add one, its folder implements the domains, the cook learns to prepare its
data, and content is cooked again. The
[tests of the domains](../../src/Oxygen/Physics/test/Physics_test.cpp) say what
every backend owes. What only one library can tune is kept apart, in the
[`backend` settings](physics-authoring.md#settings-of-one-backend) of an author.

### Walk through: a push that comes too late

```mermaid
sequenceDiagram
  participant A as Script A
  participant M as Physics module
  participant J as Jolt folder
  participant B as Script B
  A->>M: 1. remove the<br/>crate's node
  M->>J: 2. remove body 7,<br/>use 3
  Note over J: 3. place 7 gets<br/>a new barrel, use 4
  B->>J: 4. push body 7, use 3
  J-->>B: 5. no such body
```

1. The crate is smashed, and script A removes its node.
2. The module knows the body of the node and removes it. The joints of the body
   go too.
3. A barrel is made. It gets the same place in the library, with the next number
   of the counter.
4. Script B still has the handle of the crate and pushes it.
5. The counter differs, so the call fails, and the barrel stays where it is
   (S1).

With a pointer, the barrel would have jumped.

## Decisions

**D1. Handles, not pointers.** _Rejected:_ pointers of the library, the simplest
way. Nobody can see that a pointer is dead, and every caller would depend on one
library.

**D2. The model is that of Jolt.** Layers and sensors belong to a body, shapes
are shared and do not change, and a joint is measured from the centre of mass.
_Rejected:_ a model of our own that fits every library. Each call would be
translated twice, for libraries that the engine does not have.

**D3. One domain for each kind of thing.** _Rejected:_ one large interface.
Every change would touch every backend and every test double.

**D4. The backend is chosen at build time.** _Rejected:_ choose it when the game
starts. Cooked content fits one backend only, so there is nothing to choose for
the player.

**D5. The scene stays on the other side.** _Rejected:_ let a body know its node.
The simulation could then not be tested or used without a scene.

**D6. Structural changes wait.** _Rejected:_ do each at once. A shape made of
ten parts would be built ten times.

## Limits

- **One caller at a time.** The domains are not made for several threads. All
  calls come from the phases of the frame, between two steps.
- **How much fits** into a world is fixed: see
  [contact and queries](contact-and-queries.md#limits).
- **One world** exists today, for the scene in play.
- **Gravity** points down along Z, and is set for a world as a whole.
