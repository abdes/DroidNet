# The runtime

- **Purpose:** What stands between the engine and a game that somebody can see
  and drive, and which design says what.
- **Status:** Partly built. Each design says what it lacks.
- **Reviewed:** 2026-12-24

[Why](#why) · [The idea](#the-idea) · [What belongs here](#what-belongs-here) ·
[The designs](#the-designs)

The [core of the engine](../engine/README.md) is a loop that calls modules. It
has no window, shows no scene and listens to nobody. The runtime adds what every
program needs that wants to show a world: a window, the views in it, the scene
that is shown, the tools to look inside, and one way to drive all of this, by
hand or from another program.

## Why

There were nine programs that showed a harbour: examples, tools, the player.
Each one opened its window, loaded the graphics and closed everything again, in
300 to 600 lines of its own. A mistake in the order of the end was repaired in
one of them, and stayed in eight. The buttons for "pause" were in one program,
and whoever needed them in another wrote them again.

## The idea

**A program that shows a world writes only what makes it special. The rest is
there, and can be driven by anybody.**

```mermaid
flowchart LR
  person(["Person"]) --> ui["Debug UI"]
  agent(["Agent, tool"]) --> remote["Remote<br/>control"]
  ui --> commands["Commands"]
  remote --> commands
  commands --> app["Player,<br/>or your program"]
  app --> host["Host: window,<br/>views, stage"]
  host --> engine["Engine"]
```

- The [host](host.md) gives a program its window, its start and its end.
- The [player](player.md) is the smallest program on it: one scene, as a game
  shows it.
- Whatever is done to a running program is a [command](commands.md). So a person
  at the window and an [agent](remote-control.md) can do the same things.

## What belongs here

| Question                                      | Where                                                         |
| --------------------------------------------- | ------------------------------------------------------------- |
| When does a module have its turn?             | [The engine core](../engine/README.md)                        |
| What does a pause or the end of a game do?    | [Pause and sessions](../engine/pause-and-sessions.md)         |
| What is in the file of a scene?               | [Scene asset](../content/scene-asset.md)                      |
| How are several views composed into a window? | [Multi-view composition](../vortex/multi-view-composition.md) |
| Which key is which action of the game?        | [Input assets](../content/input-assets.md)                    |

## The designs

A program and those who drive it:

| Subject                             | It says                                                                    |
| ----------------------------------- | -------------------------------------------------------------------------- |
| [Host](host.md)                     | How a program gets a window, shows a scene, starts and ends                |
| [Player](player.md)                 | How one cooked scene is played, stopped and played again                   |
| [Workspace](workspace.md)           | Where a game keeps its settings, its logs and what people capture of it    |
| [Commands](commands.md)             | Why everything that somebody does is a command                             |
| [Remote control](remote-control.md) | How another program finds a running one, sees it, drives it and follows it |
| [Debug UI](debug-ui.md)             | What is drawn over the picture: view modes, times, play controls, console  |

The scene while it runs:

| Subject                                       | It says                                                |
| --------------------------------------------- | ------------------------------------------------------ |
| [Scene graph](scene-graph.md)                 | What nodes are, and how they hang together             |
| [Scene changes](scene-changes.md)             | What can change in a scene, and how others learn of it |
| [Scene instantiation](scene-instantiation.md) | How a cooked scene becomes nodes, scripts and lights   |
| [Scene composition](scene-composition.md)     | How scenes that contain others become one              |
| [Live instances](live-instances.md)           | How a game adds and removes instances while it runs    |
