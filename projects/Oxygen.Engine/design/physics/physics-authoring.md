# Physics authoring

- **Purpose:** What an author can say about the physics of a scene, and what
  each thing they say means.
- **Status:** Partly built. Part of what can be said is
  [not obeyed yet](#not-obeyed-yet).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

An author describes how the objects of a scene behave: which of them fall, what
they are made of, and what holds them. The first thing to say is who moves an
object. That answer decides which other settings mean anything, and most of what
is left unsaid has a usual value. When two settings speak about the same fact,
the one closest to the object counts. The cook checks that a value is legal. It
cannot see that a legal value is the wrong one, so this page says what each
does.

## Why

The designer of the courtyard has a stack of wooden crates, a stone arch, an
iron gate and a flag. The crates should tumble when the player runs into them.
The gate should swing on its post, and stop before it hits the wall.

The names of the settings do not say how to get there. A crate can have a mass,
and its material has a density: which one counts? The gate needs a hinge at its
edge: measured from where? The flag has a compliance and a pressure: which of
them makes it look like cloth?

A wrong guess is hard to find. The scene cooks, and the gate jumps aside when
the game starts. The designer changes one number after another until it looks
right, and nobody can say later why it works.

In scope: the choices of an author, what each means, its unit and usual value,
and which setting wins. Out of scope, and who owns it:

- How these choices are kept, shared and tied to nodes:
  [physics scene](physics-scene.md).
- How the files are cooked, and what is refused:
  [cooking physics](../cooking/physics.md).
- Who moves an object, and when:
  [scene and simulation](scene-and-simulation.md).
- What the game learns when objects touch:
  [contact and queries](contact-and-queries.md).
- How a file names another:
  [reference resolution](../content/portable-references/reference-resolution.md).

## What happens

| #   | The author wants                      | What the author says, and sees                                       |
| --- | ------------------------------------- | -------------------------------------------------------------------- |
| S1  | Crates that tumble                    | A dynamic body with a box. The stack falls when it is hit.           |
| S2  | One crate of ice                      | Another material for that crate. It slides. The shape is the same.   |
| S3  | A crate that a player can push        | A mass of 40 kg. Without it, the crate weighs as much as solid wood. |
| S4  | A gate that swings, but not too far   | A dynamic body, and a hinge with two limits.                         |
| S5  | A gate that only a lever opens        | A kinematic body, moved by the game. The player cannot push it.      |
| S6  | A bell for the player under the arch  | A collider that lists the player's layer. Crates do not ring it.     |
| S7  | A flag that waves on its mast         | A soft body without pressure, and pins along the mast.               |
| S8  | A ball that stays round, and stops    | A closed soft body with pressure, and some damping.                  |
| S9  | A chain that does not push itself off | The links in one group, whose members ignore each other.             |
| S10 | A cart to drive                       | A vehicle: a dynamic chassis, and a body for each wheel.             |
| S11 | A gate, with its hinge measured wrong | It cooks. The gate jumps when the game starts. Nothing is reported.  |
| S12 | A hinge that also slides              | The cook refuses the value and names it: a hinge has no use for it.  |
| S13 | An arch and gate that can be moved    | Joint frames on the bodies. The hinge moves along with them.         |

## The idea

**Say first who moves the object: nobody, the simulation, or the game.**

- Nobody moves the arch. It needs a form and a surface. Its weight would change
  nothing.
- The simulation moves a crate. Now weight, damping and speed limits matter,
  since they say how it answers to a push.
- The game moves the gate with the lever. It follows the game exactly, so
  nothing that describes an answer to a push has a meaning.

Everything else is a detail of that answer, and most of it can be left out.

```mermaid
flowchart TD
  who{"Who moves it?"}
  who -->|nobody| still["Static body,<br/>collider"]
  who -->|the simulation| free["Dynamic body,<br/>soft body"]
  who -->|the game| led["Kinematic body,<br/>character"]
  still --> form["Say its form<br/>and surface"]
  led --> touch["Say also<br/>whom it touches"]
  free --> weight["Say also weight<br/>and damping"]
  weight --> hold["Join it, group it,<br/>give it wheels"]
```

## Terms

_Binding_, _collision shape_, _physics material_ and _backend_ are explained in
[physics scene](physics-scene.md#terms). This page adds:

- **Centre of mass**: the point about which a free body turns.
- **Inertia**: how much a body resists being turned, as mass is how much it
  resists being moved. It has one value for each axis.
- **Layer**: a number for a kind of object. A **mask** is a set of layers.
- **Frame**: a point and three axes on a body, where a joint takes hold.
- **Compliance**: how far something gives way under a force. It is the opposite
  of stiffness: zero does not give way at all.

## Design

### Parts

| File of the author                                                                                        | It says                          | It leaves to others  |
| --------------------------------------------------------------------------------------------------------- | -------------------------------- | -------------------- |
| [Physics material](../../src/Oxygen/Cooker/Import/Schemas/oxygen.physics-material-descriptor.schema.json) | How a surface slides and bounces | Who has this surface |
| [Collision shape](../../src/Oxygen/Cooker/Import/Schemas/oxygen.collision-shape-descriptor.schema.json)   | A form, and its usual material   | What the object does |
| [Physics of a scene](../../src/Oxygen/Cooker/Import/Schemas/oxygen.physics-sidecar.schema.json)           | What each object does            | Where the object is  |

Each file promises that what it says means the same wherever it is used. The
cook [refuses](../cooking/physics.md#what-the-cook-refuses) what is out of
range, or has no use in the chosen kind.

### Which setting wins

A shape says what an object of this form is usually like. The binding says what
this one is, and **what is said about this object counts.**

| Fact                  | What counts                                             |
| --------------------- | ------------------------------------------------------- |
| Material              | That of the binding                                     |
| Layer and mask        | Those of the binding; those of the shape have no effect |
| Mass, centre, inertia | The stated value; without one, it is computed           |
| Notices only          | Either is enough, the shape or the binding              |
| Place                 | Both: the shape is placed from the node                 |
| Size                  | That of the shape; the scale of the node is not applied |

The layers of a shape are kept for a backend that has them. Jolt gives one layer
to a whole body.

The last line surprises people. A shape has its real size. When the artist
scales the node of a crate, only the picture grows.

### Who moves it

| Choice         | Moved by                        | What it does to others              |
| -------------- | ------------------------------- | ----------------------------------- |
| Static body    | Nobody                          | Stops them                          |
| Dynamic body   | The simulation                  | Pushes them, and is pushed          |
| Kinematic body | The game                        | Pushes dynamic bodies, never yields |
| Character      | The game, where the way is free | Pushes with limited strength        |
| Soft body      | The simulation                  | Pushes them, and is bent            |
| Collider       | Nobody                          | Notices them, and lets them pass    |

- **Static** is the usual value: most of a scene stands still, and costs least.
- **Kinematic** is for lifts, doors and levers. It pushes a crate with any
  force, and nothing holds it back: it passes through the arch and through other
  kinematic bodies. The game must stop it.
- **A character** is stopped by walls, climbs steps and stays off steep slopes.
  A capsule suits it, since it has no edge that catches.
- **A collider** stands still and never stops anything. For something that
  notices and moves, use a kinematic body with `is_sensor`.

A node carries one of these at most, since each has its own idea of where the
node is. To give the gate a zone that notices, put the zone on another node.

### Its form

Choose the simplest form that a player cannot tell from the truth.
[Forms made of numbers](physics-scene.md#shapes-numbers-or-prepared-data) are
the cheapest to test, then hulls, then meshes.

| Form           | Use it for              | Know that                              |
| -------------- | ----------------------- | -------------------------------------- |
| Sphere         | Balls, small debris     | It never rests on a face               |
| Capsule        | Characters, bars        | It glides over edges                   |
| Box            | Crates, walls, floors   | Its corners catch                      |
| Cylinder, cone | Barrels, wheels, spikes | They stand along Z                     |
| Convex hull    | Rocks, tools            | It closes every hollow                 |
| Triangle mesh  | The arch, buildings     | It has no inside, and is never dynamic |
| Height field   | Terrain                 | It has no caves                        |
| Plane          | Wide flat ground        | Everything below it is solid           |
| World boundary | The end of the world    | It is given by two corners             |
| Compound       | A table, a hammer       | Its parts share one material           |

**Place.** A shape has a position, rotation and scale of its own, from the node.
They help when the node is not where the form should be. The gate's node is at
its hinge, so its box is moved by half its width. Round forms and hulls are
scaled equally on all axes: a stretched sphere would no longer be a sphere.

**A plane** has a normal that points out of the solid side, and a distance: it
lies where `normal · p + distance = 0`. Ground at a height of 2 m has the normal
`(0, 0, 1)` and the distance -2.

**A height field** is a square grid of samples, with its corner at the node and
each row along X. A sample without a height is a hole that things fall through.

### Its surface

- **Friction** holds an object that rests, and slows one that slides. A crate
  with 0.6 stays on a slope of up to 31 degrees, the angle whose tangent is 0.6.
  A material can state one value for resting (_static_) and one for sliding
  (_dynamic_). Jolt has a single friction, and gets the larger one. So give both
  the same value.
- **Restitution** is the share of speed that is left after a bounce. With 0.7, a
  ball comes back to half of its height, since height goes with the square of
  speed. Above 1, each bounce is higher than the last.
- **Density** is used for [weight](#its-weight) only.

A contact has two surfaces and needs one number. The **combine mode** says how
to get it: the average, the smaller, the larger, or the product. Choose the one
that lets the right surface decide. The courtyard uses `min`: wood of 0.6 on
stone of 0.8 gets 0.6, and ice of 0.05 on the same stone gets 0.05. The average
would give the ice 0.43, and nobody would slip. When two materials name
different modes, the later one in this list counts: average, smaller, product,
larger. Unity and PhysX do the same. _Not built:_ the modes are
[not used yet](../../ROADMAP.md#half-of-a-physics-material-is-ignored), and
every contact gets what Jolt does by itself: the square root of the product for
friction, and the larger restitution.

### Its weight

Weight matters only for what the simulation moves. **State the mass**, or
**leave it at zero**: it is then the volume of the shape times the density of
the material.

The computed mass is that of a solid object. A crate of 0.8 m, of wood with 600
kg/m³, weighs 307 kg, and no player moves it. A real crate is hollow, so its
author states 40 kg. A rock is solid, so its author states nothing. A hull
weighs as if its hollows were filled, and parts of a compound that overlap count
twice.

- The **centre of mass** decides how a body falls over. It follows from the
  form. For a boat, the author moves it down to the keel, so that the boat
  rights itself. It is measured from the origin of the shape.
- The **inertia** decides how easily a body turns. It follows from form and
  mass. Its author states it when a body turns too wildly, such as a thin pole.
  A stated inertia does not follow when the mass is changed later.

### How it moves

**Damping** takes away speed, whether or not the body touches anything. At 0.05
a body loses about 5% of its speed each second, at 1 almost two thirds. Linear
damping slows the flight, angular damping the spin. A ball on flat ground needs
angular damping to stop, because friction hardly slows what rolls.

**The gravity factor** multiplies gravity for one body: zero floats, and a
negative value rises. **The largest speeds** cut off what should not happen,
such as a crate that is squeezed under the gate and shot away. Zero keeps the
backend's own limit.

**Locked axes** take a movement away without a joint. `allowed_dof` lists what
is allowed: moving along and turning about each axis. When it is there, what it
does not list is locked. A crate that must not tip over may move along all three
axes, and turn about Z.

**The starting state** is awake. A stack that starts asleep costs almost
nothing, and stands still until something touches it.

A fast body needs [`linear_cast`](physics-scene.md#what-a-designer-can-say). The
chassis and wheels of a vehicle never use it, and the log says so.

### Whom it touches

An object is in one layer, from 0 to 31. Its mask has one bit for each layer:
that of layer 2 is `1 << 2`, which is 4. **Two objects touch only when each has
the other in its mask**, so one side is enough to say no.

| Object           | Layer | Mask               |
| ---------------- | ----- | ------------------ |
| Arch, ground     | 0     | All                |
| Crates, gate     | 1     | All                |
| Player           | 2     | All                |
| Zone in the arch | 3     | 4, the player only |

Only the zone says something special, and the bell rings for the player alone.
The rule holds for what only notices, too: if the player's mask left out layer
3, the bell would stay silent.

Two static objects never touch. A zone notices what moves: bodies, characters
and cloth. It does not notice the arch, nor another zone.

### What holds it

A joint takes freedom away from two rigid bodies. Choose it by what is left.

| Joint      | What is left                     | Limits, and on which axis     | Without limits      |
| ---------- | -------------------------------- | ----------------------------- | ------------------- |
| `fixed`    | Nothing                          |                               |                     |
| `hinge`    | Turning about X                  | Two angles, `rx`              | Turns freely        |
| `slider`   | Moving along X                   | Two distances, `tx`           | Slides freely       |
| `point`    | Turning in every direction       |                               |                     |
| `cone`     | The same, with X inside a cone   | One half angle, `ry` and `rz` | X stays in line     |
| `distance` | All, while two points stay apart | Smallest and largest, `tx`    | Keeps the first one |
| `six_dof`  | What is listed for each axis     | A range for each axis         | Holds nothing       |

Two bodies that never part are better as one body with a compound shape.

**Frames.** A joint takes hold of each body with a frame, and keeps the two
frames together as far as its kind allows. The gate has both at the hinge, with
X upward. The angle is zero when the frames coincide. It is that of body B seen
from body A, and grows counter-clockwise when X points at the viewer.

- In `world` space, the usual one, both frames are given where they are in the
  scene. That is easy to read off, but the frames stay behind when the arch and
  the gate are moved.
- In `local` space, each frame is given on its own body and moves along (S13).
  It starts at the **centre of mass** of the body, not at its node.
  [The second walk through](#walk-through-the-gate-jumps) shows this mistake.

**Limits** come in pairs, a lower and an upper one. For an angle, zero lies
between them, so the gate starts inside its limits.

**Springs** soften a limit: the gate runs a little past it and comes back,
instead of stopping dead. Stiffness pulls it back, and damping brings it to
rest. Without a stiffness, the limit stays hard. A cone has no springs, and a
`six_dof` joint has them for moving only.

**Motors** move a hinge, a slider or a `six_dof` joint, up to a largest force or
torque. A motor that drives to a position acts like a spring: the frequency says
how fast it gets there, and with a damping ratio of 1 it does not swing past.

**Priority** decides which joint is kept best when not all can be. The highest
number wins.

### Cloth and filled bodies

A soft body is a net of points. The first four values say how it gives way. In
metres for each newton, 0.001 gives way by a millimetre under one newton.

| Value               | What gives way                  | Small       | Large       |
| ------------------- | ------------------------------- | ----------- | ----------- |
| `edge_compliance`   | The length of the threads       | Sailcloth   | Rubber      |
| `shear_compliance`  | A square that becomes a diamond | Paper       | Loose weave |
| `bend_compliance`   | The fold between two triangles  | Cardboard   | Silk        |
| `volume_compliance` | The inside, when squeezed       | Hard rubber | Sponge      |

So the flag has small edge and shear values, and a large one for bending.

- **Pressure** fills a closed body with gas, which pushes harder the smaller the
  body gets. The same number makes a small ball harder than a large one. Without
  it, a closed surface is an empty bag.
- **Pinned points** stay where they are in the world. They do not follow a mast
  that moves ([#139](https://github.com/abdes/DroidNet/issues/139)). **Kinematic
  points** are held too, but the game moves them. Both obey the
  [rules for pins](../cooking/physics.md#soft-bodies).
- **Tethers** keep a long cloth from sagging. A free point stays within its
  first distance of the nearest held one: straight through the air
  (`euclidean`), or along the cloth (`geodesic`), for a cloth that starts
  folded. The multiplier adds slack: 1 allows none, 1.05 allows 5%.
- **Iterations** say how carefully each step is computed. A fine net needs more,
  or it stretches although its compliance is zero. They cost time.
- **The vertex radius** keeps the points a little away from a surface, so that
  the crate beneath does not show through.

Damping calms the whole net, and `self_collision` stops the cloth from passing
through itself. Friction and restitution are said here, not in a material.

### Vehicles

A vehicle is a dynamic body, the chassis, that stands on springs. The game gives
gas, brake and steering, and the simulation does the rest.

- **Wheels** are nodes with a rigid body of their own. The vehicle finds the
  ground beneath them itself. So a wheel's body is best kinematic, only notices,
  and has an empty mask. A static one is refused, since it would stay behind. A
  wheel names its axle, counted from the front, and its side. The front is the
  [engine's forward](../../src/Oxygen/Core/Constants.h), -Y.
- The **engine** has a largest torque. Its curve gives the share of it that is
  there at each share of the highest engine speed. Its inertia says how slowly
  it speeds up.
- The **gears** turn speed into force: a high ratio pulls well and is slow. The
  final drive multiplies them all. An automatic gearbox changes at two given
  engine speeds. The clutch passes the torque on, and takes time to close.
- A **differential** shares torque between a left and a right wheel. When one
  turns faster than the other by the limited slip ratio, the slower one gets it
  all. The engine torque ratios of all differentials add up to 1. Without any,
  the first two wheels of the list are driven.
- **Friction curves** say how well a wheel holds: along the road by how much it
  spins, and across it by the angle, in degrees, at which it is dragged.
- The **suspension** starts at a point on the chassis and pushes in a direction,
  up to a largest force. Stiffness carries the weight, and damping stops the
  rocking. A preload presses the spring together before any weight is on it. An
  **anti-roll bar** ties two wheels, so that the cart leans less in a curve.
- **Steering and brakes** belong to each wheel. The castor tilts the steering
  axis, so that the wheel straightens by itself.

A **tracked** vehicle turns by slowing one side. It has no differentials.

### Groups

An aggregate stands on a node of its own, without a body. The rigid bodies below
that node are its members. With `filter_overlap`, the usual value, they do not
collide with each other, so the links of a chain can overlap. `max_bodies` is
the most members that the group may have, and zero sets no limit. The
`authority` says who steers the group: the `simulation`, the usual value, or the
game by `command`.

### Settings of one backend

A `backend` block names its backend, and tunes how a result is computed. More
solver steps make a tall stack or a long chain steadier, and cost time. Zero
keeps the backend's number. For a soft body, the larger of its two numbers of
iterations is used. For a character, the block says how fast it leaves what it
is stuck in, how many contacts it keeps, and below which angle two of them count
as one. Only the block for Jolt
[can be used](https://github.com/abdes/DroidNet/issues/133).

### Not obeyed yet

[Physics scene](physics-scene.md#what-has-no-effect-yet) lists most of what does
nothing yet, or is refused until it works. Beside these:

- **Tethers** are
  [never created](../../src/Oxygen/Cooker/Import/Internal/Pipelines/PhysicsSidecarImportPipeline.cpp)
  ([#176](https://github.com/abdes/DroidNet/issues/176)). The **volume
  compliance** has nothing to act on, since a soft body is made from a surface
  only. **Kinematic points** stay in place, since the game has
  [no way to move them](../../src/Oxygen/Physics/System/ISoftBodyApi.h).
- **A world boundary** is a
  [solid box](../../src/Oxygen/Physics/Jolt/Converters.h) around its node,
  whatever its mode and wherever its corners are
  ([#177](https://github.com/abdes/DroidNet/issues/177)).
- **A motor's** strength and drive wait for something that can start it
  ([#134](https://github.com/abdes/DroidNet/issues/134)).
- **A coarser mesh for the contacts of a soft body** (`collision_mesh_ref`) is
  refused, because Jolt has nothing like it.
- **The authority of a group** does not change how its bodies move
  ([#162](https://github.com/abdes/DroidNet/issues/162)).
- **A zone loses what falls asleep**: the game is told that a crate left when it
  has only [come to rest](contact-and-queries.md#when-a-contact-begins-and-ends)
  ([#172](https://github.com/abdes/DroidNet/issues/172)).
- **Wheels** do not turn in the picture, and only the front axle steers
  ([#136](https://github.com/abdes/DroidNet/issues/136)).
- **A soft body** cooks, but the game
  [refuses it](../../src/Oxygen/Physics/Jolt/JoltSoftBodies.cpp), with a tether
  multiplier below 1, a negative pressure, a damping above 10, or pins on all
  points ([#159](https://github.com/abdes/DroidNet/issues/159)).

### Walk through: a stack of crates

```mermaid
flowchart LR
  who["1. The simulation<br/>moves them"] --> form["2. A box<br/>of 0.8 m"]
  form --> surface["3. Wood"]
  surface --> weight["4. 40 kg"]
  weight --> touch["5. Layer 1"]
  touch --> ice["6. One is<br/>of ice"]
```

1. The crates should tumble, so each gets a dynamic body.
2. The box is given by half of each side, 0.4. The node is at the centre of the
   crate, so the shape needs no place of its own. All crates name one shape.
3. The shape names wood as its usual material, and each binding names it too.
4. Solid wood would weigh 307 kg, so the author states 40. The inertia follows.
5. Layer 1 and the usual mask: the crates touch the ground, the player and each
   other. The zone in the arch ignores them.
6. One binding names ice instead. On the stone it gets a friction of 0.05.

The author starts the stack asleep. It stands still until the player runs into
it (S1), and the crate of ice slides farthest (S2).

### Walk through: the gate jumps

The gate is 2 m wide. Its node is at the hinge, and its box is moved by 1 m
along X, so that it begins at the post.

```mermaid
sequenceDiagram
  participant C as Cook
  participant A as Author
  participant G as Game
  A->>C: 1. hinge at 0, 0, 0<br/>of the gate
  Note over C: 2. every value<br/>is legal
  A->>G: starts it
  Note over G: 3. pulls the middle<br/>of the gate to the post
  G-->>A: 4. the gate jumps
  A->>C: 5. hinge at -1, 0, 0
  A->>G: starts it again
  Note over G: 6. swings on<br/>its edge
```

1. The author chooses `local` frames and gives the gate's frame the position
   `(0, 0, 0)`, meaning the node. The post's frame is right.
2. The cook knows the kind of joint. It cannot know where a hinge belongs.
3. A local frame starts at the centre of mass, 1 m from the post. The joint
   brings the two frames together, as a joint does.
4. The gate jumps by 1 m and turns about its middle, like a revolving door
   (S11). The log says nothing, because nothing failed.
5. A jump in the first moment means that two frames did not meet. Measured from
   the centre of mass, the edge is at `(-1, 0, 0)`.
6. The gate swings on its edge. With limits of 0 and 1.7 rad it opens one way,
   by almost 100 degrees, and stops before the wall (S4).

## Decisions

**D1. The author says who moves an object, and static is the usual value.**
_Rejected:_ conclude it from the mass, so that what weighs something falls. A
door moved by the game would fit nowhere.

**D2. What is said about this object beats what its shape says.** _Rejected:_
the shape decides. A crate of ice would need a second shape of the same form.

**D3. An object is in one layer.** _Rejected:_ several. When they disagree, only
the author could know which one was meant.

**D4. Both sides must agree to touch.** _Rejected:_ one side is enough, so that
a zone can listen to a player who does not list it. Then no object could be
taken out of everything, because any other could still ask for it.

**D5. The mass can be stated or computed.** _Rejected:_ always compute it. Most
things are hollow, and authors would invent densities to reach a weight.

**D6. A local frame starts at the centre of mass.** The backend measures there,
so nothing is converted. _Rejected:_ the node. It is easier to author, but the
cook would need the shapes of both bodies to convert it.

**D7. The scale of a node does not change a shape.** _Rejected:_ apply it. A
node stretched along one axis would have no valid sphere, capsule or hull.

**D8. A collider never stops anything.** _Rejected:_ a flag that makes it solid.
A forgotten flag would put an invisible wall in the arch.

**D9. The units are those of Jolt.** Where Jolt gives a curve or a force its own
unit, authors use it. _Rejected:_ our own, such as an engine speed in rpm. It
reads better, but every number of a Jolt sample or its documentation would have
to be converted.

**D10. Softness is given as compliance.** Zero is then a net that does not
stretch. _Rejected:_ stiffness, where the same wish has no finite number.

## Limits

- **A plane** reaches 1000 m from its origin. Farther out, things fall.
- **One material for each body:** a terrain cannot be grass here and stone
  there.
- **The weight of a soft body** cannot be stated. Each free point weighs 1 kg,
  so a finer net is a heavier flag.
- **Soft bodies** touch rigid bodies only, not each other, and cannot be joined.
- **A vehicle** has 2 to 64 wheels, a tracked one at least 4. An axle has one
  wheel on each side.

## Reference

"–" means that there is no usual value. Lengths are in metres, and angles in
radians unless the table says otherwise. A negative value has no meaning unless
the text says so.

### Material and shape

| Setting                                          | Usual      | Zero, or what to know      |
| ------------------------------------------------ | ---------- | -------------------------- |
| `static_friction`, `dynamic_friction`            | 0.5        | No hold; the larger counts |
| `restitution`                                    | 0          | No bounce                  |
| `density`                                        | 1000 kg/m³ | Refused                    |
| `combine_mode_…`                                 | `average`  | `min`, `max`, `multiply`   |
| `local_position`, `local_scale`                  | 0 and 1    | A scale is positive        |
| `local_rotation`                                 | none       | Unit quaternion, x y z w   |
| `radius`, `half_height`                          | –          | [Heights][heights]         |
| `half_extents`                                   | –          | Half of each side          |
| `boundary_mode`                                  | –          | `aabb_clamp`, `plane_set`  |
| `convex_radius`                                  | 0.05       | Rounds a hull; zero: sharp |
| `hull_tolerance`                                 | 0.001      | Larger: a simpler hull     |
| `sample_spacing`                                 | 1, 1       | Along X and Y              |
| `block_size`                                     | 2          | 2 to 8, for the search     |
| `bits_per_sample`                                | 8          | 1 to 8; fewer: less exact  |
| `collision_own_layer`, `collision_target_layers` | All        | Not used by Jolt           |

[heights]: physics-scene.md#units-axes-and-defaults

### Rigid body and collider

A collider takes only a shape, a material, a layer and a mask.

| Setting                                       | Usual      | Zero, or what to know       |
| --------------------------------------------- | ---------- | --------------------------- |
| `body_type`                                   | `static`   | `dynamic`, `kinematic`      |
| `motion_quality`                              | `discrete` | `linear_cast`               |
| `collision_layer`                             | 0          | A layer like any other      |
| `collision_mask`                              | All        | Touches nothing             |
| `mass`                                        | 0 kg       | Computed                    |
| `center_of_mass_override`                     | computed   |                             |
| `inertia_tensor_override`                     | computed   | In kg·m²                    |
| `linear_damping`, `angular_damping`           | 0.05 1/s   | Keeps its speed             |
| `gravity_factor`                              | 1          | Floats                      |
| `max_linear_velocity`, `max_angular_velocity` | 0          | Backend's limit; m/s, rad/s |
| `allowed_dof`                                 | All        | `translate_x` to `rotate_z` |
| `initial_activation`                          | true       |                             |
| `is_sensor`                                   | false      |                             |

### Character

| Setting                       | Usual  | What it means                       |
| ----------------------------- | ------ | ----------------------------------- |
| `mass`                        | 80 kg  | How it presses on others            |
| `max_strength`                | 100 N  | The largest force it pushes with    |
| `max_slope_angle`             | 0.7854 | The steepest ground it walks on     |
| `step_height`                 | 0.3    | The highest step without a jump     |
| `step_down_distance`          | 0      | How far it is held down on stairs   |
| `skin_width`                  | 0      | A gap to surfaces; 0: the backend's |
| `predictive_contact_distance` | 0      | How far it looks; 0: the backend's  |
| `inner_shape_ref`             | none   | A tighter form, for softer contacts |

### Joint

An axis setting is the list `[tx, ty, tz, rx, ry, rz]`: along and about X, Y and
Z of the frame. An axis that the kind does not use is zero.

| Setting                                           | Usual            | Zero, or what to know       |
| ------------------------------------------------- | ---------------- | --------------------------- |
| `constraint_type`, `constraint_space`             | `fixed`, `world` |                             |
| `node_index_b`                                    | –                | Or `"world"`                |
| Position of a frame                               | 0, 0, 0          | The origin of the space     |
| `limits_lower`, `limits_upper`                    | none             | Angles from -π to π         |
| `spring_stiffnesses`                              | 0                | Hard limit; N/m, N·m/rad    |
| `spring_dampings`                                 | 0                | N·s/m, N·m·s/rad            |
| `motor_max_forces`, `motor_max_torques`           | 0                | No limit; N, N·m            |
| `motor_drive_frequencies`, `motor_damping_ratios` | 0                | The backend's; Hz, no unit  |
| `priority`                                        | 0                | The lowest                  |
| `axis_modes`, for `six_dof` only                  | none             | `free`, `limited`, `locked` |

Without `axis_modes`, all axes are limited when there are limits, and an axis
from 0 to 0 does not move.

### Soft body

Every value must be given, and none is negative. Compliances are in m/N, the
pressure is in N·m, and the damping, from 0 to 10, in 1/s. `tether_mode` is
`none`, `euclidean` or `geodesic`. Its multiplier and the number of iterations
are at least 1.

### Vehicle

| Setting                                     | Usual         | Unit, or what to know |
| ------------------------------------------- | ------------- | --------------------- |
| `max_torque`, `inertia` of the engine       | 500, 0.5      | N·m, kg·m²            |
| `rpm_min`, `rpm_max`                        | 1000, 6000    |                       |
| `torque_curve`                              | 0.8, 1, 0.8   | Speed, torque; shares |
| `forward_gear_ratios`                       | 2.66 to 0.74  | One for each gear     |
| `reverse_gear_ratios`                       | -2.9          |                       |
| `shift_up_rpm`, `shift_down_rpm`            | 4000, 2000    |                       |
| `shift_mode`                                | `auto`        | `manual`              |
| `clutch_strength`, `clutch_engagement_time` | 10, 0.3       | N·m·s/rad, s          |
| `differential_ratio`, `limited_slip_ratio`  | 3.42, 1.4     | More than 1           |
| `torque_split`                              | 0.5           | 0 left, 1 right       |
| `stiffness` of an anti-roll bar             | 1000          | N/m                   |
| `radius`, `width`, `rotational_inertia`     | 0.3, 0.1, 0.9 | m, m, kg·m²           |
| `max_steering_angle`, `wheel_castor`        | 1.22, 0       |                       |
| `max_brake_torque`, `max_hand_brake_torque` | 1500, 4000    | N·m                   |
| Friction curves                             | the backend's | Slip or °, friction   |
| Spring stiffness and damping, largest force | –             | N/m, N·s/m, N         |
