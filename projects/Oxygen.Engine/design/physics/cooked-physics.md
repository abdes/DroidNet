# Cooked physics

- **Purpose:** What the person who makes a level decides about how its objects
  move and collide, and how those decisions reach the running simulation.
- **Status:** Partly built. The examples, not the physics module, create the
  bodies ([beginning and end](scene-and-simulation.md#beginning-and-end)), and
  [part of what an author can state](#what-has-no-effect-yet) does nothing yet.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

A designer decides which objects of a scene fall, block, swing or flutter. Those
decisions are an asset of their own beside the scene. It says how the nodes of
the scene behave, and nothing about how they look. The cook checks it and
prepares the slow parts for one physics engine, so the running game only builds
what it is given. The asset fits one arrangement of nodes and one physics
engine. When either is different, it is refused and never adapted.

## Why

A designer finishes a courtyard. Twenty wooden crates are stacked by the wall. A
stone arch leads in, with an iron gate that should swing on its post. A flag
hangs from a mast.

So far it is a picture. The player walks through the crates, the gate hangs in
the air, and the flag is a board. Nothing in the picture says what should
happen. If the game guessed from it, the arch would be a solid block, because
the box around an arch also covers its opening. A crate and a stone look equally
heavy.

The guess would also come at the worst moment. Working out the surface of the
arch takes time, and the player is waiting. If the flag turns out to be made of
two loose pieces, the person who could mend it went home long ago.

In scope: what can be said about the physics of a scene, how that is tied to the
scene, what is shared, what the cook prepares and refuses, and what happens when
the pieces no longer fit.

Out of scope, and who owns it:

| Subject                                   | Owner                                                                            |
| ----------------------------------------- | -------------------------------------------------------------------------------- |
| What a scene holds                        | [Scene asset](../content/scene-asset.md)                                         |
| Who builds the bodies, and when           | [Scene and simulation](scene-and-simulation.md#beginning-and-end)                |
| Who moves what while the game runs        | [Scene and simulation](scene-and-simulation.md#who-moves-what)                   |
| How a load works and fails                | [Asset loader](../content/asset-loader.md)                                       |
| How a name in a source file becomes a key | [Reference resolution](../content/portable-references/reference-resolution.md)   |
| How cooked files are published together   | [Loose cooked content](../content/loose-cooked-content.md#published-generations) |
| Byte layouts                              | [`PakFormat_physics.h`](../../src/Oxygen/Data/PakFormat_physics.h)               |

Three things are not goals. Physics is never derived from the bounds of what is
drawn. Data prepared for one physics engine is not made to work in another. And
this asset is not a way to change a running simulation from outside.

## What happens

| #   | Situation                                        | What the person does and sees                                                              |
| --- | ------------------------------------------------ | ------------------------------------------------------------------------------------------ |
| S1  | Twenty equal crates                              | Describes one shape and one material, and names them for each crate.                       |
| S2  | The player must pass through the arch            | Uses the triangles of the arch as its shape. The opening stays open.                       |
| S3  | The gate swings on its post                      | Joins gate and post with a hinge and gives it limits.                                      |
| S4  | The flag hangs from the mast                     | Names the flag's geometry and the points that stay fixed.                                  |
| S5  | A lamp is made brighter, or a crate is moved     | Cooks the scene. The physics is not cooked again.                                          |
| S6  | A node is added to the scene                     | Cooks the scene. Its physics is cooked again with it. Both are published, or neither.      |
| S7  | The same, but the physics has no file of its own | The cook refuses until both are cooked together. The old pair is still there.              |
| S8  | The crate's shape is improved and cooked again   | Every scene with that crate has it at the next load.                                       |
| S9  | The artist changes the geometry of the arch      | The picture changes. The collision changes once its shape is cooked again.                 |
| S10 | The flag is made of two loose pieces             | The cook refuses, and gives the place and the reason. The old physics is still there.      |
| S11 | The gate should break under a heavy blow         | The cook refuses, and says that the engine cannot do this yet.                             |
| S12 | The crate's shape is missing when the game runs  | The physics does not load, and the log names the shape. The host decides whether to go on. |
| S13 | Scene and physics come from different days       | The physics is refused before anything is built. The error says that the nodes differ.     |
| S14 | A host has no physics                            | It runs the courtyard as a picture and never loads the physics.                            |
| S15 | The physics is asked for another physics engine  | The cook refuses an engine that it cannot cook for.                                        |
| S16 | Two physics assets claim the same scene          | The scene does not load. The error names the scene.                                        |
| S17 | A scene has no physics                           | It cooks and runs. Nothing falls, and nothing stops the player.                            |

A message of the cook carries a code. When the fault is in one entry of the
source file, it also gives the place in the file.

## The idea

**The physics of a scene is a second description of the same nodes, finished by
the cook for one physics engine.**

_A second description of the same nodes:_

- The scene says where the gate is and how it looks. The physics says that it
  swings. Neither repeats the other, and each can change alone.
- It has to say everything itself. Nothing is concluded from the picture.
- It means something only together with its scene. So the two are checked
  against each other wherever they meet.

_Finished by the cook:_

- What takes time, or can fail, is done while the author is there.
- What comes out belongs to one physics engine. Another one needs another cook.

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

| Part                                                                                             | Module        | It decides                                       | It refuses to                              |
| ------------------------------------------------------------------------------------------------ | ------------- | ------------------------------------------------ | ------------------------------------------ |
| [Format](../../src/Oxygen/Data/PakFormat_physics.h)                                              | Data          | What cooked physics can say                      | Say how anything looks                     |
| [Material reader](../../src/Oxygen/Cooker/Import/Internal/PhysicsMaterialSource.h)               | Cooker        | Whether a physics material is valid              | Correct a value                            |
| [Shape cook](../../src/Oxygen/Cooker/Import/Internal/Jobs/CollisionShapeDescriptorImportJob.h)   | Cooker        | What a described shape is for the backend        | Know who uses the shape                    |
| [Physics cook](../../src/Oxygen/Cooker/Import/Internal/Pipelines/PhysicsSidecarImportPipeline.h) | Cooker        | Whether the bindings fit their scene             | Cook the scene, a shape or a material      |
| [Scene cook](../../src/Oxygen/Cooker/Import/Internal/ScenePhysicsFollowers.h)                    | Cooker        | Which physics must be cooked again with a scene  | Leave a changed scene with its old physics |
| [Publication](../../src/Oxygen/Cooker/Import/Internal/LooseCookedWriter.h)                       | Cooker        | Whether a scene and its physics may be published | Publish a pair that does not fit           |
| [Physics scene reader](../../src/Oxygen/Data/PhysicsSceneAsset.h)                                | Data          | Whether bytes are valid, and fit a given scene   | Read a shape or a material                 |
| [Loader](../../src/Oxygen/Content/Loaders/PhysicsSceneLoader.h)                                  | Content       | What must be there with the physics              | Create a body                              |
| [Physics module](../../src/Oxygen/PhysicsModule/PhysicsModule.h)                                 | PhysicsModule | Which node a running body belongs to             | Show backend types outside the physics     |

What they promise:

- **The cook** publishes a physics scene only when all of its bindings are good.
  On an error, what was cooked before stays, and no part of the new one appears.
- **Publication** never leaves a scene in a cooked folder beside physics for
  other nodes. It cannot see a scene that lies in another folder.
- **The reader** returns a physics scene whose every node reference is inside
  the scene it was cooked for, or an error that names the broken rule. Given a
  scene, it says whether it is that one.
- **The loader** hands out a physics scene when its shapes and materials are in
  memory and its prepared data has been found. That data is read later, when the
  host builds the bodies.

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
collider, a character and a soft body exclude each other. The cook does not
refuse the second one yet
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
arch is thousands of triangles that must be sorted into a structure for quick
searches. The backend does this during the cook and saves the result. In the
running game it only reads it back.

A compound is a list of other shapes, each with its place. Only those of its
parts that need prepared data have it.

A hull or a mesh names a cooked geometry, and takes the triangles of its first
level of detail. This does not break the rule that nothing is guessed from the
picture: the author chose this geometry for this purpose, and often a simpler
one than the one that is drawn. It is a copy, made when the shape is cooked. A
later change of the geometry does not reach the shape until the shape is cooked
again (S9).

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

### Prepared data belongs to one backend

Shapes with prepared data, joints, vehicles and soft bodies are stored as the
backend writes them. Each piece of data says which backend and which kind it is,
and is never handed to another. The rest of a physics scene is in the engine's
own terms, except for a few settings that exist in one backend only. They are
kept apart in each binding, and the physics scene records once which backend
they are for.

So a physics scene is cooked for one backend. To support a second one, the same
sources are cooked a second time into another package. One package for both
would carry data that no player uses, and a scene must have only one physics
(S16).

Prepared data is named by its content. Two scenes with the same hinge use one
copy. A shape can never be paired with data that was made for an older version
of it, because other data has another name.

### How physics names nodes

A binding names its node by its position in the scene. A position is small and
needs no search. It is also worthless as soon as the scene has other nodes: if a
lamp moves into the place of a crate, the lamp falls.

The physics scene therefore records the key of its scene, the number of nodes
and a hash of the node layout. The hash covers exactly what a position depends
on. A crate that is moved, a lamp made brighter, a new script or another sky
leaves the layout as it was, and the physics stays valid (S5).

The pair is checked when the scene is cooked, when the result is published, and
again before the physics starts. It needs all three, because a pair can come
apart in three ways. The
[last walk through](#walk-through-the-courtyard-gets-another-lamp) shows each.

A package is never built with a physics scene that lacks its scene, and a patch
that replaces one of the two carries both.

One thing no check can see. The author's file names nodes by position too. If a
lamp is inserted before the crates, the physics is cooked again and fits the new
layout, but the numbers in the file still count the old one. Whoever writes the
scene must write its physics along with it
([#158](https://github.com/abdes/DroidNet/issues/158)).

### Soft bodies

The author names a geometry, and the cook turns its surface into points that are
held together. A geometry made for drawing is not a good body as it is, so the
cook cleans it and checks the rest.

**Points at the same place become one.** A drawn mesh repeats a point wherever
its texture has a seam or an edge is sharp. As separate points they would drift
apart, and the flag would tear along every seam. Triangles without an area, and
points that no triangle uses, are left out.

**The surface must be one sound piece:**

- An edge belongs to at most two triangles, and the two face the same side.
  Otherwise nobody can say which side is out.
- All triangles are connected. Two loose pieces are two bodies, and it is not
  known which of them the author meant (S10).
- If the body is filled with pressure, it is closed and faces outward. Pressure
  needs a volume to push against.

**Pins name points of the author's mesh**, not of the reduced one. They stay
right, however many points were joined. A pin on a point that no triangle uses
is refused, since it would hold nothing. If the artist exports the flag again
with its points in another order, the pins must be chosen again.

### What the cook refuses

The cook refuses what it can know to be wrong, so that the running game does not
have to look for it:

- a name that leads to nothing, or to an asset of another kind;
- a node that the scene does not have;
- a second binding of the same kind, or a second body, on a node;
- a value out of its range, or too large for the cooked form;
- a value that the chosen kind does not use, such as a radius for a box, or a
  limit on an axis around which a hinge does not turn;
- a soft-body surface or a pin that breaks the rules above;
- settings for another backend than the one that is cooked for;
- a feature that the engine does not have (S11).

The last one matters most to the author. A setting that is accepted and does
nothing is found much later, by someone who watches a gate that never breaks.

The cook does not replace a wrong value with a good one. Physics files are
written for this engine, so the person who can correct them is there. The reader
checks the rules of the format again, because it cannot know who wrote the
bytes.

### When the physics cannot start

The physics is loaded [by the host](../content/asset-loader.md#dependencies),
after its scene and as a separate asset. The scene's own load only finds out
which physics belongs to it. So a missing shape stops the physics, not the scene
(S12). The physics is not handed out with one crate less: the player would fall
through, and nothing would say why.

What follows is the host's decision. A courtyard without physics is a picture,
which is enough for a tool that shows scenes and useless for a game. The
examples do not start a scene whose physics does not load. A scene that never
had physics is no fault, and runs as it is (S17).

### What has no effect yet

- The mass of a body, stated or computed: every body gets the weight that the
  backend gives its shape. With it, its centre of mass, inertia, speed limits,
  locked axes and starting state, and gravity below zero
  ([#160](https://github.com/abdes/DroidNet/issues/160),
  [#162](https://github.com/abdes/DroidNet/issues/162)).
- The material that a binding names. The one of its shape counts instead
  ([#162](https://github.com/abdes/DroidNet/issues/162)).
- A character's mass, slope, strength, step height, layer and mask
  ([#161](https://github.com/abdes/DroidNet/issues/161)).
- Whether the bodies of an aggregate collide with each other
  ([#162](https://github.com/abdes/DroidNet/issues/162)).
- A material's combine modes and its density
  ([roadmap](../../ROADMAP.md#half-of-a-physics-material-is-ignored)).
- Whether a soft body collides with itself, and its scale
  ([roadmap](../../ROADMAP.md#two-fields-of-a-soft-body-do-nothing)).
- Several settings of a vehicle
  ([#136](https://github.com/abdes/DroidNet/issues/136)).

Refused by the cook until they exist: joints that break
([#132](https://github.com/abdes/DroidNet/issues/132)), the starting state of a
motor ([#134](https://github.com/abdes/DroidNet/issues/134)), whether joined
bodies collide ([#135](https://github.com/abdes/DroidNet/issues/135)), skinned
soft bodies ([#137](https://github.com/abdes/DroidNet/issues/137)), and any
backend but Jolt ([#133](https://github.com/abdes/DroidNet/issues/133)).

### How it grows

- **A new kind of behaviour** is a new kind of binding, with its own table.
  Physics scenes that do not use it do not get larger.
- **A new kind of shape** is described by numbers if a backend can build it from
  them, and has prepared data otherwise.
- **A new backend** adds its own kinds of prepared data and its own settings.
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
  participant C as Cook
  participant L as Asset loader
  participant H as Host
  participant P as Physics module
  Note over C: 1. material, then<br/>shapes
  Note over C: 2. bindings against<br/>the scene
  C->>L: 3. cooked files
  L->>H: 4. scene, key of<br/>its physics
  H->>L: 5. physics, by key
  L-->>H: physics, shapes,<br/>materials
  Note over H: 6. do the two fit?
  Note over H: 7. build the nodes
  H->>P: 8. bodies, then<br/>what joins them
```

1. The crate's shape is a box of three numbers. The arch names its geometry, and
   Jolt turns the triangles into prepared data.
2. The physics cook reads the cooked courtyard. All nodes that the bindings name
   exist, and all names lead to shapes and materials. It prepares the hinge and
   the flag.
3. It publishes a physics scene with twenty crates that name one shape, the
   arch, the gate, its post, a hinge and a flag. It records the layout of the
   courtyard.
4. The game asks for the courtyard. The load also finds the physics that names
   it.
5. The game asks for that physics, in the same
   [view of the mounts](../content/asset-loader.md#mounts-and-views) as the
   scene.
6. Key, number of nodes and layout agree.
7. The nodes exist and their places in the world are known. A body starts where
   its node is, whatever its parents are.
8. All prepared data is read before the first body is created, so no body waits
   for a file. A later kind refers to an earlier one, so the order is fixed:
   rigid bodies, colliders, characters, soft bodies, joints, vehicles, groups.
   From here on, [scene and simulation](scene-and-simulation.md) applies.

### Walk through: the courtyard gets another lamp

The designer adds a lamp at the end of the scene. No crate has changed, but the
layout has.

```mermaid
flowchart TD
  lamp([Lamp added]) --> cook{"Physics in the<br/>same folder?"}
  cook -->|from a file| again["1. Cooked again,<br/>published together"]
  cook -->|without a file| stale["2. Refused,<br/>old pair stays"]
  cook -->|none here| other["Scene is<br/>published"]
  other --> start{"Physics of another<br/>folder fits?"}
  start -->|no| refuse["3. Refused before<br/>a body is built"]
```

1. **The usual case (S6).** The physics was cooked from a file in the project.
   The cook of the scene reads that file again and checks it against the new
   nodes. The designer has nothing to do. If the file no longer cooks, the scene
   is not published either, and the message is the one of the physics.
2. **Physics without a file (S7).** A tool handed the bindings over with its
   request, and nobody kept them. The cook says which physics is stale, and the
   folder keeps the pair that fits.
3. **Physics in another folder (S13).** The cook of this scene does not know
   about it, so both are published. When the game starts, the host compares the
   layouts and refuses the physics. Cooking it again repairs this.

In all three, no crate ever receives the physics of a lamp because one half of
the pair was old.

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

**D4. Slow work is done by the cook.** _Rejected:_ let the backend build hulls
and meshes from the geometry at load. No second format would be needed, but the
player would wait each time, and a bad mesh would fail in front of the player.

**D5. Prepared data is the backend's own.** _Rejected:_ a neutral form of our
own. It would have to be converted at load, which is the slow work that the cook
is there to remove.

**D6. Nodes by position, guarded by a hash of the layout.** _Rejected:_ a hash
of the whole scene. Every lamp made brighter would make the physics stale.
_Rejected:_ only the number of nodes. A lamp that takes the place of a crate
does not change it.

**D7. A scene that changes takes its physics along.** _Rejected:_ warn, and
leave the second cook to the author. Until then the folder would hold a scene
whose physics is refused.

**D8. What does not fit is refused, not adapted.** _Rejected:_ apply the
bindings whose nodes still exist. The wrong objects would move, and the cause
would be hard to find.

**D9. What the engine cannot do is refused by the cook.** _Rejected:_ accept it
and ignore it, so that files are ready for later. The author believes that the
gate can break.

**D10. Soft bodies join points, and pins name the author's points.** _Rejected:_
use the drawn mesh as it is. It tears at every seam. _Rejected:_ pins on the
joined points. The author cannot see their numbers.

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
- **A new version of a backend** can mean that prepared data must be cooked
  again. The engine cannot convert it, since it does not know what is inside.
