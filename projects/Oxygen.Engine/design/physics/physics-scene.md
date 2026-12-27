# Physics scene

- **Purpose:** What the person who makes a level decides about how its objects
  move and collide, and how those decisions reach the running simulation.
- **Status:** Partly built.
  [Part of what an author can state](#what-has-no-effect-yet) does nothing yet.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

A designer decides which objects of a scene fall, block, swing or flutter. Those
decisions are an asset of their own beside the scene. It says how the nodes of
the scene behave, and nothing about how they look. The asset fits one
arrangement of nodes and one physics engine. When either is different, it is
refused and never adapted.

How this asset is made from an author's files is
[cooking physics](../cooking/physics.md).

## Why

A designer finishes a courtyard. Twenty wooden crates are stacked by the wall. A
stone arch leads in, with an iron gate that should swing on its post. A flag
hangs from a mast.

So far it is a picture. The player walks through the crates, the gate hangs in
the air, and the flag is a board. Nothing in the picture says what should
happen. If the game guessed from it, the arch would be a solid block, because
the box around an arch also covers its opening. A crate and a stone look equally
heavy.

In scope: what can be said about the physics of a scene, how that is tied to the
scene, what is shared, and what happens when the pieces no longer fit.

Out of scope, and who owns it:

| Subject                                                | Owner                                                                            |
| ------------------------------------------------------ | -------------------------------------------------------------------------------- |
| How the author's files are cooked, and what is refused | [Cooking physics](../cooking/physics.md)                                         |
| What each setting means                                | [Physics authoring](physics-authoring.md)                                        |
| What a scene holds                                     | [Scene asset](../content/scene-asset.md)                                         |
| Who builds the bodies, and when                        | [Scene and simulation](scene-and-simulation.md#beginning-and-end)                |
| Who moves what while the game runs                     | [Scene and simulation](scene-and-simulation.md#who-moves-what)                   |
| How a load works and fails                             | [Asset loader](../content/asset-loader.md)                                       |
| How a name in a source file becomes a key              | [Reference resolution](../content/portable-references/reference-resolution.md)   |
| How cooked files are published together                | [Loose cooked content](../content/loose-cooked-content.md#published-generations) |
| Byte layouts                                           | [`PakFormat_physics.h`](../../src/Oxygen/Data/PakFormat_physics.h)               |

Three things are not goals. Physics is never derived from the bounds of what is
drawn. Data prepared for one physics engine is not made to work in another. And
this asset is not a way to change a running simulation from outside.

## What happens

| #   | Situation                                       | What the person does and sees                                                              |
| --- | ----------------------------------------------- | ------------------------------------------------------------------------------------------ |
| S1  | Twenty equal crates                             | Describes one shape and one material, and names them for each crate.                       |
| S2  | The player must pass through the arch           | Uses the triangles of the arch as its shape. The opening stays open.                       |
| S3  | The gate swings on its post                     | Joins gate and post with a hinge and gives it limits.                                      |
| S4  | The flag hangs from the mast                    | Names the flag's geometry and the points that stay fixed.                                  |
| S5  | The crate's shape is improved and cooked again  | Every scene with that crate has it at the next load.                                       |
| S6  | The artist changes the geometry of the arch     | The picture changes. The collision changes once its shape is cooked again.                 |
| S7  | The crate's shape is missing when the game runs | The physics does not load, and the log names the shape. The host decides whether to go on. |
| S8  | Scene and physics come from different days      | The physics is refused before anything is built. The error says that the nodes differ.     |
| S9  | A host has no physics                           | It runs the courtyard as a picture and never loads the physics.                            |
| S10 | Two physics assets claim the same scene         | The scene does not load. The error names the scene.                                        |
| S11 | A scene has no physics                          | It cooks and runs. Nothing falls, and nothing stops the player.                            |

## The idea

**The physics of a scene is a second description of the same nodes.**

- The scene says where the gate is and how it looks. The physics says that it
  swings. Neither repeats the other, and each can change alone.
- It has to say everything itself. Nothing is concluded from the picture.
- It means something only together with its scene. So the two are checked
  against each other wherever they meet.

```mermaid
flowchart LR
  scene["Courtyard<br/>scene"]
  phys["Courtyard<br/>physics"]
  shape["Crate shape"]
  material["Wood"]
  data[("Prepared<br/>data")]
  phys -->|nodes by position| scene
  phys -->|by key| shape
  phys -->|by key| material
  shape -->|by key| material
  phys -->|by key| data
```

## Terms

- **Physics scene**: the asset that holds the physics of one scene. The code and
  other documents also call it the _physics sidecar_.
- **Backend**: the physics engine, a library that simulates.
  [Jolt](../../src/Oxygen/Physics/Jolt) is the only one that is built.
- **Binding**: one entry of a physics scene. It says how one node behaves, or
  how two are joined.
- **Collision shape**: the form that the simulation uses for an object, as an
  asset.
- **Physics material**: how a surface slides and bounces, and how dense the
  object is, as an asset. It has nothing to do with the
  [material that is drawn](../content/material-asset.md).
- **Prepared data**: bytes that the backend wrote during the cook and reads back
  when the game runs. The code calls it a _physics resource_ or a _payload_. The
  engine never looks inside.
- **Node layout**: the ID and the parent of every node of a scene, in order.

## Design

### Parts

| Part                                                              | Module        | It decides                                     | It refuses to                          |
| ----------------------------------------------------------------- | ------------- | ---------------------------------------------- | -------------------------------------- |
| [Format](../../src/Oxygen/Data/PakFormat_physics.h)               | Data          | What cooked physics can say                    | Say how anything looks                 |
| [Physics scene reader](../../src/Oxygen/Data/PhysicsSceneAsset.h) | Data          | Whether bytes are valid, and fit a given scene | Read a shape or a material             |
| [Loader](../../src/Oxygen/Content/Loaders/PhysicsSceneLoader.h)   | Content       | What must be there with the physics            | Create a body                          |
| [Physics module](../../src/Oxygen/PhysicsModule/PhysicsModule.h)  | PhysicsModule | Which node a running body belongs to           | Show backend types outside the physics |

What they promise:

- **The reader** returns a physics scene whose every node reference is inside
  the scene it was cooked for, or an error that names the broken rule. Given a
  scene, it says whether it is that one.
- **The loader** hands out a physics scene when its shapes and materials are in
  memory and its prepared data has been found.
- **The physics module** creates everything that a physics scene describes, or
  nothing. It has read the prepared data before.

### What a designer can say

Each kind of binding is a statement about a node.

| Kind       | The statement                                                  |
| ---------- | -------------------------------------------------------------- |
| Rigid body | This node is solid. It stays, falls, or is moved by the game.  |
| Collider   | This node notices what enters it, and stops nothing.           |
| Character  | This node is walked around by the game.                        |
| Soft body  | This node bends like cloth, or is filled like a ball.          |
| Joint      | These two nodes hold each other, or this one is held in place. |
| Vehicle    | This node is a chassis, and these are its wheels.              |
| Aggregate  | The bodies below this node are one group.                      |

A node has at most one binding of each kind. Joints are the exception, since a
post can hold two gates. It also has at most one body, so a rigid body, a
collider, a character and a soft body exclude each other. With a second one, the
physics does not start. The cook does not refuse it yet
([#173](https://github.com/abdes/DroidNet/issues/173)).

A rigid body has one of three types. A _static_ body never moves, like the arch.
A _dynamic_ body belongs to the simulation, like a crate. A _kinematic_ body is
moved by the game and pushes what is in its way. A body is static unless its
author says otherwise.

A fast, small body can jump over a thin wall between two steps of the
simulation. Its author can ask for its path to be tested (`linear_cast`). This
costs more, so it is not the default.

### What is shared, and what belongs to one scene

The question is who decides a fact. The form of a crate and the feel of wood are
the same in every scene, so they are assets that anyone can name. That _this_
crate can fall, weighs 40 kg and stands on that node is a decision of the
courtyard.

| Fact                              | Decided by       |
| --------------------------------- | ---------------- |
| The form of a crate               | Collision shape  |
| How wood slides and bounces       | Physics material |
| Whether this crate falls          | Physics scene    |
| How heavy this crate is           | Physics scene    |
| Which others this crate can touch | Physics scene    |
| How the gate hangs on the post    | Physics scene    |
| Where the crate stands            | Scene            |

A shape names the material that it is usually made of. A binding names the one
that counts here, so a crate of the same form can be made of ice.

The mass can be left at zero. It then follows from the volume of the shape and
the density of the material: a crate of one cubic metre and 600 kg/m³ weighs 600
kg.

Two bodies touch only if both agree. Each body is in one numbered layer and has
a mask of the layers that it can touch. A body for which nothing is said is in
layer 0 and touches every layer.

### Shapes: numbers, or prepared data

| Described by numbers                                                                | Needs prepared data                      |
| ----------------------------------------------------------------------------------- | ---------------------------------------- |
| Sphere, capsule, box, cylinder, cone, plane, world boundary, compound of any others | Convex hull, triangle mesh, height field |

A box is three numbers, and any backend builds it at once. The surface of the
arch is thousands of triangles, so it is
[prepared in the cook](../cooking/physics.md#shapes) and only read back in the
game.

A hull or a mesh takes its triangles from a geometry. This does not break the
rule that nothing is guessed from the picture: the author chose this geometry
for this purpose, and often a simpler one than the one that is drawn. It is a
copy. A later change of the geometry reaches the shape when the shape is cooked
again (S6).

A hull closes every hollow, so the arch as a hull has no opening (S2). A
triangle mesh keeps it, but a mesh is only a surface and cannot be a dynamic
body. The same holds for a height field, a plane, a world boundary, and a
compound with one of these in it.

### Units, axes and defaults

Lengths are in metres, masses in kilograms, times in seconds and angles in
radians. The axes are those of the [engine](../../src/Oxygen/Core/Constants.h):
Z is up. Where a backend uses other axes, the difference is removed at the
border to that backend, and no author or asset sees it.

These meanings are easy to get wrong:

- A capsule, cylinder and cone stand along Z. `half_height` is half of the
  straight part. For a capsule the round ends come on top, so its full height is
  `2 × (half_height + radius)`. At zero it is a sphere.
- The frame of a joint has its main axis along X: a hinge turns around it, and a
  slider moves along it. Y is the direction from which an angle is counted.
- The frames of a joint are in world space, unless the author asks for the space
  of each body. That space starts at the body's centre of mass, not at its node.
- Zero often means "not stated": a mass of zero is computed, and a joint spring
  or motor force of zero keeps the default of the backend.

A soft body has no such defaults for how it bends. Its author states every
value, because no single choice suits both a flag and a ball.

### One backend

Shapes with prepared data, joints, vehicles and soft bodies are stored in the
[form of one backend](../cooking/physics.md#prepared-data-belongs-to-one-backend).
A physics scene records which one, and is refused by any other. Everything else
in it is in the engine's own terms.

### How physics names nodes

A binding names its node by its position in the scene. A position is small and
needs no search. It is also worthless as soon as the scene has other nodes: if a
lamp moves into the place of a crate, the lamp falls.

The physics scene therefore records the key of its scene, the number of nodes
and a hash of the node layout. The hash covers exactly what a position depends
on. A crate that is moved, a lamp made brighter, a new script or another sky
leaves the layout as it was, and the physics stays valid.

The cook and the publication
[keep the pair together](../cooking/physics.md#walk-through-the-courtyard-gets-another-lamp)
in one folder. They cannot see physics that lies in another one. So the two are
compared once more before the physics starts: the key, the number of nodes and
the layout. If they differ, no body is built (S8), and no crate ever receives
the physics of a lamp.

### When the physics cannot start

The physics is loaded [for the host](../content/asset-loader.md#dependencies),
after its scene and as a separate asset. The scene's own load only finds out
which physics belongs to it. So a missing shape stops the physics, not the scene
(S7). The physics is not handed out with one crate less: the player would fall
through, and nothing would say why. The host gets the reason in words that an
author can use: which node, which kind of binding, and the setting that is
wrong.

What follows is the host's decision. A courtyard without physics is a picture,
which is enough for a tool that shows scenes and useless for a game. The player
and the examples do not show a scene whose physics does not start. A scene that
never had physics is no fault, and runs as it is (S11).

### What has no effect yet

- The mass of a body, stated or computed: every body gets the weight that the
  backend gives its shape. With it, its centre of mass, inertia, speed limits,
  locked axes and starting state, and gravity below zero
  ([#160](https://github.com/abdes/DroidNet/issues/160),
  [#162](https://github.com/abdes/DroidNet/issues/162)).
- The material that a binding names. The one of its shape counts instead
  ([#162](https://github.com/abdes/DroidNet/issues/162)).
- Whether the bodies of an aggregate collide with each other
  ([#162](https://github.com/abdes/DroidNet/issues/162)).
- A material's combine modes and its density
  ([roadmap](../../ROADMAP.md#half-of-a-physics-material-is-ignored)).
- Whether a soft body collides with itself, and its scale
  ([roadmap](../../ROADMAP.md#two-fields-of-a-soft-body-do-nothing)).
- Several settings of a vehicle
  ([#136](https://github.com/abdes/DroidNet/issues/136)).

What the engine cannot do at all is
[refused by the cook](../cooking/physics.md#what-the-cook-refuses).

### How it grows

- **A new kind of behaviour** is a new kind of binding, with its own table.
  Physics scenes that do not use it do not get larger.
- **A new kind of shape** is described by numbers if a backend can build it from
  them, and has prepared data otherwise.
- **A new backend** adds its own settings and its own
  [prepared data](../cooking/physics.md#prepared-data-belongs-to-one-backend).
  What authors wrote in the engine's terms stays as it is.
- **A new setting** is refused by the cook until something obeys it.
- **The names and numbers** of all kinds are in
  [one catalog](../../src/Oxygen/Core/Meta/Physics), which the cook, the reader
  and the running game share.

Materials, shapes and physics scenes each have one version. A reader accepts
only its own. Content is cooked again from its sources, as
[scenes](../content/scene-asset.md#how-the-format-grows) are.

### Walk through: the courtyard comes alive

```mermaid
sequenceDiagram
  participant L as Asset loader
  participant H as Host
  participant P as Physics module
  L->>H: 1. scene
  H->>P: 2. its physics?
  P->>L: physics, by key
  L-->>P: physics, shapes,<br/>materials, data
  Note over P: 3. do the two fit?
  P-->>H: ready
  Note over H: 4. build the nodes
  H->>P: 5. start on these nodes
  Note over P: bodies, then<br/>what joins them
```

1. The game asks for the courtyard. The load also finds the physics that names
   it: twenty crates that name one shape, the arch, the gate, its post, a hinge
   and a flag.
2. The game asks the physics module to load that physics, in the same
   [view of the mounts](../content/asset-loader.md#mounts-and-views) as the
   scene. All prepared data is read here, so no body waits for a file later.
3. Key, number of nodes, layout and backend agree.
4. The nodes exist.
5. The module creates the bodies just before the scene is shown. A body starts
   where its node is, whatever its parents are. A later kind refers to an
   earlier one, so the order is fixed: rigid bodies, colliders, characters, soft
   bodies, joints, vehicles, groups. From here on,
   [scene and simulation](scene-and-simulation.md) applies.

## Decisions

**D1. Physics is an asset beside the scene.** Each can be cooked without the
other, and a host without physics loads nothing of it. _Rejected:_ tables in the
scene, the simplest way, with one file and no pair to check. Every scene would
then belong to one backend, and a change of friction would publish the whole
scene again.

**D2. Collision is stated, never derived from what is drawn.** _Rejected:_ use
the bounds of the drawn object when no shape is given. It works for crates and
closes every arch, and nobody decided it, so nobody looks for it.

**D3. Shapes and materials are shared assets.** One better shape reaches every
crate. _Rejected:_ describe the shape in each binding. Twenty crates would be
twenty boxes to keep equal.

**D4. Nodes by position, guarded by a hash of the layout.** _Rejected:_ a hash
of the whole scene. Every lamp made brighter would make the physics stale.
_Rejected:_ only the number of nodes. A lamp that takes the place of a crate
does not change it.

**D5. What does not fit is refused, not adapted.** _Rejected:_ apply the
bindings whose nodes still exist. The wrong objects would move, and the cause
would be hard to find.

## Limits

- **Own nodes only.** A physics scene names nodes that its scene defines. It has
  no way to name a node that an [instance](../content/scene-asset.md#terms)
  brings in, and the physics of an instanced scene is not built yet
  ([#165](https://github.com/abdes/DroidNet/issues/165)).
- **One physics for each scene** in what is mounted at a time.
- **Layers:** a mask has 32 places, so there are 32 layers. The cook accepts
  higher numbers, and the game refuses them
  ([#159](https://github.com/abdes/DroidNet/issues/159)).
- **Finding the physics** of a scene grows with the number of physics scenes
  that are mounted ([#145](https://github.com/abdes/DroidNet/issues/145)). It
  does not hold a frame.
