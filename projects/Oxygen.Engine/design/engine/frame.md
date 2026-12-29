# The frame

- **Purpose:** What happens in one frame, in which order, and what may be
  changed at each point.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A frame goes from the keys that are down to the picture on the screen. It is cut
into phases, and the engine goes through them in a fixed order. In each phase it
calls the modules that take part, and goes on when all of them have finished.
First the world is changed, then all places are computed, once, and then the
picture is made from a world that stands still.

## Why

The player pulls the lever, and the crane lifts a crate with a lamp on it. In
one frame the key must be read, the script must turn the crane, the crate must
follow its hook, the lamp must follow the crate, and only then may the picture
be made. If the lamp is drawn before the crate has moved, it stays one frame
behind, and the light trembles.

Each of these steps belongs to somebody else, and none of them knows all others.
So the order cannot be their affair. It has to be written down once, and hold
for a module that somebody adds next year.

## What happens

| #   | Situation                                              | What happens                                                                         |
| --- | ------------------------------------------------------ | ------------------------------------------------------------------------------------ |
| F1  | The player presses a key                               | The crane moves in the picture of the same frame                                     |
| F2  | The computer is slow                                   | The frame has [several fixed steps](time.md#fixed-steps), and still one picture      |
| F3  | A script makes a node                                  | It is in the picture of this frame                                                   |
| F4  | A script asks where the lamp is in the world           | It gets the place of the last picture. The new one is not computed yet               |
| F5  | Something is moved after all places were computed      | It is seen in the next frame                                                         |
| F6  | One module takes 20 ms                                 | The whole frame is 20 ms longer. No phase is skipped                                 |
| F7  | The graphics card is more than two frames behind       | The next frame waits for it before anything else is done                             |
| F8  | A console variable or a request to pause comes mid-way | It counts from the next frame. No frame is half one thing and half the other         |
| F9  | A module fails                                         | The others finish the phase, then [it is dealt with](modules.md#when-a-module-fails) |
| F10 | The game is [paused](pause-and-sessions.md)            | The frame goes on without steps and gameplay. The picture is still made              |

## The idea

**Change the world, compute all places once, then only look at it.**

```mermaid
flowchart TB
  begin["Begin<br/>time, requests"] --> change["Change the world<br/>input, steps,<br/>gameplay, scene"]
  change --> places["Compute places<br/>once"]
  places --> look["Look at it<br/>views, picture"]
  look --> finish["End<br/>present, clean up"]
  finish -->|next frame| begin
```

From this follows:

- Whoever makes the picture never meets a world that is half changed.
- Whoever changes the world never waits for the picture.
- There is no way to ask for places in between. What is needed earlier is
  computed by the one who needs it, from the local places.

## Terms

- **Frame**: one pass through all phases. Frames are counted from 1.
- **Phase**: a part of the frame with a name. All modules that take part have
  finished when the next one begins.
- **Place**: where a node is. The _local_ place is relative to its parent, the
  place in the _world_ follows from all parents.
- **View**: a camera and where its picture goes. A frame has as many as the
  application wants.
- **Frame context**: what modules share during a frame: its number, its time,
  the scene, the views, the surfaces, the keys.
- **Slot**: one of three sets of things that a frame uses while the graphics
  card works on it. Frame 4 takes the slot of frame 1.

## Design

### Parts

| Part                                                      | It decides                                       | It refuses to                            |
| --------------------------------------------------------- | ------------------------------------------------ | ---------------------------------------- |
| [Engine loop](../../src/Oxygen/Engine/AsyncEngine.cpp)    | Which phase it is                                | Know what a module does in it            |
| [Table of phases](../../src/Oxygen/Core/PhaseRegistry.h)  | Which phases there are, and what each may change | Hold anything that changes while it runs |
| [Module manager](../../src/Oxygen/Engine/ModuleManager.h) | Who is called in a phase, and in which order     | Call somebody outside of a phase         |
| [Frame context](../../src/Oxygen/Core/FrameContext.h)     | What is shared, and until when it can be set     | Hold what belongs to one module only     |

What they promise:

- **The loop** goes through the phases in the order of the table, in each frame,
  and begins a phase only when the one before is over.
- **Requests** to pause, to begin or to end a session, and changes of console
  variables count from the beginning of a frame, for the whole frame.
- **The frame context** lets only the engine set what is the engine's: the
  phase, the time, the number. A module cannot do this by mistake, because it
  cannot make the key that these calls ask for.
- **A surface, a view or the scene** is fixed once the frame has gone past the
  point where it could be set. Setting it later is a fault of the program, and
  ends it.

### The phases

| Phase                    | What happens                                                                                             | What may be changed   |
| ------------------------ | -------------------------------------------------------------------------------------------------------- | --------------------- |
| `kFrameStart`            | Requests, time and variables take effect. Commands run. A new scene is shown                             | The engine            |
| `kInput`                 | Keys and mouse become [actions](../content/input-assets.md)                                              | The game              |
| `kNetworkReconciliation` | What the server says about the world is applied                                                          | The game              |
| `kRandomSeedManagement`  | Everybody who throws dice in this frame gets their seed                                                  | The game              |
| `kFixedSimulation`       | Once for each [fixed step](time.md#fixed-steps): scripts, then physics, which takes its orders and steps | The game              |
| `kGameplay`              | The game decides: scripts, then the application                                                          | The game              |
| `kSceneMutation`         | Nodes come and go. Physics writes the places of the bodies to their nodes                                | The game              |
| `kTransformPropagation`  | The places of all nodes in the world are computed                                                        | The game              |
| `kPublishViews`          | The application says what is looked at, and from where                                                   | The frame, the engine |
| `kSnapshot`              | What was decided is copied, and does not change any more                                                 | The frame             |
| `kParallelTasks`         | Heavy work that [only reads](execution-model.md#work-for-this-frame) the copy                            | Nothing               |
| `kPostParallel`          | The results of this work are put together                                                                | The game, the frame   |
| `kGuiUpdate`             | Panels, toolbars and the console are laid out                                                            | The frame, the engine |
| `kPreRender`             | What is needed to draw is collected and sent to the graphics card                                        | The frame, the engine |
| `kRender`                | The views are drawn                                                                                      | The frame, the engine |
| `kCompositing`           | The pictures of the views, and what lies over them, become one                                           | The frame             |
| `kPresent`               | The pictures go to the screen                                                                            | Nothing               |
| `kAsyncPoll`             | Work of many frames is [asked if it is ready](execution-model.md#work-of-many-frames)                    | The engine            |
| `kBudgetAdapt`           | The time that a frame may take is compared with what it took                                             | Nothing               |
| `kFrameEnd`              | Everybody tidies up                                                                                      | Nothing               |

There are three things that can be changed. **The game** is what the player
would call the world: nodes, bodies, scores. **The frame** is what is made for
this picture only, such as a list of what to draw. **The engine** is what the
engine keeps for itself: textures, surfaces, variables.

Four phases keep their place and are empty today: `kNetworkReconciliation` and
`kRandomSeedManagement`, because there is no network and no replay yet, and
`kParallelTasks` and `kAsyncPoll`, because no module has such work yet.
`kBudgetAdapt` only says what the budget is.

The table has one more, `kDetachedServices`. It has no place in the order: it
stands for
[work that no frame waits for](execution-model.md#work-that-nobody-waits-for).

### Places are computed once

Between two pictures a node can be moved by a script, by the application and by
physics. Each writes the local place, and nothing else. Then the engine goes to
`kTransformPropagation`, and the places of all nodes in the world are computed
together. The renderer does this, as its turn in this phase.

- **Before it**, a place in the world is the one of the last picture (F4). All
  of them are of the same moment, so two of them can be compared. A node that
  was just made has none.
- **After it**, all places are those of this picture. Who moves something now is
  too late for it (F5).
- **Who watches the scene is told right after it**, as part of the same step. So
  a light that was hidden, or whose parent was, is gone from the sun, the lamps,
  the sky and the shadows of this picture, all at once. From then on, whoever
  draws can only read the scene.
- **Nobody computes them in between.** A script that wants to know at once where
  its crane ends up asks for something that the next script may change again.
  And with forty scripts asking, the places would be computed forty times.

Who needs a place earlier asks this one node to work it out, from the local
places of its parents. The scene uses the same mathematics for this as in the
[update](../runtime/scene-changes.md#places-in-the-world).
[Physics does this](../physics/scene-and-simulation.md#beginning-and-end) when a
new body has to stand where its node stands.

### Three frames are on their way

The graphics card draws a picture while the engine already works on the next. So
what a picture needs, such as a texture, must stay when the engine has no use
for it any more. Each frame has a slot for such things, and there are three.
When frame 4 begins, it takes the slot of frame 1, waits until the graphics card
is done with it, and frees what was given up then.

That is the first thing that happens in a frame, and the only place where the
engine waits for the graphics card because of its age (F7).

### Walk through: the lever

```mermaid
sequenceDiagram
  participant input as Input
  participant script as Scripts
  participant physics as Physics
  participant scene as Scene
  participant view as Renderer
  Note over input: 1. lever is pulled
  input->>script: 2. action "lift"
  Note over script: 3. gameplay
  script->>physics: 4. crane turns,<br/>crate is pushed
  physics->>scene: 5. crate is here
  Note over scene: 6. all places,<br/>once
  scene->>view: 7. camera, crane,<br/>crate, lamp
  Note over view: 8. picture
```

1. `kInput`: the key that is bound to the lever has gone down.
2. `kFixedSimulation` has one step in this frame. It is computed with what was
   known before.
3. `kGameplay`: the script of the crane hears the action (F1).
4. It turns the crane, and gives the crate a push. Physics takes this right
   before its next step.
5. `kSceneMutation`: physics writes where the crate is after the step.
6. `kTransformPropagation`: the crane, its hook, the crate and the lamp get
   their places in the world.
7. `kPublishViews`: the application gives the camera, which is where it belongs.
8. The picture shows the crane turned, in the frame in which the key was read.
   The crate follows with the next step.

**When it fails (F9).** In step 3, the module that counts crates for the
application raises an error. Scripts and physics finish the phase. Then the
module is taken out, and step 5 begins. The picture is made, without the number.

### What is not so yet

The code departs from this design in these places:

- **Some examples have all places computed a second time**
  ([#276](https://github.com/abdes/DroidNet/issues/276)). They call
  `Scene::Update` themselves: VortexBasic in each frame, DemoShell and
  RenderScene when they prepare a scene or change its sky.

## Decisions

| #   | Decision                                             | Why                                                                                                     | Rejected                                                                                                                    |
| --- | ---------------------------------------------------- | ------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------- |
| D1  | A fixed order of phases, for all games               | A module that is added later knows what has happened before it                                          | Modules say on whom they depend, and the engine works out an order. Adding a module can then change the order of two others |
| D2  | Places are computed once in each frame, by the loop  | Everybody reads places of the same moment, and the cost does not depend on who asks                     | Compute on demand. The answer then depends on who has had their turn, and the cost on how often somebody asks               |
| D3  | What the server says comes before steps and gameplay | They must work on the corrected world. Then the player's own inputs since that moment are played again  | At the end of the frame. The game would decide on a world that the server has already denied                                |
| D4  | Seeds are given before anybody throws dice           | The same frame gives the same dice, on each computer and in each replay                                 | Everybody has their own dice. A replay then takes another course                                                            |
| D5  | Requests count from the beginning of a frame         | A frame is all paused or all running                                                                    | At once. Half of the modules would have seen the old state                                                                  |
| D6  | Three slots                                          | The engine, the graphics card and the screen each work on their own picture and do not wait for another | Two: a frame that is slightly late makes the next one wait. More: the player sees later what they have done                 |
| D7  | The picture is made from a world that stands still   | Whoever draws needs no locks and can read everything                                                    | Draw while the game goes on. Each value would need a copy or a lock                                                         |

## Limits

- **A frame is as long as all its phases together.** At 60 frames a second there
  are 16.7 ms for everything between the first phase and the last. How long each
  one takes is measured, and is in the frame context of the next frame.
- **A phase that nobody needs costs almost nothing.** Which modules take part is
  worked out when a module comes or goes, not in each frame.

## Reference

Phases are numbered in `PhaseId`, in the order in which they run. A module names
those it takes part in, and has a function for each: `OnInput` for `kInput`, and
so on. `kNetworkReconciliation`, `kRandomSeedManagement`, `kPresent` and
`kBudgetAdapt` are the engine's own, and call no module.

What can be set in the frame context, and until when:

| What             | Until                        | By whom     |
| ---------------- | ---------------------------- | ----------- |
| The scene        | The end of `kFrameStart`     | Application |
| Surfaces, views  | The beginning of `kSnapshot` | Application |
| The keys         | Only in `kInput`             | Engine      |
| Data of a module | The end of `kSnapshot`       | Any module  |
| "This is drawn"  | The beginning of `kPresent`  | Application |
