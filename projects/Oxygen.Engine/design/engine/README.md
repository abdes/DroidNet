# The engine core

- **Purpose:** What the core of the engine is for, and which design says what.
- **Status:** Partly built. Each design says what it lacks.
- **Reviewed:** 2026-12-24

[Why](#why) · [The idea](#the-idea) · [What belongs here](#what-belongs-here) ·
[The designs](#the-designs)

A game is a picture that is made again and again, each time a little later. In
between, somebody has to ask the keyboard, move the ship, let the crates fall
and call the scripts. The core of the engine is the loop that does this. It
knows nothing of ships, crates or pictures. It knows whose turn it is, and how
much time has passed.

## Why

In the first harbour, each part looked after itself. The crane moved when it
wanted, the physics when it wanted, and the picture was made in between. A crate
hung beside its hook, because the picture was made after the crane had moved and
before the crate had. On a fast computer the ship arrived early. When one part
failed, the others waited for it for ever.

None of these faults was in a crane, a crate or a ship. They were between them.
That is the place of the core.

## The idea

**One loop calls everybody in the same order in each frame, and gives everybody
the same time.**

```mermaid
flowchart LR
  loop(["Engine<br/>loop"]) -->|whose turn| modules["Modules"]
  loop -->|how much time| modules
  modules -->|leave results| frame["Frame<br/>context"]
  frame -->|read by the next| modules
```

- Input, physics, scripts, the renderer and the game itself are **modules**. The
  loop treats them alike.
- They do not call each other to hand over the work of a frame. Each leaves what
  it did where the next one finds it.
- The loop, the turns of the modules and all work that takes longer than a frame
  are [coroutines](coroutines.md) on one thread. This is what the engine is
  built on: whatever one waits for, one waits for it in the same way.
- Only the loop decides what comes when. A module cannot bring something forward
  or repeat it.

## What belongs here

This folder says **how a running engine works, whatever game it runs**. The rest
is said elsewhere:

| Question                                              | Where                                                      |
| ----------------------------------------------------- | ---------------------------------------------------------- |
| How does a program make a window and start an engine? | [Host](../runtime/host.md)                                 |
| What does the player do with it?                      | [Player](../runtime/player.md)                             |
| How is a command given, by a key or from outside?     | [Commands](../runtime/commands.md)                         |
| Who moves an object, the game or the physics?         | [Scene and simulation](../physics/scene-and-simulation.md) |
| When does a script run?                               | [Script instances](../scripting/script-instances.md)       |
| How is an asset loaded?                               | [Asset loader](../content/asset-loader.md)                 |
| How is a picture made?                                | [Vortex](../vortex/README.md)                              |
| How does a coroutine work?                            | [OxCo](../../src/Oxygen/OxCo/README.md)                    |

## The designs

| Subject                                     | It says                                                             |
| ------------------------------------------- | ------------------------------------------------------------------- |
| [Coroutines](coroutines.md)                 | Why everything that takes time is a coroutine, and who owns it      |
| [The frame](frame.md)                       | What happens in a frame, in which order, and what may change when   |
| [Modules](modules.md)                       | How a part joins the engine, when it is called, and how it leaves   |
| [Execution model](execution-model.md)       | Which work waits for which, and what runs on other threads          |
| [Time](time.md)                             | How much time a frame has, and how fast frames follow each other    |
| [Pause and sessions](pause-and-sessions.md) | How a game is paused, moved on by one frame, and played again       |
| [Start and stop](start-and-stop.md)         | In which order the engine comes up and goes down, also after faults |
