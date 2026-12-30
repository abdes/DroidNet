# RT-09: the tick and the frame

- **Purpose:** Build
  [the tick and the frame](../design/proposals/frame/README.md), after a trial
  has given its numbers.
- **Status:** Active. What is done is on `master`. The next step is
  [contacts](#what-is-left), in S2, on a branch of its own.
- **Reviewed:** Not yet

At the end, a tick is complete. The game comes out the same at any number of
pictures, and on a machine without one. A hit is answered in the next tick, and
not up to three frames later.

## Not included

- Networking: sending, saving a world and putting it back. The tick only assumes
  nothing that would
  [stand in its way](../design/proposals/frame/README.md#where-a-game-runs).
- Recording for the GPU on several threads:
  [VX-RECORD-01](../ROADMAP.md#vx-record-01). S1 measures what it would gain.
- What scripts do with bodies, contacts and questions:
  [the script API](script-api-migration.md), S4a to S4c.
- A game in a file of its own, and a replay that begins in the middle of a
  level: [RT-10](../ROADMAP.md#rt-10) and [RT-11](../ROADMAP.md#rt-11).

## Slices

S1 is a trial, because the design costs time in each tick, and nobody has
measured it. The maintainer decides with its numbers whether the rest is built,
and which of the [three choices](../design/proposals/frame/README.md#limits) are
taken. If places after each tick are too slow, the update of the scene becomes a
slice before S2.

A whole game proves the loop before scripts get physics:
[Tower defence](../Examples/Showcase/Content/Scenes/TowerDefence/README.md),
which has no physics. S4 gives it _Watch again_. A replay goes wrong soon when
anything decides the game outside the tick, throws other dice or misses a click.

S5 came from playing that game. A replay is worth little when nobody has pressed
"record" before the great moment, and a game has more than one level.

| Slice             | Result                                                                                                  | Needs | Size      | State                                    | Proof                                                                    |
| ----------------- | ------------------------------------------------------------------------------------------------------- | ----- | --------- | ---------------------------------------- | ------------------------------------------------------------------------ |
| S1                | The trial: a complete tick in the real loop, and its numbers                                            | -     | 1 session | Done                                     | [Numbers](RT-09-results.md)                                              |
| S2                | The tick for all modules and scripts. The old ways are gone. Tower defence decides in the tick          | S1    | 1 session | In progress: [contacts](#what-is-left)   | `TickTest`; Tower defence is the same at 25, 60 and 144 pictures         |
| S3                | Smooth motion between two ticks for all that the tick moves, and a wait for the GPU that does not block | S2    | 1 session | In progress: [the wait](#what-is-left)   | -                                                                        |
| S4                | Actions belong to a tick and a player. _Watch again_ in Tower defence                                   | S3    | 1 session | In progress: [the player](#what-is-left) | `ReplayModuleTest`                                                       |
| S5                | Whole sessions are recorded, over all scenes. The player plays one scene after the other                | S4    | 1 session | Done                                     | `ReplayModuleTest`, `RecorderTest`, `GameRouteTest`, `TimelineScaleTest` |
| Full verification | Once, for the whole feature                                                                             | S5    | -         | Not started                              | -                                                                        |

## What is left

In this order. Scripted physics needs only the first one.

1. **Contacts (S2)**, [#171](https://github.com/abdes/DroidNet/issues/171). They
   are told at the beginning of the next tick, and then dropped. Today
   `PhysicsModule::DrainPhysicsEvents` collects them after each step in
   `scene_events_`. They pile up there until somebody calls
   `ConsumeSceneEvents`, and whoever calls it takes them from all others. Only
   `events.drain()` of the old script functions does, in
   `PhysicsEventsBindings.cpp`.
2. **The renderer computes no places (S2).** `PrepareSceneForDrawing` in
   `Vortex/Renderer.cpp` still calls `Scene::Update`. The loop has done that
   already.
3. **No special case for the renderer in `kPreRender` (S2).**
   `ModuleManager::ExecutePhase` lets all other modules go first, by the
   priority of the renderer.
4. **The wait for the GPU lets the loop go on (S3).** `Graphics::BeginFrame`
   blocks in `QueueManager::WaitForFrameSlot`. S15 of the proof is its test.
5. **Actions have their player (S4).** A tick has a snapshot of its own, but
   nothing in it says who has done something. S17 of the proof is its test.

**Before all of it is finished:**

- Go through the [proof](../design/proposals/frame/README.md#proof), and name
  the test of each row here. Write those that are missing.
- The maintainer has seen the physics scene and a crate on a moving lift.
- What the proposal of the frame says goes into the designs of the
  [frame](../design/engine/frame.md), the
  [modules](../design/engine/modules.md), the
  [execution model](../design/engine/execution-model.md) and
  [physics in a scene](../design/physics/scene-and-simulation.md).
- The editor is built with the new loop, and with version 6 of the launch file.
  Its tests have not run with either.

`feature/script-api` is rebased on `master` before S4a. Both change
`ROADMAP.md`.

Left out by the maintainer: a replay without a window, and a command that checks
a replay unseen.

## S1

**What changes.** Only what the numbers need, in the real loop and not beside
it:

- the phases of the [tick](../design/proposals/frame/README.md#the-tick), in
  [`PhaseRegistry.h`](../src/Oxygen/Core/PhaseRegistry.h) and
  [`AsyncEngine.cpp`](../src/Oxygen/Engine/AsyncEngine.cpp), with one function
  for a tick;
- [physics](../src/Oxygen/PhysicsModule/PhysicsModule.cpp) steps in a phase of
  its own, and writes places and keeps contacts after each step;
- the loop has the places in the world computed after each tick.

**What is measured**, before the change and after it, on the same machine and in
Release:

| Question                             | Number                                                                                                                               | What it decides                                                                              |
| ------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------- |
| What does a complete tick cost?      | Time of the main thread in each phase, in frames with no tick, one and three                                                         | Whether the design is built                                                                  |
| What do places after each tick cost? | Time of the update, with few and with 4,000 moving crates                                                                            | Whether the update of the scene comes first                                                  |
| What waits for the step of physics?  | Its time, and what the main thread could do meanwhile                                                                                | Whether the step leaves the main thread                                                      |
| Why is the GPU idle?                 | In each frame: how long it works, how long it has nothing to do, how long the main thread waits for it, and how long recording takes | Whether recording on several threads is worth it, and how many pictures the CPU may be ahead |

The scenes are the
[physics scene](../Examples/Showcase/Content/Scenes/PhysicsDomains/README.md),
[Tower defence](../Examples/Showcase/Content/Scenes/TowerDefence/README.md), and
4,000 crates that all move. Each runs at 25, 60 and 144 pictures a second, and
as fast as it can.

**Tests:** S1, S2, S4 and S14 of the
[proof](../design/proposals/frame/README.md#proof).

**Done when** the numbers stand beside this plan, the tests pass, and the
maintainer has decided how it goes on.

## S2

**What changes**, from the [design](../design/proposals/frame/README.md#design):

| What                                                                                                             | Closes                                               |
| ---------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------- |
| Ticks have a number and a seed, and nodes come and go in a tick                                                  | New                                                  |
| Scripts run in the order of the age of their nodes. The place of a node in memory depends on what the show makes | New                                                  |
| The rules of Tower defence are in the tick                                                                       | New                                                  |
| Bodies at rest follow their parents                                                                              | [#181](https://github.com/abdes/DroidNet/issues/181) |
| Contacts are told at the beginning of the next tick, and then dropped                                            | [#171](https://github.com/abdes/DroidNet/issues/171) |
| Modules that change the world have their turns one by one                                                        | New                                                  |
| Scripts: `on_start` in the rules, the hook `on_fixed_scene_mutation`, and pushes and questions in the rules      | [#274](https://github.com/abdes/DroidNet/issues/274) |

**What it deletes:** `SceneObserverSyncModule`, the turn of physics in
`kSceneMutation`, `ConsumeSceneEvents` and the special case for the renderer in
`kPreRender`. The renderer no longer computes places.

**Tests:** S3, S5 to S8, S10, S11, S13 and S18 of the proof. Tests that check
the numbers of the phases, and when physics writes, change with it.

**Done when** the barrel of the walk through bursts in the same tick at 25, 60
and 144 pictures and without a renderer, Tower defence that plays by itself
comes out the same at all three, and the maintainer has seen the physics scene
and Tower defence play as before.

## S3

**What changes:**
[drawn places](../design/proposals/frame/README.md#drawn-places)
([#179](https://github.com/abdes/DroidNet/issues/179)), and the
[beginning of a frame](../design/proposals/frame/README.md#the-beginning-of-a-frame).

**Tests:** S9 and S15 of the proof.

**Done when** the maintainer has seen a crate on a moving lift at 144 pictures a
second, with a camera that follows it, and nothing trembles.

## S4

**What changes:**

- What comes from outside has the number of its tick, and actions have their
  player. An engine without an input system runs.
- A recording has the seed of a game and the actions of each tick, and where the
  player aimed. Whoever records is a module of its own. While a game is watched
  again, the actions come from the recording and not from the devices.
- Tower defence: a key begins the same game again, and it plays as the player
  has played it. The camera stays free.

**A game that does not record pays nothing for it.** The loop and the tick have
no branch, no buffer and no check for a recording: the module is there, or it is
not.

**Tests:** S12, S14, S16 and S17 of the proof. A recorded game of Tower defence
ends the same on the screen at 25, 60 and 144 pictures.

**Done when** the maintainer has played a game and watched it again.

## S5

**What changes:**

- [Recording and replay](../design/proposals/replay/README.md): a game that
  wants it has each session recorded, from its first tick to its last and over
  all scenes. One button plays it again, and a line of time goes to each moment.
- [Levels](../design/runtime/player.md#levels): the launch file names the scenes
  that follow. The next one is loaded behind the one that is shown. A cutscene
  and a loading screen are scenes too.
- Tower defence has an island, a city, two cutscenes and a loading screen.

**What it deletes:** `replay.record`, and the function for it in scripts.

**Tests:** those of the [replay](../design/proposals/replay/README.md#proof).

**Done when** the maintainer has played from the island to the finale, and
watched it again.
