# Start and stop

- **Purpose:** In which order the engine comes up and goes down, and what
  happens when it cannot go on.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

The engine is built from the ground up: first the window system and the graphics
card, then its own services, then the modules, and only then the first frame. It
goes down in the opposite order, and only after the graphics card has finished.
Whoever wants it to stop asks for it. It finishes the frame that it has begun.
When it stops because something has failed, it takes the same way, and the
program says with its exit code that it failed.

## Why

The harbour is closed. The window goes away, and with it the picture on which
the graphics card is still working. The renderer gives back its textures, to a
graphics card that is no longer there. The program crashes. The player does not
mind, because the game is over. But the position of the window and the volume of
the horn were to be saved at the very end, and they are lost.

The same crash happens when the harbour is closed because of a fault. Now the
log shows the crash, and not the fault.

## What happens

| #   | Situation                                                 | What happens                                                                   |
| --- | --------------------------------------------------------- | ------------------------------------------------------------------------------ |
| Q1  | The program starts                                        | The first frame finds all services, all modules and all variables of the start |
| Q2  | A module that the application needs refuses               | The program ends with a failure that names it. There is no first frame         |
| Q3  | The last window is closed, or somebody gives `ngin.quit`  | The frame is finished, everything goes down in order, the exit code is 0       |
| Q4  | The program was started for 100 frames                    | The same after the hundredth                                                   |
| Q5  | Ctrl+C, or the system wants the program to end            | The same                                                                       |
| Q6  | Another thread, or a module in its turn, wants to stop    | It asks, and goes on. The engine stops after this frame                        |
| Q7  | [A critical module](modules.md#when-a-module-fails) fails | The same way down, and the exit code says that it failed                       |
| Q8  | The graphics card is gone                                 | The same, without waiting for it                                               |
| Q9  | A module fails while it leaves                            | It is logged. The others still have their turn                                 |

## The idea

**There is one way down, and every reason to stop takes it.**

```mermaid
flowchart LR
  ground["Platform,<br/>graphics"] --> services["Services:<br/>console, loader"]
  services --> modules["Modules"]
  modules --> frames["Frames"]
  frames -->|stop| m2["Modules,<br/>last one first"]
  m2 --> s2["Services,<br/>settings saved"]
  s2 --> g2["Platform,<br/>graphics"]
```

Whoever comes later can rely on what was there before, on the way up and on the
way down.

## Terms

- **Service**: something that the engine has from its beginning to its end, for
  all modules: variables and commands, the
  [asset loader](../content/asset-loader.md), the compiler for scripts.
- **To drain**: to wait until the graphics card has done all it was given, and
  to free what was waiting for this.

## Design

### Parts

| Part                                                      | It decides                                           | It refuses to                             |
| --------------------------------------------------------- | ---------------------------------------------------- | ----------------------------------------- |
| [Engine](../../src/Oxygen/Engine/AsyncEngine.cpp)         | When the last frame is, and in which order all leave | Decide that a closed window ends the game |
| [Host](../../src/Oxygen/Host/RunHost.cpp)                 | What is started, and which reasons to stop there are | Reach into the frame                      |
| [Module manager](../../src/Oxygen/Engine/ModuleManager.h) | That each module leaves properly                     | Let one that fails hold up the others     |
| [Graphics](../../src/Oxygen/Graphics/README.md)           | When the graphics card has finished                  | Free something earlier                    |

What they promise:

- A frame that has begun is finished.
- Each module that was attached has its `OnShutdown`, while the platform, the
  graphics and all services are still there.
- When a module leaves, no picture is on its way that uses something of it.
- The end can be waited for. It is told once, after everything of the engine is
  down.

### Starting

1. The host makes the platform, with its windows and threads, and loads the
   graphics.
2. It makes the engine. The engine makes its services and reads the variables:
   the defaults first, then what was saved, then what was given at the start.
3. The platform, the graphics and the engine begin to run, in this order.
4. The modules join, the ones of the engine first, then those of the application
   (Q2).
5. The first frame begins.

From here on, the engine runs in the loop of the host. While it waits for its
next frame, the same loop reads the windows and the files. There is no other
thread that one would have to wait for.

### Stopping

The engine looks before each frame if it should make another one. There are four
reasons why not: somebody has asked for it, the system has, the number of frames
has been reached, or a critical module has failed. Then:

1. The scene is taken away, so that nobody finds one that is being destroyed.
2. The graphics card is drained. Now nothing is in use any more.
3. The modules leave, the last one that joined first. So a module can still use
   those that were there before it.
4. It is drained again, for what the modules have given back.
5. The services stop. Variables and the history of the console are saved.
6. The platform closes its windows.
7. Whoever waits for the end is told. The host closes the graphics and the
   platform, and gives back the exit code.

A closed window is not a reason of the engine's own. A program may want to open
another window, or have none. So the host decides that the last closed window
means "quit", and gives the same command that a player could type.

### When it cannot go on

A critical module fails (Q7), or the graphics card is gone (Q8). No further
phase begins, and the engine takes the way above from step 1. Only what is
broken is left out: a graphics card that is gone is not waited for. The log
names the reason, before anything else that may go wrong on the way down. The
exit code is not 0, so that a script or a tool that has started the program
knows.

### Walk through: the harbour closes

```mermaid
sequenceDiagram
  participant host as Host
  participant engine as Engine
  participant modules as Modules
  participant gfx as Graphics
  Note over host: 1. window closed
  host->>engine: 2. quit
  Note over engine: 3. frame ends
  Note over gfx: 4. drained
  Note over engine: 5. no more frames
  engine->>modules: 6. leave
  modules-->>gfx: 7. textures back
  Note over gfx: 8. drained again
  engine-->>host: 9. settings saved,<br/>down
```

1. The player closes the last window.
2. The host gives the command. It counts from the next frame.
3. In this frame the command is carried out, and the frame is finished.
4. The graphics card finishes the last pictures.
5. Nothing is sent to it any more.
6. The renderer joined before the application, so it leaves after it.
7. Textures and buffers go back.
8. They are freed.
9. The volume of the horn is saved. The program ends with 0.

**When it fails (Q7).** The module that reads the keys raises an error in frame
4,000. The frame has no further phase. Steps 4 to 9 are the same, and the volume
of the horn is saved. The log has the error, and the program ends with 1.

### What is not so yet

The code departs from this design in these places:

- **A critical module that fails does not stop the engine** (Q7)
  ([#275](https://github.com/abdes/DroidNet/issues/275)).
- **When the graphics card is gone, the way down is not taken** (Q8)
  ([#275](https://github.com/abdes/DroidNet/issues/275)). An exception leaves
  the loop and goes to the host, which destroys everything. Modules still have
  their `OnShutdown`, but the settings are not saved.

## Decisions

| #   | Decision                                     | Why                                                                                         | Rejected                                                                                                      |
| --- | -------------------------------------------- | ------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------- |
| D1  | To stop is a request                         | A module can ask in the middle of its turn, from any thread                                 | Stop at once. The module that asks would be destroyed while it works                                          |
| D2  | A failure takes the same way as a normal end | What was to be saved is saved, and the log shows the fault, not a crash after it            | End the program where it stands, the simplest. For a mistake in how it was put together, this is what happens |
| D3  | The host decides what a closed window means  | An application may have several, or none                                                    | The engine stops by itself. Then there would be two ways to stop, and sometimes both at once                  |
| D4  | The graphics card is drained twice           | Before the modules leave it may use what they own, and afterwards they have given back more | Once at the end. Modules would destroy what is still being drawn                                              |
| D5  | Modules leave in the opposite order          | Whoever joined later may use what was there before                                          | By priority. It says who begins in a phase, and nothing about who needs whom                                  |

## Limits

- **A module that never comes back from a turn cannot be stopped.** The engine
  waits for it, also at the end.
- **An engine is used once.** After it has stopped, it cannot run again. A new
  game in the same program is a new [session](pause-and-sessions.md#sessions).
