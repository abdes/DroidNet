# The tick and the frame

- **Purpose:** What happens in a tick of the game and what in a frame of the
  picture, and what modules can rely on in each.
- **Status:** Proposed.
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [Today](#today) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact)

An engine has two rhythms. The tick makes the game: it is always equally long,
and everything that decides the game happens in it, from the rules to the
physics. The frame makes the picture, as often as the machine can. A frame runs
the ticks that are due, then lets the game react to them, and shows the result.
The CPU prepares a picture while the GPU draws the one before. The order of the
phases stays as it is. What changes is that a tick is complete, so that it is
the same on every machine, can be run on a server without a picture, and can be
repeated.

## Why

A tower shoots at a barrel. The bullet appears, flies, hits. The barrel loses
health, bursts, and is gone. The crates on it fall.

**On two machines it must be the same game.** One makes 25 pictures a second and
the other 144. If the hit is noticed once in a picture, the barrel bursts later
on the slow one, and the crates fall elsewhere.

**With several players it must be the same game for all.** The server decides,
and has no picture. A player's own machine runs ahead, and is corrected now and
then. It then goes back to what the server says, and runs the last ticks again,
several of them in one frame. That works only when everything that decides is in
the tick, and when no tick relies on being [the only one](#where-a-game-runs)
that knows the game.

**The picture has other needs.** The camera, the spark and the sound are for
whoever looks at this machine, and should be as fluent as the screen allows.

**And CPU and GPU must both be busy.** Say that preparing a picture takes 13 ms,
and drawing it 10 ms. One after the other, that is 23 ms, and each waits for the
other. When the GPU draws the last picture while the CPU prepares the next, both
fit into the 16.7 ms of a frame. The price is that everything is seen one frame
later.

In scope: the phases of the tick and of the frame, what may be changed in each,
and what a module can rely on. Out of scope, and who owns it:

- How much time a frame has, and how many ticks: [time](../../engine/time.md).
- What a body, a contact or a push is:
  [physics](../../physics/scene-and-simulation.md).
- What scripts write for it:
  [scripts and physics](../../scripting/physics-scripting-api.md).
- Sending, saving and rewinding: networking, which has no design yet. Here is
  what it can rely on: [where a game runs](#where-a-game-runs) and
  [ticks that run again](#running-ticks-again).
- More threads for the work of a frame. What is known is [below](#more-threads).

## What happens

| #   | Situation                                                     | What happens                                                                                                                                                                            |
| --- | ------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | 25, 60 or 144 pictures a second                               | The same shots hit the same barrels in the same tick                                                                                                                                    |
| S2  | A bullet hits a barrel                                        | Scripts are told at the beginning of the next tick. Harm and burst are in this tick                                                                                                     |
| S3  | A tower makes a bullet, with a body and a speed               | It is there in the same tick, and flies in it                                                                                                                                           |
| S4  | A script pushes a crate all the time, as wind does            | One push for each tick. The crate moves the same on every machine                                                                                                                       |
| S5  | A crane takes a crate on the hook, and lets it go             | Node and body are at the same place at each hand-over                                                                                                                                   |
| S6  | A script asks where something is                              | Local place, place in the world and body agree: they are of the end of the last tick                                                                                                    |
| S7  | A barrel bursts, and a spark and a sound go with it           | They come with the picture of this frame. Gameplay is told, after the ticks                                                                                                             |
| S8  | A script moves a lift, with a crate on it                     | In the rules, it is there at the end of the tick, and the crate too                                                                                                                     |
| S9  | A frame has no tick                                           | Gameplay runs. What moves is drawn a little further on, between its last two ticks                                                                                                      |
| S10 | The game is paused                                            | No tick. Gameplay only for modules that [go on in a pause](../../engine/pause-and-sessions.md#who-goes-on), such as a menu. Nodes can come and go in the frame, and the picture is made |
| S11 | The game is moved on by one tick                              | Exactly one tick and one gameplay                                                                                                                                                       |
| S12 | A server has no renderer                                      | It runs the same ticks, with the same places                                                                                                                                            |
| S13 | A module waits for a file while it changes the world          | The others wait for their turn. Loading goes on. The log names the module                                                                                                               |
| S14 | Another machine decides, and disagrees                        | The world is put back, and some ticks run again. A spark that was seen is not made twice, and one that was missed is made                                                               |
| S15 | The GPU is late                                               | The CPU waits before it reads the time and the keys, and takes in what has been loaded meanwhile                                                                                        |
| S16 | Nobody looks at this machine                                  | The ticks come out the same. No rule has asked for a camera, a window or a key                                                                                                          |
| S17 | Two players throw in the same tick, one of them from far away | The rules get both in the same way, each with its player                                                                                                                                |
| S18 | A file is loaded sooner on one machine than on the other      | What decides does not depend on it: it enters the game with the number of a tick                                                                                                        |

## Today

- **The order of the frame is right.** Input, what a server says, ticks,
  gameplay, scene changes, places, picture: the
  [table of phases](../../../src/Oxygen/Core/PhaseRegistry.h) has it.
- **A tick is one phase**, `kFixedSimulation`. Scripts have their turn in it,
  and then [physics](../../../src/Oxygen/PhysicsModule/PhysicsModule.cpp) steps,
  because its priority is lower.
- **The rest of the tick is in the frame.** Physics writes places and contacts
  in `kSceneMutation`, once in a frame and after gameplay. Nodes can be made and
  removed there only. So a hit can be answered three frames later.
- **Physics hears of moved nodes** from the
  [observers of the scene](../../../src/Oxygen/Scene/Scene.h), after gameplay
  and scene mutation. A lift that a script moves in its hook for a tick waits
  for the next frame.
- **Places in the world are computed once in a frame**, by the
  [renderer](../../../src/Oxygen/Vortex/Renderer.cpp). In the second tick of a
  frame they are old, and without a renderer there are none.
- **Modules are interleaved when one of them waits**, in all phases but a few
  ([module manager](../../../src/Oxygen/Engine/ModuleManager.cpp)). The module
  of the editor waits for loading in `kSceneMutation`, and its own comment says
  that no other edit reaches the scene meanwhile. That is not so.
- **Seeds would be given once in a frame.** `kRandomSeedManagement` has no work
  yet.
- **Nothing is drawn between two ticks.** The clock knows the part of a tick
  that is left.
- **CPU and GPU overlap already**, with
  [three slots](../../../src/Oxygen/Core/Types/Frame.h). The main thread blocks
  when its slot is not free yet.

Much of what is needed is there. Keys that were pressed
[wait for the next tick](../../../src/Oxygen/Scripting/Input/ActionEdges.h), and
only one tick sees them. The update of the scene can run several times in a
frame: it looks only at what has changed, and the renderer compares
[revisions](../../../src/Oxygen/Vortex/ScenePrep/SceneStages.cpp). Jolt can save
and restore its state.

## The idea

**What decides the game is in the tick. What shows it is in the frame.**

```mermaid
flowchart LR
  start["Input,<br/>server"] --> rules
  subgraph tick["Tick, as many as are due"]
    rules["Rules"] --> nodes["Nodes come<br/>and go"]
    nodes --> physics["Physics"]
  end
  physics --> play["Gameplay"]
  play --> places["Places"]
  places --> draw["Picture"]
```

From this follows:

- **A tick begins and ends with a finished world.** So nobody has to know how
  many of them a frame has.
- **A phase is a sync point.** What the next one needs is complete: a snapshot
  that nobody changes any more. Between two of them there is work on the main
  thread, one piece after the other, and coroutines, so that the thread does
  something else while a piece waits. What only computes can go to other
  threads.
- **The frame never changes what a tick has decided.** What it orders reaches
  the next one, and only on this machine.
- **A tick does not know where it runs.** It can be the only one, that of a
  server, or a repetition.

### Which picture a frame works for

A frame is a stretch of time, and not a picture. Each column is a frame:

```mermaid
flowchart LR
  subgraph cpu["CPU"]
    c0["In frame n-1:<br/>prepares n-1"] -->|world n-1| c1["In frame n:<br/>prepares n"]
    c1 -->|world n| c2["In frame n+1:<br/>prepares n+1"]
  end
  subgraph gpu["GPU"]
    g0["In frame n-1:<br/>draws n-2"] ~~~ g1["In frame n:<br/>draws n-1"]
    g1 ~~~ g2["In frame n+1:<br/>draws n"]
  end
  c0 -->|commands| g1
  c1 -->|commands| g2
  g0 -->|results| c1
  g1 -->|results| c2
```

CPU and GPU never work on the same picture at the same time. What the GPU reads
has
[one writer, who does not touch it meanwhile](../../vortex/gpu-scene/README.md#the-idea).
What the GPU finds out comes a frame later at the earliest, and the CPU does not
wait for it.

## Terms

- **Tick**: a piece of the game that is always equally long, usually 1/60 s. The
  code and other documents also call it a _fixed step_.
- **Step**: what the physics computes in a tick.
- **Frame**: the time from the beginning of one picture to that of the next, for
  the CPU.
- **Rules**: code that decides the game. It runs in the tick.
- **Show**: code for those who look at this machine, who can be nobody, one or
  several: camera, sound, effects, panels. It runs in the frame.
- **World**: nodes and bodies, with their places.
- **Order**: what somebody wants from the next step: a push, a body, another
  place for the lift.
- **Drawn place**: where a thing is in the picture.
- **To suspend**: a coroutine waits, and its thread does something else. **To
  block**: the thread waits. Coroutines are not parallel work.

## Design

### Parts

| Part                                                                | It decides                                     | It refuses to                          |
| ------------------------------------------------------------------- | ---------------------------------------------- | -------------------------------------- |
| [Engine loop](../../../src/Oxygen/Engine/AsyncEngine.cpp)           | When a tick and a frame begin, and the phases  | Know what a module does                |
| [Table of phases](../../../src/Oxygen/Core/PhaseRegistry.h)         | The order, the rhythm, and how turns are given | Say anything that the loop does not do |
| [Module manager](../../../src/Oxygen/Engine/ModuleManager.cpp)      | Whose turn it is                               | Give the world to two modules at once  |
| [Scene](../../../src/Oxygen/Scene/Scene.h)                          | Places, and who is told of changes             | Know what a tick is                    |
| [Physics module](../../../src/Oxygen/PhysicsModule/PhysicsModule.h) | What a step takes, and what comes out of it    | Keep a result beyond the next rules    |
| [Scripts](../../../src/Oxygen/Scripting/Module/ScriptingModule.h)   | Which hook and which listener is called        | Tell a rule of something in the frame  |

What they promise:

- **The loop** has one function for a tick. A frame, a server and a repetition
  use it, and there is no other way to run one.
- **At the beginning of each phase**, all of what the phases before it have made
  is there, and everybody who watches the scene has been told.
- **At the end of a tick**, the local place, the place in the world and the body
  of each thing agree.
- **A module** has the world for its whole turn, also while it waits.

### Where a game runs

**Nothing in the tick assumes that the game is only here.** It can be decided on
this machine, on another, or a part on each. A game for one player is the case
in which all of it is here, and has no way of its own.

**A tick has one entrance.** What comes from outside enters the game at the
beginning of a tick, and belongs to its number. Then it can be kept, sent, and
given to the same tick again:

| From outside                     | What the tick gets                                          | It never relies on                       |
| -------------------------------- | ----------------------------------------------------------- | ---------------------------------------- |
| What players do                  | Actions, each with its player                               | A keyboard here, or one player only      |
| What another machine has decided | The world after a tick, or a part of it                     | Being the one that decides               |
| Something is loaded              | The number of the tick from which it counts                 | How fast this disk is                    |
| Time                             | The number of the tick. A tick is always equally long       | A clock, or how many ticks have run here |
| Dice                             | A seed, from that of the session and the number of the tick | Dice that the show throws too            |

**A tick does not begin without what it needs.** If something counts from tick
300 and is not loaded here by then, this machine waits with tick 300, and
catches up afterwards. Whoever decides the game names a tick only for what is
loaded there, so it never waits for others.

**A tick has one exit.** All that the next one needs is in what it leaves, and
can be saved:

- nodes, with their places and settings;
- bodies, with their speeds, who sleeps, and who touches whom;
- contacts that the rules have not been told yet;
- the declared state of scripts, and which of them have begun;
- messages that a later tick will hear.

A module that keeps something else from one tick to the next, and decides by it,
breaks this.

**Rules do not ask the show.** Camera, window, mouse and drawn places are those
of this machine. Where a player aims is part of what the player does, and enters
as such.

**A pause, slow motion and lost time belong to the session.** Whoever decides
the game decides them. The loop is told how many ticks are due, and does not ask
why. So a menu can be open while the ticks go on, and a machine that has
[lost time](../../engine/time.md#too-much-time) can be told the number at which
it goes on.

### The tick

| Phase                   |       | Who works in it                                                                                                               |
| ----------------------- | ----- | ----------------------------------------------------------------------------------------------------------------------------- |
| `kRandomSeedManagement` | moved | Everybody who throws dice gets their seed. It comes from the seed of the session and the number of the tick                   |
| `kFixedSimulation`      |       | **The rules.** Scripts are told the contacts of the last step, then have their hook. All can change but which nodes there are |
| `kFixedSceneMutation`   | new   | **Nodes come and go**, with their bodies and scripts                                                                          |
| `kPhysicsStep`          | new   | **Physics** takes the orders, steps, and writes what came out                                                                 |

After `kPhysicsStep`, the loop has the places in the world computed. Then the
tick is over.

**Physics has a phase of its own.** So everything that the rules have ordered is
complete when the step begins, whoever has waited for what. And since no step is
computed in the rules, a script may give all orders there, and ask everything.

**Nodes come and go in a phase of their own**, as in the frame. Rules walk
through lists of nodes, and nobody takes one out of them meanwhile. The bullet
that the rules have decided to fire is made right after them, and the step
already moves it (S3).

**After the step, node and body agree.** Physics writes the local place of the
node for each body that has moved. It does so too for a body at rest whose
parents have moved, because
[what the simulation moves keeps its own place](../../physics/scene-and-simulation.md#parents-and-children)
([#181](https://github.com/abdes/DroidNet/issues/181)).

**Contacts are kept from a step to the next rules**, in their order. All scripts
are told of them there, and then they are dropped. The end of a contact with a
body that is removed is noted at once by the physics module itself, and does not
need a step.

### The frame

| Phase                     | Who works in it                                                                                               |
| ------------------------- | ------------------------------------------------------------------------------------------------------------- |
| `kFrameStart`             | The slot of the GPU is waited for, then time, requests, commands. A new scene is shown                        |
| `kInput`                  | Keys and mouse of this machine become actions of its players                                                  |
| `kNetworkReconciliation`  | What other machines say, and [ticks that run again](#running-ticks-again)                                     |
| **The ticks**             | As many as are due: none, one or several                                                                      |
| `kGameplay`               | **The show.** It sees the world after the last tick                                                           |
| `kSceneMutation`          | Nodes of the show come and go. Physics has no turn here any more                                              |
| `kTransformPropagation`   | The loop has the places computed, and all drawn ones for the renderer. Then nobody changes the world any more |
| `kPublishViews` and after | As it is, but for three things                                                                                |

The three things: the renderer computes no places any more. It has no turn in
`kPreRender`, where the module manager has a special case for it. And
`kPostParallel` cannot change the game, because the places are computed.

**Gameplay may do what it does today**, and scripts that are written for it
still run. What it orders counts from the next tick, and changes the game on
this machine only. No other machine knows of it, and it is lost when the world
is put back. So it is right for the show, and for a game that never leaves this
machine. The engine itself never decides anything there.

**A camera follows in gameplay.** The ticks are over, and it reads where the
crate is [drawn](#drawn-places).

**A lift that is moved in gameplay** arrives with the last tick of the next
frame that has one, moving equally far in each. In the rules, it arrives in the
same tick (S8). The physics module knows which of the two it was by the phase
after which the scene has told it.

### What the registry of phases says

The [registry](../../../src/Oxygen/Core/PhaseRegistry.h) keeps what is known
about each phase: its name and description, its execution class, what may be
changed in it, and the barrier that follows. It is there for people and for
tools, which can check code by it, or write code and documents from it. This
design adds how often a phase runs, and how modules have their turns. The module
manager gives the turns by it, so it cannot say anything else than what happens:

| What   | Values                                | Meaning                                                                           |
| ------ | ------------------------------------- | --------------------------------------------------------------------------------- |
| Rhythm | Tick, frame                           | How often it runs                                                                 |
| Turns  | One by one, side by side, engine only | Whether others go on while a module waits, and whether modules have a turn at all |

**One by one** is for all phases that may change the game. The module manager
waits for one module before it begins the next (S13). A module that waits holds
up the frame, and nobody finds a world that is half changed. The tasks of the
loop go on, such as loading and windows. They leave results, and do not touch
the world.

- A turn does not wait for something that only another module does in the same
  phase. It would wait for ever.
- Whoever needs a file starts a task, and takes the result in a later turn. To
  wait is for the moments in which the picture may stand still, such as an
  exchange of content.

**Side by side** is for phases in which the world is only read. While one module
waits, the others go on.

Modules say with the [list of phases](../../../src/Oxygen/Core/Phase.h) when
they want their turn. They need nothing of the registry for it.

### Places

| When                       | What is computed                 | For whom                    |
| -------------------------- | -------------------------------- | --------------------------- |
| At the end of each tick    | The places in the world          | The next tick, and gameplay |
| In `kTransformPropagation` | What the frame has changed since | The picture                 |

Each time, the scene looks only at what has changed, and then tells its
observers. They are also told after each phase that has changed the game, so
that physics knows of a lift before it steps. Of what it has written itself
after a step, physics takes no note. This is a part of the loop, and no module
any more.

Nobody else computes places, and there is no way to ask for it. This is
[D2 of the frame](../../engine/frame.md#decisions), with one more point in time.

### Drawn places

**What is moved in the tick is drawn between its places after the last two
ticks. What is moved in the frame is drawn where it is.** This holds for
whatever moves it, a body or a rule, so nobody has to switch anything on: a bot
that walks by a script goes as evenly as a crate that falls. In this design:

- The scene remembers where a node was, as seen from its parent, before the tick
  moved it, and the loop tells it how much of a tick is left. So such a node is
  drawn further on in a frame without a tick (S9), and stands still in a pause.
- What hangs below such a node is drawn with it. A camera that hangs below a
  character and is turned in the frame does both: it goes along evenly, and
  turns at once.
- **Nothing glides in from somewhere.** A new node, one that was teleported and
  one that has another parent are drawn where they are.
- It is seen up to one tick late, 17 ms at most.
- **Whoever asks for a drawn place gets the one of this picture**, also in
  gameplay. It is worked out in the call, from the last two places, the part of
  the tick and the local places up to the root, and is not the one of the last
  frame. So a camera that follows does not lag. `kTransformPropagation` works it
  out for all nodes that need it, for the renderer.
- The renderer reads the drawn places. All else reads where things are.

**Nothing in the tick needs this.** It is there for the eye only.

### Scripts

| Hook or listener                          | Runs in                           | For                       |
| ----------------------------------------- | --------------------------------- | ------------------------- |
| `on_start`                                | The rules, before the other hooks | To begin                  |
| `on_touched`, `on_entered` and their ends | The rules, before the hook        | What a hit does           |
| `on_fixed_simulation`                     | The rules                         | All that decides the game |
| `on_fixed_scene_mutation`, new            | `kFixedSceneMutation`             | Bullets, and what is gone |
| `on_gameplay`                             | `kGameplay`                       | Camera, sound, effects    |
| `on_scene_mutation`                       | `kSceneMutation`                  | Nodes for effects         |

- **`on_start` is in the rules**, in the first tick from which the script
  [counts](#where-a-game-runs). A script has no other hook before it. So a
  script that only shows something, such as a spark, also begins with the first
  tick after it was made: 17 ms later at most, and after a pause. One rule for
  all is worth more than these 17 ms.
- **From the rules to the show** goes a message:
  `self:say("burst", {}, { phase = "gameplay" })`. The
  [phase of a message](../../scripting/script-events.md#when-an-event-is-heard)
  is there already. Without it, the rules hear it, in the same tick. Such a
  message has only what the script has
  [declared](../../scripting/script-declarations.md), and so can also be told on
  a machine that has not run this rule.
- **A script asks an action what was done**, and not a key or a machine. So the
  engine can answer with what the player of this script has done, wherever that
  player is.
- **The [state](../../scripting/script-declarations.md#state) that a script
  declares** is what others see of it, and what can be saved and put back. What
  a script keeps in `self` beside it is not put back when ticks run again, so a
  rule does not decide by it.

### Running ticks again

Sending and rewinding are not built here. The tick is made so that they can be:

- What enters it has the number of its tick, and can be kept and given again.
- What it leaves is [listed above](#where-a-game-runs), so that it can be saved
  and put back. Jolt has `SaveState` and `RestoreState` for its part. What
  stands beside it has to be saved with it: the contacts that
  [`JoltWorld`](../../../src/Oxygen/Physics/Jolt/JoltWorld.cpp) counts, and what
  the [physics module](../../../src/Oxygen/PhysicsModule/PhysicsModule.h) keeps
  for the next tick.
- A message for the show can be told from all others: by its tick, its sender,
  its name, and whether it is the first or the second of this name. When the
  tick runs again, a message that was heard is not heard again, and a new one is
  (S14).
- The drawn places follow from the last two ticks, also when these have run
  again. To hide the jump is for the show.

In `kNetworkReconciliation`, the world is put back to a tick that another
machine has confirmed, and the loop runs its function for a tick as often as
needed.

### The beginning of a frame

The loop waits for the slot of the GPU, and suspends meanwhile. Then it takes
the time and the keys, so that they are new (S15). For this,
`Graphics::BeginFrame` is
[cut in two](../../../src/Oxygen/Graphics/Common/Graphics.cpp): to wait, and to
free what the slot has held. An event of the operating system can be waited for
by a coroutine, as a [test of OxCo](../../../src/Oxygen/OxCo/test/Asio_test.cpp)
does.

### More threads

This design runs on the threads of today: one main thread, those of Jolt inside
a step, and those that load. The input of each phase is complete, so work that
only computes can be shared out later without changing the phases. What stands
in the way:

| Work                  | What is missing                                                                                                               |
| --------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| One pool for all      | Only the main thread can give work to [our pool](../../../src/Oxygen/OxCo/ThreadPool.h). Jolt gives work from its own threads |
| Places in the world   | The [update](../../../src/Oxygen/Scene/Scene_update.cpp) has one list and one set of counters for the whole scene             |
| Recording for the GPU | State that all views share: [VX-RECORD-01](../../../ROADMAP.md#vx-record-01)                                                  |

### Walk through: the barrel

At 25 pictures a second. The frame has three ticks.

```mermaid
sequenceDiagram
  participant engine as Loop
  participant script as Scripts
  participant physics as Physics
  participant show as Show
  engine->>script: 1. tick 101: rules
  Note over script: fire
  script->>physics: 2. bullet, speed
  Note over physics: 3. it flies,<br/>and hits
  engine->>script: 4. tick 102: touched
  Note over script: health is 0
  script->>physics: 5. barrel is gone
  Note over physics: 6. crates fall
  engine->>physics: 7. tick 103
  engine->>show: 8. gameplay
  Note over show: spark, sound
```

1. The tower has a target, and decides to fire.
2. The bullet is made in the scene mutation of this tick, with its body.
3. The step moves it. It touches the barrel.
4. In the next tick, the barrel is told first. It takes the harm from its
   health, and says for gameplay that it bursts.
5. It is removed, with its body.
6. The crates on it wake up. They fall in this step already.
7. The third tick.
8. Gameplay hears of the burst. The spark and the sound come with this picture.

At 144 pictures a second, the same three ticks are spread over seven frames. The
crates fall in tick 102 there, too.

**When it fails (S13).** In step 1, a module of the application waits for a
file. Scripts have had their turn, and the next module does not begin. A ship is
being loaded meanwhile. After 40 ms, the tick goes on. The picture is late, the
log names the module, and tick 101 comes out as on every other machine. The ship
enters the game at the beginning of a later tick.

## Decisions

**D1. Everything that decides the game is in the tick.** _Rejected:_ in
gameplay, as most scripts do today. It is simpler to begin with, since there is
one hook. But the game then depends on the number of pictures, and cannot be
repeated.

**D2. The ticks come before gameplay, as today.** Gameplay shows what the ticks
have done, in the same frame. _Rejected:_ gameplay first, so that its orders are
in the ticks of the same frame. What decides does not give its orders there any
more, and a camera would need a phase of its own to follow.

**D3. The tick has phases of its own.** _Rejected:_ one phase, and priorities,
as today. It works until a module waits, and there is no point at which nodes
can come and go.

**D4. Contacts are told to the rules, and once.** Who wants to show one is told
by the rules. _Rejected:_ to gameplay too. In a frame with three ticks it would
hear of a contact that is over, and a tick that runs again would tell it twice.

**D5. Places in the world are computed after each tick.** _Rejected:_ once in a
frame. Rules that ask for them would get another answer at 25 pictures than
at 144.

**D6. Modules that change the world take turns, also when one waits.**
_Rejected:_ let the others go on. A module that comes back finds another world.
_Rejected:_ forbid them to wait. The editor could not exchange content.

**D7. The CPU prepares a picture while the GPU draws the one before.**
_Rejected:_ both in one frame. There is less delay, and one of them always
waits.

**D8. Scripts choose the tick or the frame by the hook.** _Rejected:_ a setting
for each script. Most things have both: a barrel has rules, and a spark.

**D9. A tick does not know where it runs.** All from outside enters by one way,
and has the number of the tick. _Rejected:_ write the tick for a game on one
machine, and widen it when networking comes. Each module and each script would
have got used to asking the keyboard, the camera or the clock, and all would
have to be written again. _Rejected:_ design networking now. What it sends, and
to whom, changes nothing in the tick.

## Limits

- **A hit is answered one tick later**, 17 ms, on every machine.
- **A frame with three ticks computes places four times**, each time only what
  has changed. With 4,000 crates that all move, one time takes
  [0.7 ms](../../../src/Oxygen/Vortex/Benchmarks/results.md#the-harbour-in-the-player),
  and 3 µs when nothing moves.
- **The same tick on two kinds of processors** can come out differently in the
  last digits. A server that corrects its players does not mind. A game that
  only sends keys would.
- **Characters** still move at once, when they are told to, and not in the step.
  Their [proposal](../player-character/README.md) moves them into the tick.
- **The main thread still blocks** during a step, where it helps Jolt, in
  `Present` with vsync, when the CPU is ahead of the screen, and for the last
  0.2 ms before a picture,
  [when their number is limited](../../engine/time.md#how-fast-frames-follow-each-other).

Three choices are for numbers. None of them changes a phase or the API:

| Question                                | First choice                                           | The alternative wins when                                                |
| --------------------------------------- | ------------------------------------------------------ | ------------------------------------------------------------------------ |
| Where does the scene keep drawn places? | Only for nodes where they differ, in a list of its own | Two places for every node are faster when 4,000 move                     |
| Does the step leave the main thread?    | No, it helps                                           | More than 1 ms of other work waits during the steps of a usual frame     |
| How many pictures may the CPU be ahead? | Two                                                    | With one, the GPU does not wait more. Keys are then seen a frame earlier |

## Proof

| #        | Given, when, then                                                                                                                                                                                                                          |
| -------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| S1       | The barrel of the walk through, at 25, 60 and 144 pictures a second. After each tick, all bodies are at the same places, bit for bit                                                                                                       |
| S2       | Two crates hit each other in the second of three ticks. Both are told once, in the third, before any hook                                                                                                                                  |
| S3       | A bullet is made and thrown in a tick. At its end, it has moved                                                                                                                                                                            |
| S4       | Wind pushes a crate for one second. It is at the same place at 25 and at 144 pictures                                                                                                                                                      |
| S5, S6   | A crate is handed over and back, on a node with a parent that is turned. After each tick, node, world and body agree. The same for one that sleeps while its parent is moved                                                               |
| S7       | A message for gameplay, sent in the first of three ticks, is heard once, in the gameplay of this frame                                                                                                                                     |
| S8       | A lift with a crate is moved in each tick. After each, the lift is where it was sent, and the crate lies on it                                                                                                                             |
| S9       | In frames without a tick, the drawn distance of lift and crate stays the same, and both go on evenly. A camera that follows the crate in gameplay has the same distance to it in each picture                                              |
| S10, S11 | Paused, a node is added: it has a place in the world. One tick is asked for: each hook of the tick has run once, and gameplay once                                                                                                         |
| S12, S16 | An engine without a renderer, without input devices and without a turn for gameplay runs S1 with the same result                                                                                                                           |
| S13      | A module suspends in the middle of a change. No other module has had a turn when it goes on, and a task of the loop has                                                                                                                    |
| S14      | With networking, which saves a world and puts it back. Here only its ground: the same 600 ticks run twice from the beginning, with the same actions and the same seed. Bodies, declared state, contacts and dice are the same, bit for bit |
| S15      | The slot is given back after 30 ms. A task of the loop has run meanwhile, and the time of the frame is that after the wait                                                                                                                 |
| S17      | Actions of two players are given to a tick by the test, and none by a device. Both throw                                                                                                                                                   |
| S18      | The same script is ready after 1 ms and after 100 ms, and counts from the same tick. S1 comes out the same                                                                                                                                 |

The tests run the real loop with a scene, scripts and the simulation, and need
no GPU. Whether it is fast enough is
[measured with a trial](../../../plan/RT-09-tick-and-frame.md#s1), before the
rest is built.

## Impact

- **[The frame](../../engine/frame.md)**: the tick, and places after each. Its
  order stays.
- **[Modules](../../engine/modules.md)** and
  [execution model](../../engine/execution-model.md): turns one by one.
- **[Scene and simulation](../../physics/scene-and-simulation.md)**: its table
  of one frame.
- **[Contact](../../physics/contact-and-queries.md)**: told at the beginning of
  the next tick, and not of gameplay.
- **[Scripts](../../scripting/script-instances.md)**: `on_start` moves, and
  `on_fixed_scene_mutation` is new. Nodes can be made and removed in one more
  phase, and bodies wherever a node can be moved.
- **[Input](../../scripting/input-scripting-api.md)**: a tick gets actions with
  their player. Today there is one player, and an action is that of the devices
  here. The [loop](../../../src/Oxygen/Engine/AsyncEngine.cpp) also stops
  without an input system, which a server does not have (S16).
- **Code**: the table of phases, the loop, the module manager, physics, scripts,
  the scene for drawn places, the renderer, and the graphics layer for the wait.
  Only physics and scripts take part in `kFixedSimulation` today.
- **Deleted**: `SceneObserverSyncModule`, the turn of physics in
  `kSceneMutation` and the special case for the renderer in `kPreRender`.
- **Content** does not change.
