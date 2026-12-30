# Player

- **Purpose:** How the player runs one cooked scene as a game would, lets it be
  stopped and played again, and tells others how it goes.
- **Status:** Built.
- **Reviewed:** 2026-12-28

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

The player is a program that plays game content, in one or more play sessions,
and that another program can control from outside. It starts with a launch file,
which describes the content to play and how the player is set up. For the
engine, it is a game module like any other. For whoever launches it, it is a
[remote control](remote-control.md) server, which plays and controls the engine
with its commands and its console.

It shows a scene through its own camera, with its scripts and its input. It adds
nothing and corrects nothing. What is wrong with the scene can be seen in it. It
stays open when a scene cannot be shown or has been stopped, and "play" reads
everything again. So one player serves a whole day of trying things out, by hand
or [from another program](remote-control.md).

## Why

Somebody has built a harbour in a tool. There, everything looks fine. But a tool
has its own camera, its own light, and shows a scene also when half of it is
missing. Is it still fine when it is played?

So it has to be tried out, fifty times a day. A program that starts for it each
time needs seconds, and closes its window over and over. If the scene has a
mistake, it is gone before one can read why.

## What happens

| #   | Situation                                                      | What happens                                                                           |
| --- | -------------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| L1  | The player starts with a launch file                           | A window opens, says "Loading", and then shows the scene                               |
| L2  | The launch file is wrong                                       | No window. The program ends and names the file, the value and the rule                 |
| L3  | The content is missing, damaged or too old                     | The window says what is wrong, and stays. "Play" tries again                           |
| L4  | The scene does not exist, or it or its physics cannot be built | The same                                                                               |
| L5  | Something small is missing, such as the starting camera        | It is played. The [issues](scene-instantiation.md) are in the answer and in the events |
| L6  | Somebody clicks "stop"                                         | The harbour disappears, the window says "Stopped"                                      |
| L7  | The content is cooked again, then "play"                       | The new content is shown                                                               |
| L8  | "Stop" comes while the scene is still loading                  | The loading is called off. "Play" is told that the session ended                       |
| L9  | "Play" comes while a game runs                                 | It is refused, with the reason                                                         |
| L10 | A script switches to another camera                            | The view follows, as a cut                                                             |
| L11 | A script has a mistake                                         | The rest goes on. The mistake is an event, with file and line                          |
| L12 | A script or a person ends the program                          | It ends, with the exit code 0                                                          |

## The idea

**The launch file says what to play. Each "play" reads it again and begins from
nothing.**

```mermaid
stateDiagram-v2
  direction LR
  [*] --> Loading: start
  Loading --> Playing: scene is there
  Loading --> Failed: something is wrong
  Loading --> Stopped: stop
  Playing --> Stopped: stop
  Failed --> Loading: play
  Stopped --> Loading: play
```

- What the player shows does not depend on what was played before, or on what
  was set yesterday. Whoever has the file sees the same harbour.
- To start the player and to click "play" are the same thing. There is no second
  way to load a scene, which could behave differently.
- A failure is a state like any other, and not an end.

## Terms

- **Game content**: what is mounted, and the scene that is played.
- **Launch file**: describes the game content, and how the player is set up: its
  window, its remote control, and folders with scripts.
- **Play session**, or session: one game, from "play" to its end, as the
  [engine](../engine/pause-and-sessions.md#sessions) knows it.
- **Launcher**: a program that starts the player and drives it. Its connection
  is a session of the [remote control](remote-control.md), and has nothing to do
  with a play session: launchers come and go while a game runs.
- **Outcome**: what becomes of a "play": the scene and its camera, or the reason
  why not.

## Design

### Parts

| Part                                                          | It decides                                            | It refuses to                                 |
| ------------------------------------------------------------- | ----------------------------------------------------- | --------------------------------------------- |
| [Launch file](../../src/Oxygen/Player/LaunchFile.h)           | What is to be played, and if the file is right        | Guess what is missing                         |
| [Play session](../../src/Oxygen/Player/PlaySession.h)         | How one game goes, from "play" to its end             | Improve a scene, know of windows or launchers |
| [Player module](../../src/Oxygen/Player/PlayerModule.h)       | When a session begins, is shown and ends              | Load a scene, know who listens                |
| [Protocol](../../src/Oxygen/Player/Protocol/PlayerProtocol.h) | How it is told to other programs                      | Decide anything about the game                |
| [Host](host.md)                                               | Window, views, start and end                          | Know what a scene is                          |
| [Scene instantiation](scene-instantiation.md)                 | What is in the scene, and which camera it starts with | Show it                                       |

What they promise:

- Each "play" has one outcome, whatever comes in between.
- After a session, nothing of it is left: no node, no script, no input context.
- What has failed can be read: in the window, in the log, in the answer and in
  the events, in the same words.

### Playing

"Play" is the command `ngin.session.begin`. The strip gives it, the console, and
a launcher. The player gives it to itself when it starts. Then:

1. The launch file is read again. A launcher that has cooked into a new folder
   has written this folder into it.
2. The engine [begins a session](../engine/pause-and-sessions.md#sessions).
3. The content is mounted: all of it, or nothing. What was mounted before is
   replaced, so nothing old can be seen (L7).
4. The scene is loaded and [built](scene-instantiation.md), behind the
   [stage](host.md#the-stage), and its physics is loaded. The window says
   "Loading".
5. At the start of a frame, its
   [physics is started](../physics/scene-and-simulation.md#beginning-and-end),
   and it is shown.
6. "Play" gets its answer, with the name of the camera.

Steps 3 to 5 are one task, a [coroutine](../engine/coroutines.md) that takes
many frames. Meanwhile the window, the console and all commands go on.

What the scene names stays loaded until the session ends, even if no script has
used it yet. A player who opens the menu for the first time after an hour finds
it there.

### Levels

A launch file can name more scenes, in the order in which they are played. The
giant on the island falls, and its script says that the level is won. The next
scene comes. It may be a level, or a cutscene with golden letters and fireworks:
the player does not know the difference, and a cutscene is won when it has been
seen. An agent gives the command `ngin.level.next`.

**There is one rule: the next scene is loaded behind the one that is shown, and
then takes its place**, at the start of a frame. Until then, the scene that is
shown lives on.

A large city takes a while. So its level can name a **loading screen**: a small
scene that is played while the large one is loaded. It is a scene like all
others, with a camera, a picture that fills the window, and scripts that let
sparks fly. The player goes to it by the same rule, and from there to the city
by the same rule. All that it adds is a bar at the lower edge. The bar has its
number from the [asset loader](../content/asset-loader.md): how many files of
the city are there, out of those that are known by now. The rest of the way is
to build the scene and to compile its scripts. A loading screen stays for 2.5
seconds at least, because one that only flashes looks like a fault.

```mermaid
sequenceDiagram
  participant shown as Shown
  participant player as Player
  participant behind as Behind it
  shown->>player: 1. won
  player->>behind: 2. load the loading screen
  behind-->>shown: 3. swap
  player->>behind: 4. load the city
  behind-->>player: 5. how far it is
  behind-->>shown: 6. swap
```

The launch file is read again when a level is won, so a level that has come
meanwhile is found. The same scene can be in a game more than once, because the
player knows how far somebody is, and not only where. A script ends with its
scene. What the next level needs, such as the gold that is left, it hands over
when it says that the level is won.

For who plays, all of it is one game, and so it is one
[recording](../../src/Oxygen/Replay/README.md), the loading screen included.
When it is watched, the player goes on after the tick in which the game did so
then. Whoever takes over, also on a loading screen, is on the same way as
before. "Restart" plays the present scene anew, with what it got from the one
before. "Restart", "stop" and "play" begin a new recording.

### Stopping

"Stop" ends the session, not the program. The scene stays until all modules have
said goodbye to it. Then the stage is empty, and the window says "Stopped".

If the scene is still loading, the task is called off (L8). It stops where it
was waiting. What it had begun is thrown away, and a file that arrives late
finds nobody who is interested in it. This is also true when "stop" comes so
early that the session has not even begun: "play" is told that it did not.

The view keeps its size and its textures, for the next scene. Its history ends:
the new harbour does not begin with the exposure of the old one.

### What it shows

The view goes through the camera that is active in the scene, in each frame
anew. A script that moves it, or
[chooses another one](../content/scene-asset.md), moves the view (L10). A camera
with a fixed shape keeps it, with bars at the sides. There is no free camera, no
other light and no exposure of its own.

When a script writes to the log or fails, it goes on as in every other program
that [runs scripts](../scripting/script-diagnostics.md) (L11). With source
folders in the launch file, scripts can lie outside of the content, and are
[read again](../scripting/reloading-scripts.md) when they change.

### Telling others

A launcher wants to know more than a person sees. So the player publishes
[events](remote-control.md#following): what becomes of a session, the mistakes
in scripts, how fast it runs, and what the graphics card does.

The answer to "play" is the outcome. The events say the same to everybody else.
They always come in this order: a session has started, its scene is there or has
failed, it has ended. A launcher that sees the end can play again.

What is told and how it travels are two things. The player says that a session
has started, plays, or has failed because of this. Its protocol writes that down
as the schema has it, and the remote control carries it. So another way to reach
the player changes nothing in how it plays.

When the content is refused, there is a code for each reason, and for a
[patch](../content/patch-resolution.md) also what it was missing. So a tool can
say "cook again" instead of showing a text that it does not understand.

### Walk through: cooked again

```mermaid
sequenceDiagram
  participant launcher as Launcher
  participant player as Player
  participant task as Loading task
  participant stage as Stage
  launcher->>player: 1. stop
  Note over launcher: 2. cooks,<br/>writes the file
  launcher->>player: 3. play
  Note over player: 4. reads the file
  player->>task: 5. begin
  Note over task: 6. mounts, loads,<br/>builds
  task->>stage: 7. the new harbour
  player-->>launcher: 8. playing, camera "quay"
```

1. The harbour disappears. The window stays where the person has put it.
2. The crane is a little higher now.
3. The launcher asks, and waits for the answer.
4. The mounts and the scene come from the file, and nothing from before.
5. A session begins.
6. The window says "Loading". It can be moved, and "stop" would work.
7. The harbour is finished, and is shown in the next frame.
8. The launcher knows that it can be seen.

**When it fails (L3).** In step 2 the cook was called off, and the folder is
empty. Step 6 finds this out before anything is loaded. The window says that the
content could not be mounted, and where. "Play" fails with the code
`player.launch.content_missing`. The session ends. The launcher cooks again,
plays again, and the harbour is there.

## Decisions

| #    | Decision                                                           | Why                                                                                                                                                | Rejected                                                                                                                    |
| ---- | ------------------------------------------------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------- |
| L-D1 | The player stays when a game ends or fails                         | A person can read why. The next "play" saves the start of a program                                                                                | A new player for each "play". This is how it was. Each time, a new window came up                                           |
| L-D2 | "Play" always mounts again                                         | What was cooked is what is seen                                                                                                                    | Only when something has changed, if the launcher says so. When it is wrong, one looks at old content and does not know it   |
| L-D3 | It keeps its settings, as every program does                       | Who plays around with a scene finds everything as they have left it. For the same start each time, one gives it an empty [workspace](workspace.md) | Nothing is saved, as it was. The same file showed the same harbour, but nobody could set the player up for themselves       |
| L-D4 | It shows the camera of the scene, and no other                     | It is there to show what a player will see                                                                                                         | A free camera, to look around. This is what tools have                                                                      |
| L-D5 | Light and exposure cannot be changed                               | They come from the scene alone                                                                                                                     | Panels for them. What was set there would be missing in the game                                                            |
| L-D6 | It plays the physics of a scene                                    | It plays a scene as a game would. The physics module starts it, so the player only hands it over, as every other program does                      | No physics, because the editor cannot author it. But cooked scenes have it, and without it crates hang in the air           |
| L-D7 | Loading is called off when the session ends                        | A task that is called off can do no harm later                                                                                                     | Let it finish, and compare numbers to find out that it is too late. Each step would have to ask                             |
| L-D8 | The start is a "play" too                                          | One way to load a scene, and one set of failures                                                                                                   | Mount and load once at the start, in its own way. It was like this, and missing content ended the program at the start only |
| L-D9 | The player speaks to an interface, and the protocol writes it down | Another way to control it, such as MCP, leaves the player as it is                                                                                 | The player publishes JSON itself. It was like this, and its logic and the wire were one                                     |

## Limits

- **One scene at a time, and one level after the other.** A game with gates of
  its own between its levels is [RT-10](../../ROADMAP.md#rt-10).
- **It is made for trying out, and is not yet what a studio would ship.** For
  this there is still missing: the choice of a display, what happens when the
  graphics card is lost during a game, reports of crashes, exit codes that tell
  one failure from another, sound, and a pause menu that a script could draw.
- **Another program could play in its own window.** The session of the engine
  does not care who had a scene before it. But a tool that wants to play the
  scene that is being edited still needs a cooked one, and scripts that only
  begin with the session.

## Reference

### Launch file

`Oxygen.Player --launch <file>`. Its
[schema](../../src/Oxygen/Player/Schemas/oxygen.player-launch.schema.json) says
what is allowed. Paths are relative to its folder.

| Field            | What it means                                                                                                  | Read again |
| ---------------- | -------------------------------------------------------------------------------------------------------------- | ---------- |
| `schema_version` | `6`                                                                                                            | Yes        |
| `mounts`         | Cooked folders and `.pak` files. [The later one wins](../content/asset-loader.md)                              | Yes        |
| `scene`          | The scene, such as `/Content/Scenes/Harbour.oscene`                                                            | Yes        |
| `next_levels`    | The scenes that follow, in their order, each with the loading screen that it may have: [levels](#levels)       | Yes        |
| `source_mounts`  | Folders of scripts that are outside of the content, by the name of their mount                                 | No         |
| `recording`      | Whether the game wants its sessions [recorded](../../src/Oxygen/Replay/README.md)                              | No         |
| `window`         | `title`, `mode` (`windowed`, `borderless`), `width` and `height` in physical pixels                            | No         |
| `control`        | `port` (0 lets the system choose) and `exit_when_owner_leaves`, for [remote control](remote-control.md#owners) | No         |

What is not read again is changed by [commands](host.md#reference), and by the
variables `gfx.vsync` and `ngin.target_fps`.

### Command line

The [options of the host](host.md#command-line) win over the launch file. In
addition:

| Option                  | What it does                          |
| ----------------------- | ------------------------------------- |
| `-l`, `--launch <file>` | The launch file                       |
| `--verify-hashes`       | Checks all content when it is mounted |

`Examples/RenderScene/Tools/play` writes a launch file for a scene of the
examples and plays it.

### Events

Their form is in the
[schema](../../src/Oxygen/Player/Schemas/oxygen.player-protocol.schema.json).
The answer to "play" says the same as `scene_loaded` or `scene_failed`. When it
fails, the reason is the message of the error, and is not said again in its
data.

| Topic        | What it tells                                                                                                                 |
| ------------ | ----------------------------------------------------------------------------------------------------------------------------- |
| `lifecycle`  | `session_started`, `scene_loaded`, `scene_failed`, `paused`, `resumed`, `session_ended`, and `stopping` when the program ends |
| `diagnostic` | A [mistake in a script](../scripting/script-diagnostics.md#what-a-diagnostic-says)                                            |
| `stats`      | `fps`, when it changes, while somebody listens                                                                                |
| `gpu_work`   | A [summary of the graphics card](../vortex/gpu-work-summary.md#41-types), twice a second at most, while somebody listens      |

`scene_failed` has a `code` when the content was refused, or a model was played.
The codes of refused content begin with `player.launch.`:

| Code                  | What is wrong                                                            |
| --------------------- | ------------------------------------------------------------------------ |
| `content_missing`     | There is no such pak, or no index in the folder                          |
| `content_refused`     | Another format or version, or damaged                                    |
| `content_unreadable`  | It could not be read                                                     |
| `dependency_missing`  | A pak needs something that is not mounted below it. `refusal` lists what |
| `source_key_conflict` | Two mounts say that they are the same. `refusal` names both              |
| `player.model_scene`  | The scene is a model, which is only placed in others                     |
| `mount_failed`        | Anything else                                                            |
