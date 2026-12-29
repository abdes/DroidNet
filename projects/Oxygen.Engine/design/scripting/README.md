# Scripting

- **Purpose:** What scripts are for, and which design says what.
- **Status:** Partly built. Each design says what it lacks.
- **Reviewed:** 2026-12-29

[Why](#why) · [The idea](#the-idea) · [What belongs here](#what-belongs-here) ·
[The designs](#the-designs)

A crane turns, a horn sounds, a gate opens when somebody comes near. This is
what makes one game different from another. So it is not written in the engine,
but in small programs in Luau, a kind of Lua, that sit on the nodes of a scene.
All of it happens in one module, [Scripting](../../src/Oxygen/Scripting).

## Why

Whoever builds the harbour changes their mind a hundred times about how fast the
crane should turn. If each change needed a new build of the engine, they would
try three speeds and take the third. With a script they save the file, and see
the crane turn differently while the game goes on.

But such programs are written fast and changed often, so they are wrong now and
then. A crane that fails must not take the harbour with it.

## The idea

**A script belongs to a node. The engine starts it, calls it and ends it.**

```mermaid
flowchart LR
  file(["crane.lua"]) -->|cook| asset[("Script asset")]
  asset -->|scene starts| slot["Slot on the<br/>crane"]
  slot -->|runs| instance["Instance"]
  file -->|saved again| slot
  instance -->|calls| api["oxygen.*"]
```

- The script says what can be set on it. A scene sets it, for each node that
  uses the script.
- A script sees the engine only through one table, `oxygen`.
- A script that fails is stopped, and says why. Everything else goes on.

## What belongs here

This folder says **what a script means and does while the game runs**. The rest
is said elsewhere:

| Question                                             | Where                                                                  |
| ---------------------------------------------------- | ---------------------------------------------------------------------- |
| How does a Lua file become an asset?                 | [Cooking scripts](../cooking/scripts.md)                               |
| How do the nodes of a cooked scene get scripts?      | [Scripts of a scene](../cooking/scene-scripts.md)                      |
| What does a cooked script hold, and what of it runs? | [Script asset](../content/script-asset.md)                             |
| When does a frame reach which phase?                 | [The frame](../engine/frame.md)                                        |
| How is a function added to `oxygen`?                 | [The script API in the code](../../src/Oxygen/Scripting/Api/README.md) |

## The designs

| Subject                                           | It says                                                              |
| ------------------------------------------------- | -------------------------------------------------------------------- |
| [Script instances](script-instances.md)           | What a script may do, when it is called, and how it ends             |
| [Script parameters](script-parameters.md)         | How a script says what can be set on it, and how it reads the values |
| [What a script declares](script-declarations.md)  | How scripts see each other, and tell each other something            |
| [Starting scripts](starting-scripts.md)           | How the scripts of a loaded scene get ready to run                   |
| [Reloading scripts](reloading-scripts.md)         | How a saved file reaches the running game                            |
| [Script diagnostics](script-diagnostics.md)       | How a problem of a script is told                                    |
| [Checking scripts](checking-scripts.md)           | How a mistake is found before the script runs                        |
| [The script API](script-api.md)                   | What all functions of `oxygen` have in common, and what is in it     |
| [Making the script API](script-api-generation.md) | How a C++ function becomes one that scripts can call                 |
| [Events](script-events.md)                        | When scripts are told something, and what the engine tells them      |
| [Scripts and the scene](scene-scripting-api.md)   | What a script can do with nodes, cameras, lights and the sky         |
| [Scripts and input](input-scripting-api.md)       | How a script hears what the player wants, and which keys count       |
| [Scripts and content](content-scripting-api.md)   | What a script can do with materials and geometry                     |
| [Scripts and physics](physics-scripting-api.md)   | What a script can do with bodies, joints and shapes                  |
