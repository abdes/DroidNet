# Pause and sessions

- **Purpose:** How a running game is stopped and moved on by single frames, and
  how it is ended and begun again without ending the program.
- **Status:** Built.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A paused harbour stands still and is still drawn, so that one can look around in
it. It can be moved on by one step at a time. A session is one game from its
beginning to its end. When it ends, each module takes back what it has made or
changed for it, and the next session finds the engine as the first one did. All
of this is asked for at any time, and happens between two frames.

## Why

A crate falls through the quay, now and then. To see it, somebody wants to stop
the harbour shortly before, and let it go on step by step. Each step must be the
same as in the running game, however long they look at it in between.

Then they change the crate and want to play from the beginning. If the program
has to start again for this, they wait for the window, the graphics card and the
shaders, forty times a day. If it does not, something of the last game may be
left: a counter that begins with 7, a key that is still down, a ship that nobody
sees. Then they look for a fault that is not in their game.

In scope: what the engine does for pause, steps and sessions. Not in scope, and
who owns it:

- What a session shows, and the buttons for it:
  [runtime host](../runtime/runtime-host.md#4-pause-frame-step-and-play-sessions)
  and [player](../runtime/player.md).
- The commands: [commands](../runtime/commands-and-remote-control.md).

## What happens

| #   | Situation                                  | What happens                                                                     |
| --- | ------------------------------------------ | -------------------------------------------------------------------------------- |
| P1  | The game is paused                         | From the next frame on, nothing in the harbour moves. The picture is still made  |
| P2  | One moves the camera of a tool, or a panel | It works as before. Panels do not live in game time                              |
| P3  | A step is asked for                        | The harbour moves on by one step of the physics, and stands still again          |
| P4  | A step is asked for while the game runs    | It is paused first, then makes the step                                          |
| P5  | 100 steps are asked for, and then to go on | The steps that are left are forgotten. The game runs                             |
| P6  | A key is pressed during the pause          | [Scripts](../scripting/script-events.md#input) do not hear of it, also not later |
| P7  | A key is pressed, and then a step is made  | What reads keys in fixed steps finds it in this step                             |
| P8  | A game with a pause menu                   | The module of the menu goes on. It has said that it wants to                     |
| P9  | A session begins                           | Game time is 0, and each module prepares itself. One can refuse                  |
| P10 | A session ends                             | Modules take back what they made. The program and its window stay                |
| P11 | It is ended before it has begun            | It never begins                                                                  |
| P12 | A second one is begun while one runs       | Refused. The first one has to end before                                         |
| P13 | The program ends during a session          | The session does not end first. The modules [leave](start-and-stop.md#stopping)  |

## The idea

**Pause, step and session are requests. The engine takes them between two
frames, and a frame is of one kind from its first phase to its last.**

- Any thread can ask. The answer to "is it paused?" is what is true now, and not
  what was asked for.
- The engine pauses, not the modules. A module that knows nothing of pause is
  paused.
- For a session, it is the other way round. Only a module knows what it has
  made, so each one cleans up after itself, and the engine calls them in order.

```mermaid
stateDiagram-v2
  [*] --> None
  None --> Running: begin
  Running --> Paused: pause, step
  Paused --> Running: go on
  Paused --> Paused: step
  Running --> None: end
  Paused --> None: end
```

A pause needs no session. An application that never begins one can still be
paused.

## Terms

- **Session**: the time in which one game is played, from its first frame to its
  end.
- **Request**: something that is asked for and has not happened yet.
- **Step**: here a whole frame in which the physics makes exactly one
  [fixed step](time.md#fixed-steps).
- **Edge**: the moment in which a key goes down or up.

## Design

### Parts

| Part                                                             | It decides                                         | It refuses to                        |
| ---------------------------------------------------------------- | -------------------------------------------------- | ------------------------------------ |
| [Engine](../../src/Oxygen/Engine/IAsyncEngine.h)                 | When a request counts, and what a paused frame is  | Know what a session consists of      |
| [Simulation clock](../../src/Oxygen/Core/Time/SimulationClock.h) | That a paused game has no time, and a step has one | Pause by itself                      |
| [Module](../../src/Oxygen/Core/EngineModule.h)                   | What it takes back, and if it goes on in a pause   | Clean up for another one             |
| Host module                                                      | What the session shows                             | Decide when it begins for the others |

What they promise:

- A request counts from the beginning of the next frame: before the time of this
  frame is computed, and before any module has its turn.
- After "go on", no step that was asked for before is made.
- While modules end a session, the scene is still there, whole. Each module can
  still reach its nodes.
- Nothing of a session is left for the next one: no script, no key, no value.
  What stays is what costs time to make and does not change the game, such as
  loaded assets and compiled scripts.

### A paused frame

| Phases                                    | In a pause                  | Why                                                       |
| ----------------------------------------- | --------------------------- | --------------------------------------------------------- |
| `kFrameStart`                             | Run                         | Requests, variables and new scenes must still count       |
| `kInput`                                  | Runs                        | Panels and menus need keys, and a held key must stay held |
| `kNetworkReconciliation`                  | Runs                        | To hear the server is not to play                         |
| `kFixedSimulation`                        | Not once, or once in a step | The physics stands still                                  |
| `kGameplay`                               | Only for modules that go on | This is what a pause stops                                |
| `kSceneMutation`, `kTransformPropagation` | Run                         | Scenes still come and go, and tools move things           |
| `kPublishViews` and all that follow       | Run                         | A paused game is still drawn, and things are still loaded |

The delta of the game is zero, and there are no steps. The delta of real time
goes on (P2). Everybody can see in the frame context that the frame is paused.

### Who goes on

A game must be able to show a menu while it is paused (P8). A module whose
`TicksWhenPaused` is true still has its turn in `kGameplay`. It gets a delta of
the game of zero, and the real one, and has to know what it does with them.

No module of the engine does this today. A script cannot ask for it yet. For
that, a slot of a script would need a mark that whoever builds the scene can
set.

### Keys in a pause

An edge is told in the frame in which it happens, and then forgotten. In a
pause, gameplay does not run, so nobody hears it (P6). Nothing has to be done
for that, and nothing comes in a heap when the game goes on. A key that was
pressed in the pause and is still down afterwards counts as held, not as
pressed.

What asks for keys in fixed steps is different, because there are frames without
a step. For it an edge is kept until a step has seen it. So one can press
"jump", make a step, and see the jump (P7).

How long a key must be held is
[counted in real time](time.md#which-time-for-what), also in a pause.

### One step

A step is a normal frame, in all phases, with three things that are fixed:

- There is exactly one step of the physics.
- The delta of the game is as long as this step, whatever real time has passed.
- [Slow motion](time.md#slow-motion) has no effect.

So it does not matter how long somebody has looked at the crate, or how fast the
computer is. The same ten steps lead to the same place (P3). What was left in
the store of the clock when the game was paused is thrown away.

The delta of real time is what it is. A key that must be held for half a second
is therefore not held for a number of steps.

Who asks for ten steps gets them in ten frames, one after the other. The engine
says how many are still to come.

### Sessions

**It begins** at the start of a frame:

1. Game time goes back to 0, and the pause is over.
2. Each module is told, [in the order of a phase](modules.md#the-order). Whoever
   has to put something back later remembers now how it is. The input, for
   example, notes which actions and contexts there are.
3. The module of the application comes after them, and starts what is to be
   played. Loading takes many frames, and
   [the scene appears](../runtime/scene-instantiation.md) when it is ready.

**A module can refuse** (P9). Then the ones that were told before it are told
that the session has ended, the last one first, and there is no session. The log
names the module.

**It ends** at the start of a frame (P10):

1. Each module is told, in the opposite order. The scene is still shown, and is
   whole:
   - The application calls off what is still loading, and lets go of the scene.
   - The [scripts](../scripting/script-instances.md) end, each with its last
     hook. Then the whole memory of Lua is thrown away and made anew, so that no
     global value is left. The compiled scripts stay.
   - The input takes away the actions and contexts that came during the session,
     and puts back what was active before.
   - The renderer has nothing to do. What it keeps for a view goes with the
     view.
2. Game time goes back to 0, and the pause is over.
3. The frame goes on as any other. In it, the application takes the scene away,
   and with the nodes go their bodies.

Whatever comes into the engine after the beginning belongs to the session. An
application that wants to keep a context of its own adds it before.

The next session can begin when this one has ended (P12). It loads from the
[assets that are still in memory](../content/asset-loader.md).

**The end of the program is not the end of a session** (P13). The modules go,
and take everything with them. To put back what was before would be work for
nobody.

**What is shown before and after a session is up to the application.** The
player shows nothing. A tool could show the scene that somebody works on. For
that, the session would need a cooked copy of it, and the scripts in the scene
of the tool would have to stay asleep. Neither changes anything on this page.

### Walk through: the crate that falls through the quay

```mermaid
sequenceDiagram
  participant user as Somebody
  participant engine as Engine
  participant modules as Modules
  user->>engine: 1. pause
  Note over engine: 2. next frame
  Note over engine: 3. game time<br/>stands still
  engine->>modules: 4. all but steps<br/>and gameplay
  user->>engine: 5. step
  Note over engine: 6. time of<br/>one step
  engine->>modules: 7. all phases,<br/>one step
  Note over modules: 8. crate 2 cm<br/>deeper
```

1. The crate is just above the quay. The frame in which the key is pressed is
   made to its end.
2. The request is taken at the start of the next one.
3. The game has no time any more.
4. The picture is made, again and again. Somebody turns the camera of a tool.
5. A minute later, they ask for a step.
6. The clock gives exactly 16.7 ms, and not a minute.
7. Scripts, physics and gameplay have their turn, once.
8. The crate is 2 cm deeper. It touches the quay, and does not stop. This is the
   step in which it goes wrong.

**When it fails.** They play again. The scene cannot be loaded, because the
crate was not cooked. The session has begun, and the harbour's module is told
that loading has failed. It says so and ends the session itself. All modules
take back what they had begun, and "play" can be pressed again.

## Decisions

| #   | Decision                                          | Why                                                                     | Rejected                                                                                                                                |
| --- | ------------------------------------------------- | ----------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | The loop pauses, not the modules                  | One place. A module that was never tried with a pause still pauses      | Each module looks if the game is paused. One forgotten question breaks the pause                                                        |
| D2  | In a pause, gameplay does not run                 | Scripts do not react to keys                                            | Let it run with a delta of zero, the simplest. The game would still react, so it would not be paused                                    |
| D3  | A module can ask to go on                         | A game needs a pause menu. Unreal, Godot and Unity all allow it         | No exception at all. Each game would invent its own pause                                                                               |
| D4  | Everything is a request, taken between two frames | It can come from any thread, and no frame is half paused                | At once                                                                                                                                 |
| D5  | A step has the length of a step of the physics    | It is the only length that gives the same result each time              | The real time since the last frame. The result would depend on the computer                                                             |
| D6  | Each module cleans up what it has made            | Only it knows what that is                                              | The engine does it. It would have to know all modules                                                                                   |
| D7  | The memory of Lua is made anew after a session    | No script has to think of cleaning up                                   | Keep it. Unity offers this to save time, and [warns of what is left][unity-enter]                                                       |
| D8  | A session is told through functions of the module | Everybody who takes part in one is a module                             | An event that others can listen to. O3DE and Unreal have one, because with them not all are modules. It can come when somebody needs it |
| D9  | The program stays when a session ends             | The next one begins without a new window, new pipelines and new shaders | A new program for each session, the simplest: nothing can be left over, but each start costs seconds                                    |

[unity-enter]:
  https://docs.unity3d.com/6000.6/Documentation/Manual/configurable-enter-play-mode.html

### How other engines do it

**Sessions.** They all have a game that is separate from what is being edited,
and throw it away at the end:

- O3DE starts the game's entities from those of its editor, and tells listeners
  about [both changes][o3de-notify].
- CRYENGINE switches to the game inside its tool, and has [a program of its
  own][cry-launcher] that only plays.
- Unity loads the scene again, and with it, unless told otherwise, all scripts.
- Unreal [copies the world][ue-pie] for the game and destroys the copy.

Oxygen makes the scene of a session from its cooked files, so there is always a
second one. What it adds is the clear end.

**Pause.** Unreal pauses the world, and what wants to go on says so with
`bTickEvenWhenPaused`. In Godot, each node has a `process_mode`. Unity sets the
speed of time to zero; `Update` goes on, and each script has to take the right
delta. All three can move on by one frame.

[o3de-notify]:
  https://docs.o3de.org/docs/api/frameworks/aztoolsframework/class_az_tools_framework_1_1_editor_entity_context_notification
[cry-launcher]:
  https://www.cryengine.com/docs/static/engines/cryengine-5/categories/23756816/pages/25535321
[ue-pie]:
  https://dev.epicgames.com/documentation/unreal-engine/API/Editor/UnrealEd/UEditorEngine/StartPlayInEditorSession

## Limits

- **One session at a time.** The engine has one clock and one scene that is
  shown.
- **What is already on its way is not paused.** The graphics card finishes its
  pictures, and a load goes on.
- **To begin and to end a session takes the time of a frame**, in which all
  modules do their part on the main thread. Loading the scene is not part of it.

## Reference

| Call of the engine                | What it does                                         |
| --------------------------------- | ---------------------------------------------------- |
| `Pause`, `Resume`, `IsPaused`     |                                                      |
| `Step(frames)`, `GetPendingSteps` | More steps are added to those that are still to come |
| `BeginSession`                    | `false` when one runs or was asked for               |
| `EndSession`                      | Nothing, when there is none                          |
| `GetSessionState`                 | None, running or paused                              |

The commands are `ngin.pause`, `ngin.resume`, `ngin.step` and
`ngin.session.end`. The last two answer when the steps have run and the session
has ended. To begin a session, one must know what to play, so
`ngin.session.begin` comes from the application, for example
[the player](../runtime/player.md#control-and-events).
