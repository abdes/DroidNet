# Scene and simulation

- **Purpose:** Who moves an object of a running scene, the game or the
  simulation, and when each of them does it.
- **Status:** Partly built. Smooth motion, the refusal of a wrong write, the
  teleport of what the simulation moves, and bodies that follow their parents
  are missing. Each missing part says so where it stands.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

Each object of a scene has one mover: nobody, the game or the simulation. The
others can ask where it is, but not put it somewhere. The simulation advances in
equal steps, and the picture does not, so an object is drawn between its last
two steps and moves evenly. This costs one step, about 17 ms, of delay on the
screen. Game code still reads the real position. When the game must place an
object that the simulation moves, it teleports it, and says so.

## Why

A courtyard has a stack of crates, a stone arch and an iron gate. In the corner
is a lift that the game raises and lowers. It has a railing and a lamp, and a
crate stands on it.

When the lift goes up, the crate must go up with it. Nobody wrote that down for
the crate: the lift pushes it. The railing and the lamp must go up too, but they
are not pushed. They are fixed to the lift.

Now the game has a bug. Each time the player enters, it puts the lowest crate of
the stack back to where it was made. Meanwhile the simulation has its own idea
of where that crate is. If both may move it, the picture shows a crate where
nobody can touch it, and the player runs into one that is not in the picture.

Even without a bug the two do not keep the same time. The simulation computes 60
positions a second. A screen may show 144 pictures. Drawn as it is computed, a
falling crate stands still in most pictures and jumps in the others.

In scope: who moves an object, when in a frame, how positions pass between the
scene and the simulation, and what is drawn. Out of scope, and who owns it:

- How the physics of a scene is described and loaded:
  [physics scene](physics-scene.md).
- What each setting of a body means: [physics authoring](physics-authoring.md).
- The frame, the clocks and how positions pass from parent to child:
  [phases](../engine/frame.md), [time](../engine/time.md) and the
  [scene graph](../runtime/scene-graph.md).
- What happens when objects touch, and how the game asks what is where:
  [contact and queries](contact-and-queries.md).
- How a body is named, and what a physics engine must provide:
  [physics backends](physics-backends.md).

## What happens

| #   | Situation                              | What the person sees                                                  |
| --- | -------------------------------------- | --------------------------------------------------------------------- |
| S1  | A crate falls, on a screen of 144 Hz   | It falls evenly.                                                      |
| S2  | The game drops to 30 pictures a second | The crate falls along the same path.                                  |
| S3  | The game raises the lift               | Railing and lamp go along. The crate is pushed up.                    |
| S4  | The game writes the place of a crate   | The crate stays. A message names it, and the call to use.             |
| S5  | The game teleports a crate             | It is there at once, without a streak, and falls if nothing is below. |
| S6  | A camera is fixed to a rolling crate   | Crate and camera move together, without trembling.                    |
| S7  | The game is paused                     | Everything stays exactly where it was drawn.                          |
| S8  | One step is asked for while paused     | Everything moves by one step.                                         |
| S9  | Slow motion                            | Everything moves slowly, and still evenly.                            |
| S10 | One picture takes half a second        | The simulation loses that time. Nothing jumps ahead.                  |
| S11 | The lowest crate of a stack is deleted | The others wake up and fall.                                          |
| S12 | Another courtyard is loaded            | Nothing of the first one is left to run into.                         |
| S13 | A crate gets another parent            | It stays where it is in the world.                                    |
| S14 | A second body is put on the crate      | It is refused. The first one stays.                                   |

## The idea

**Every object has exactly one mover, and everyone else reads.**

- The type of a body names its mover.
- Positions pass between the scene and the simulation in one place, the physics
  module, and at fixed moments of the frame.
- What is drawn is for the picture only, and nobody computes with it. So it can
  be late, and smooth, without harm to the game.

```mermaid
flowchart LR
  game([Game]) -->|moves the lift| scene["Scene:<br/>places of nodes"]
  scene -->|lift| module["Physics<br/>module"]
  module -->|lift| sim["Simulation:<br/>places of bodies"]
  sim -->|crate| module
  module -->|crate| scene
  scene -->|drawn places| picture([Picture])
```

## Terms

- **Node**: an object of the scene. It has a place relative to its parent, or to
  the world when it has none.
- **Body**: the same object in the simulation. It has a place in the world and
  knows no parent. _Static_ bodies have no mover, _kinematic_ ones are moved by
  the game, _dynamic_ ones by the simulation.
- **Mover**: the only one that decides where an object is.
- **Step**: the time that the simulation advances at once, always the same. The
  usual value is 1/60 s.
- **Place**: position and rotation. Scale is not part of it.
- **Drawn place**: where an object is in the picture. It can differ from the
  place of its node.
- **At rest**: a body that has stopped moving. The simulation skips it until
  something touches it.
- **Teleport**: to put an object somewhere without the way in between.

## Design

### Parts

| Part                                                             | Module        | It decides                             | It refuses to                  |
| ---------------------------------------------------------------- | ------------- | -------------------------------------- | ------------------------------ |
| [Scene](../../src/Oxygen/Scene/Scene.h)                          | Scene         | Where a node is, and where it is drawn | Know why a node has moved      |
| [Physics module](../../src/Oxygen/PhysicsModule/PhysicsModule.h) | PhysicsModule | Whose place counts, node or body       | Let two movers share an object |
| [Physics calls](../../src/Oxygen/PhysicsModule/ScenePhysics.h)   | PhysicsModule | What the game may ask of a node        | Move a crate without saying so |
| [Simulation](../../src/Oxygen/Physics/System/IPhysicsSystem.h)   | Physics       | Where a body is after a step           | Know that there are nodes      |
| [Clock](../../src/Oxygen/Core/Time/SimulationClock.h)            | Core          | How many steps a frame has             | Know what a step does          |
| [Renderer](../../src/Oxygen/Vortex/Renderer.h)                   | Vortex        | How a drawn place becomes a picture    | Ask the simulation             |

What they promise:

- **The scene** gives game code the place of a node, never the drawn one.
  Whoever makes the picture gets the drawn one.
- **The physics module** keeps node and body of an object at the same place.
  When they differ, the mover's side wins, and the module corrects the other
  before the next picture. The only exception is the way from a command of the
  game to the next step.
- **The physics calls** do all they say, or return an error and change nothing.
- **The simulation** changes bodies only during a step or a call. Between two
  steps it stands still.
- **The clock** never runs a part of a step. It says how much time is left over.
- **The renderer** draws every object at its drawn place, and never at another.

So a scene can be shown without physics, and the simulation can be tested
without a scene.

### Who moves what

| Object         | Mover          | How                                         |
| -------------- | -------------- | ------------------------------------------- |
| Static body    | Nobody         | It stays, or goes where its parent takes it |
| Kinematic body | The game       | The game writes the place of the node       |
| Dynamic body   | The simulation | Contact, gravity, forces, speed             |
| Soft body      | The simulation | The same                                    |
| Character      | The game       | A call that asks to walk                    |
| No body        | The game       | The simulation never sees it                |

**A character** has a call of its own because the answer matters: the game asks
to walk, and gets back how far it went, what stopped it, and whether it stands.
The node is moved in the same call. The game gives the whole speed. It adds
gravity and the speed of a jump itself, since a character does not fall alone.

**A group or a vehicle** moves nothing by itself. Each of its bodies has its own
mover, by the same table. The gas and the brake of a cart are a push, not a
place.

**The game can influence what it does not move.** It gives a crate a push or a
speed. The simulation takes this into account and decides where the crate goes.

A node carries one rigid body, one soft body or one character, because each has
its own place. A vehicle has no place besides its chassis, so it shares that
node. A [group](physics-authoring.md#groups) stands on a node without a body. A
second body is refused, and the first one stays (S14).

### One frame

| Moment                 | What happens                                                                                           |
| ---------------------- | ------------------------------------------------------------------------------------------------------ |
| 1. Beginning           | When there is another scene, the module removes the bodies of the old one, and listens to the new one. |
| 2. Commands            | Before a step, the module gives the simulation what the game has ordered since the last one.           |
| 3. Steps               | None, one or several. The scene is not touched.                                                        |
| 4. Game                | Game code moves the lift and pushes crates.                                                            |
| 5. Scene changes       | The module writes the crates' places to their nodes.                                                   |
| 6. Parents to children | The scene computes where every node is in the world.                                                   |
| 7. Picture             | Cameras, lights and objects are read and drawn.                                                        |

In the code these are the [phases](../../src/Oxygen/Core/PhaseRegistry.h)
`kFrameStart`, `kFixedSimulation` for 2 and 3, `kGameplay`, `kSceneMutation`,
`kTransformPropagation`, and the ones that follow.

**The number of steps follows from the time that has passed.** At 144 pictures a
second most frames have no step, at 30 they have two, and the path of the crate
is the same (S2). The time that is left over is kept for the next frame. In slow
motion time passes more slowly and a step stays as long as it is, so there are
fewer of them (S9). While the game is paused there are none, unless one is asked
for (S8).

**A command waits for the next step.** The steps of a frame are over when game
code runs. A new place of the lift, a push or a new body counts from the first
step after it, at the earliest in the next frame. In return, the simulation
stands still while the game asks and decides, and every step sees complete
commands. When the same command is given twice before a step, the last one
counts. Pushes add up. A script can also push in its hook for the fixed step,
which runs before the simulation computes this step, and then the push works in
it.

**The module takes the commands right before the step**, in `kFixedSimulation`:
the new places of nodes, and new or changed bodies. In a frame without a step,
they wait. The modules of a phase run at the same time, but a phase begins only
when the one before is over. So when a step begins, all game code of the frame
before has finished, also code that had to wait for something. The scene has
reported what was written up to `kTransformPropagation`. What is written later
in a frame counts from the next one.

**During game code**, the node of a crate has the place that the module wrote in
the frame before. Whoever needs the newest one asks the body.

### The game moves the lift

The game writes the place of the lift's node, as for any other node. The steps
of the next frame that has any bring the body there. When there are several, it
moves equally far in each, and arrives with the last one. So the lift moves as
evenly at 30 pictures a second as at 60. The body takes the way in between and
has a speed, so it pushes the crate up instead of appearing inside it (S3). Then
it stays there until the game writes another place. A call that moves only the
body would leave the picture behind, so the node is the only way.

### The game writes the place of a crate

The simulation moves crates, so the write is refused (S4). The module finds it
by comparing the node with the place that it wrote itself, and puts the node
back before the picture is made. The log gets an error with the name of the node
and the call to use instead, once for each node and not in every frame. For a
character it is the same.

_Not built_ ([#180](https://github.com/abdes/DroidNet/issues/180)): a write to a
crate that moves is lost without a message. One to a crate at rest
[moves the picture only](#walk-through-the-game-moves-a-crate-at-rest). For a
character, a debug build stops with a message, and a release build says nothing.

### Teleport

A teleport is for a player who starts again, or a crate that fell out of the
world (S5). It works for every body and for a character. The game names the
node, the place in the world, and what happens to the speed:

- _Stopped_: the object starts from rest. This is for starting again.
- _Kept_: it leaves the new place as fast as it arrived. This is for a portal.

There is no usual value, because a wrong guess is hard to see: a crate that is
put back and still falls at 10 m/s.

It takes effect in the call: node, body and drawn place are at the new place,
and so are the bodies that follow the node. The scene computes the places in the
world of what hangs below it in the update of this frame, before the picture is
made. The body wakes up, and so do the ones that lay on it. Nothing is pushed on
the way, because there is no way.

_Not built_ ([#180](https://github.com/abdes/DroidNet/issues/180)). The
simulation can [teleport a body](../../src/Oxygen/Physics/System/IBodyApi.h) and
wakes those that lay on it, but the module offers no call for a crate.

**What the game moves is teleported by its node.** The game calls `Teleport` on
the node of a lift, and the scene tells the module
[that it was teleported](../runtime/scene-changes.md#what-can-change), and not
that it moved. So the lift does not go there in the steps of the frame, as it
does [when it is moved](#the-game-moves-the-lift). Its body is at the new place
before the next step, at rest, and pushes nobody on the way. The bodies that lay
on it wake up.

**A node that the simulation moves is not teleported this way.** The module
compares each new place with the one that it wrote itself. So it knows its own
teleport, and refuses that of a script that goes around it, like
[any other place](#the-game-writes-the-place-of-a-crate) that is written to a
crate. _Not built_

### Parents and children

A node gives its place relative to its parent. A body has its place in the
world. The module translates in both directions.

**What the game moves, or nobody, follows its parent.** When the lift goes up,
the railing goes up, although nobody wrote its place. The module looks below
each node that was moved, and moves the bodies it finds. A static body jumps
from place to place and pushes nothing. What should push is kinematic.

**What the simulation moves keeps its own place in the world.** The crate may be
a child of the lift, but it goes up because it stands on it, and falls off when
the lift tips. When the parent moves, the module gives the crate's node a new
relative place, also at rest. The same holds when a node gets another parent
(S13).

_Not built_ ([#181](https://github.com/abdes/DroidNet/issues/181)): the scene
[reports only the node that was written](../../src/Oxygen/Scene/SceneNode_Transform.cpp),
or that got another parent, and the module does not look at the ones below it.
So a body below a moved parent stays behind while its picture goes along. A
static body does not even follow its own node, and a crate at rest does not keep
its place when it gets another parent.

**From the world to the parent.** The place of a crate is converted with the
places of its parents as they are at that moment, before the scene computes them
again. A scaled parent divides the distance by its scale. Where that scale is
zero, the module leaves out the division, so that the numbers stay finite. A
node that ignores its parent needs no conversion.

_Not built_ ([#174](https://github.com/abdes/DroidNet/issues/174)): the module
[converts that last one too](../../src/Oxygen/PhysicsModule/PhysicsModule.cpp),
and the crate is drawn in the wrong place. Below a parent that is turned and has
different scales along its axes, it divides along the wrong axes.

### Drawn places

A rigid body that moves is drawn between its places after the last two steps.
How far between is the time left over, as a part of a step: with nothing left it
is drawn at the older place, with half a step in the middle. So the picture is
one step late, and never guesses. While the game is paused the part stays as it
is, and nothing jumps back (S7).

**The lift is drawn this way too**, although the game moves it. Its body reaches
the written place step by step, like the crate on it. Drawn where the game wrote
it, the lift would be ahead of its load, and the crate would sink into it. The
game still reads the place that it wrote.

**The drawn place lives in the scene.** A node can be told that it is drawn at
another place in the world than where it is. The scene does not ask why. It
computes two places in the world for such a node and all below it: where they
are, and where they are drawn. From this follows:

- A lamp or a camera on a crate moves with the crate that is drawn (S6).
- Everything in the picture reads drawn places: objects, cameras, lights, fog,
  and the limits that decide what is in view.
- Motion blur compares two drawn places. The renderer
  [remembers the last one](../vortex/gpu-scene/handling-changes.md#the-last-place)
  that it was given, so it stays right.

The module remembers the last two places of each body that moves, and gives the
scene the drawn ones in every frame, also in one without a step. When a body
comes to rest, it is drawn where it is, and the module stops.

**After a teleport** both places are the new one. The scene also tells the
renderer that this node and all below it start anew. Otherwise motion blur would
draw a streak from the old place to the new one.

**One object can switch it off**, by a setting of its body. It is then drawn at
its last step, or where the game wrote it. This is for something that must
follow the player's hand without delay.

A character is drawn where it is, since it moves in every frame and not in
steps. For a soft body only the node is known: its form
[does not reach the picture yet](https://github.com/abdes/DroidNet/issues/138).

_Not built_ ([#179](https://github.com/abdes/DroidNet/issues/179)): all of this.
Objects are drawn at their last step. The clock
[computes the part of a step](../../src/Oxygen/Core/Time/SimulationClock.cpp),
but gives zero while the game is paused. The scene
[says which objects start anew](../runtime/scene-changes.md#update), and the
renderer does not ask yet.

### At rest

The simulation puts a body that has stopped to rest, and the module asks only
for bodies that are awake. A thousand crates at rest cost no work in a frame. So
a body must wake up when its rest may be over: something touches it, it gets a
push, or a body beside it is teleported or deleted (S11). _Not built_
([#168](https://github.com/abdes/DroidNet/issues/168)): a body
[does not notice](../../src/Oxygen/Physics/Jolt/JoltBodies.cpp) that the one
below it was deleted. The stack hangs in the air until something touches it.

A soft body is asked for its place in every frame. Its node is put at the centre
of its mass and keeps its rotation.

### Beginning and end

**An object gets its body** with its scene, in game code or while the scene
changes, never during a step. The body starts where the node is in the world,
whatever its parents are. Nobody states another place for it.

At that moment the scene may not have computed the place of this node in the
world yet. It does so once in a frame, when the engine loop says so, and the
physics module does not ask for more. It puts the place together itself, from
the local places of the node and all its parents, as it
[does for the lift](../../src/Oxygen/PhysicsModule/PhysicsModule.cpp). The place
of a node relative to its parent is never used alone: a crate on the lift would
start at the origin.

A shape that the cook has made becomes a shape of the simulation in
[one place](../../src/Oxygen/PhysicsModule/CookedShape.h), for a scene and for a
script.

**It loses its body** with its node, and the joints and groups of the body go
too. _Not built:_ taking the body from a node that stays.

**The physics module starts the physics of a scene.** The code that loads a
scene only hands it over, in two steps:

1. While the scene loads, the module's
   [loader](../../src/Oxygen/PhysicsModule/CookedScenePhysics.h) reads the
   [physics scene](physics-scene.md) and everything that it names. This takes
   several frames, and what is missing is found here.
2. At the beginning of the frame that shows the scene, before it is shown, the
   [module](../../src/Oxygen/PhysicsModule/PhysicsModule.h) creates bodies
   first, then what ties them together. So the first line of game code finds
   every body.

If one part fails, nothing stays, and the host is told what is wrong. The scene
before this one has lost its bodies by then, so the host does not go back to it.

**Each scene in play has its own world** in the simulation. Crates of two scenes
never meet. When a scene is replaced, its world goes with everything in it
(S12). _Not built:_ there is one world, for the one scene of the frame. When
another scene comes, the bodies of the nodes are removed and the world stays.

### Walk through: a crate falls through one frame

The screen shows 60 pictures a second. The crate has left the edge of the lift.

```mermaid
sequenceDiagram
  participant C as Clock
  participant S as Simulation
  participant M as Physics module
  participant N as Scene
  participant R as Renderer
  Note over C: 1. time for<br/>one step
  C->>S: 2. step
  Note over C,R: 3. game code runs
  M->>S: 4. where is<br/>the crate?
  S-->>M: place 8
  M->>N: 5. node at place 8
  M->>N: 6. drawn between<br/>7 and 8
  Note over N: 7. parents to<br/>children
  N->>R: 8. drawn places
```

1. Since the last frame 16.7 ms have passed. With what was left over, this is
   one step and a quarter.
2. The simulation moves the crate for the eighth time since it fell.
3. Game code sees the crate at place 7. A push that it gives now counts from
   step 9.
4. The crate is awake, so the module asks for its place, and forgets the sixth
   one.
5. The module converts place 8 for the parent of the crate and writes it to the
   node.
6. A quarter of a step is left over, so the crate is drawn a quarter of the way
   from 7 to 8.
7. A lamp on the crate gets both places as well.
8. Camera, crate and lamp are read as they are drawn. In the next frame they are
   a whole step further, and the crate falls evenly (S1).

In a frame without a step, the crate stays at place 8 and is drawn nearer to it.

### Walk through: the game moves a crate at rest

Game code writes the place of the lowest crate of the stack, to put it back to
where it was made (S4).

```mermaid
sequenceDiagram
  participant N as Scene
  participant M as Physics module
  participant G as Game
  Note over G: 1. writes the place<br/>of the crate
  N->>M: 2. this node<br/>was written
  Note over M: 3. not the place<br/>that I wrote
  M->>N: 4. put it back
  M-->>G: 5. error in<br/>the log
  G->>M: 6. teleport,<br/>speed stopped
  Note over M: 7. body set,<br/>stack awake
  M->>N: 8. same place,<br/>nothing in between
```

1. The scene accepts the write, as for any node.
2. It reports the node at the end of game code.
3. The simulation says nothing about a crate at rest, so no new place will cover
   up the mistake. The module has to compare.
4. The node is back before the picture is made. Nobody has seen the crate move.
5. The message names the crate, and the teleport.
6. The author corrects the game.
7. The other crates lay on this one, so they wake up and fall.
8. The crate is drawn at its new place at once (S5).

_Today_ it ends after step 2. The picture shows the crate in its new place,
while the body stays in the stack until something pushes it.

## Decisions

**D1. Objects are drawn between their last two steps, unless one switches it
off.** _Rejected:_ only when a project asks for it, as Unity does. It is exact,
but every project first meets the stutter and then has to find the switch.
_Rejected:_ never. It is the simplest, but motion stutters whenever pictures and
steps have different rates.

**D2. A write to a node that the simulation moves is refused, and teleport is a
call.** _Rejected:_ treat every write as a teleport. A game that writes in each
frame by mistake then fights the simulation, and nothing tells it. _Rejected:_
let the simulation win in silence. That only documents the fault.

**D3. What the simulation does not move follows its parent. What it moves does
not.** _Rejected:_ everything follows. A crate on the lift would have two
movers, its parent and the contact. _Rejected:_ nothing follows. The game would
have to move the railing on its own.

**D4. The drawn place is a second place of the node, kept by the scene.**
_Rejected:_ write the drawn place to the node, the simplest way. Game code would
read a place where the crate is not. _Rejected:_ do that for the picture only,
and write the real one back. The scene would compute all places twice, and
nobody could say which one a node has just now. _Rejected:_ let the renderer do
it. It would need to know about steps, and each camera, light and child would
need it again. _Rejected:_ a second node that is only drawn. Every crate would
be two nodes to its author.

**D5. The lift is drawn late like its load.** _Rejected:_ draw it where the game
wrote it. It has no delay, but lift and crate are then drawn at different
moments.

**D6. The module finds a wrong write; the scene does not prevent it.**
_Rejected:_ lock the node in the scene. The error would come from the call that
is wrong, but the scene would have to know about movers.

**D7. The physics module starts the physics of a scene.** _Rejected:_ each host
does it. A second host needs a copy, and the copies differ.

**D8. The module takes commands right before a step.** They are needed there,
and not earlier. _Rejected:_ in `kGameplay`, as today. It would need what other
modules do in the same phase, and these run at the same time. _Rejected:_ an
order inside of `kGameplay`, in which physics comes after all others. The loop
would get a rule for one module, for something that the end of a phase gives
already.

## Limits

- **The delay on the screen** is one step for a crate. For the lift it is up to
  one frame more, since its command waits.
- **A character on a lift** is drawn without delay, and the lift late. At 2 m/s
  one step is a gap of 3 cm.
- **A slow frame loses time.** The clock keeps at most four steps, about 67 ms,
  unless the game configures another value. Below 15 pictures a second, and
  after a longer frame, the simulation does not catch up (S10). Game code loses
  the same time, so the lift does not run ahead of the crate on it.
- **Scale does not reach the simulation.** Writing the scale of a crate is not
  refused, and changes the picture only.
- **Turned below different scales.** Below a parent that is turned and has
  different scales along its axes, a node is drawn askew. No rotation can undo
  this, so only the position of a crate is right there.
- **A teleport moves one body.** A gate that is teleported alone is pulled back
  to its post by its hinge.
- **Far from the origin** places lose precision, in the scene and in the
  simulation ([#49](https://github.com/abdes/DroidNet/issues/49)).
- **An instanced scene**
  [has no physics yet](https://github.com/abdes/DroidNet/issues/165).

## Reference

The [console](../runtime/commands.md) has, while a scene runs:

| Name           | What it does                                                                                                                    |
| -------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| `phys.gravity` | How strongly bodies are pulled down, in m/s². What is at rest notices a change when something touches it                        |
| `phys.stats`   | Counts bodies, those that are awake, characters, vehicles, soft bodies and groups, and what passed between scene and simulation |
