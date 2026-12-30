# RT-09: the tick and the frame

- **Purpose:** Build
  [the tick and the frame](../design/proposals/frame/README.md), after a trial
  has given its numbers.
- **Status:** Active on the branch `feature/frame-loop`. The trial has held, and
  S2 is being built.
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
  [the script API](script-api-migration.md).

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

| Slice             | Result                                                                                                  | Needs | Size      | State       | Proof                       |
| ----------------- | ------------------------------------------------------------------------------------------------------- | ----- | --------- | ----------- | --------------------------- |
| S1                | The trial: a complete tick in the real loop, and its numbers                                            | -     | 1 session | Done        | [Numbers](RT-09-results.md) |
| S2                | The tick for all modules and scripts. The old ways are gone. Tower defence decides in the tick          | S1    | 1 session | In progress | -                           |
| S3                | Smooth motion between two ticks for all that the tick moves, and a wait for the GPU that does not block | S2    | 1 session | In progress | -                           |
| S4                | Actions belong to a tick and a player. _Watch again_ in Tower defence, also without a screen            | S3    | 1 session | Not started | -                           |
| Full verification | Once, for the whole feature                                                                             | S4    | -         | Not started | -                           |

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
ends the same on the screen at 25, 60 and 144 pictures, and without a screen as
fast as the machine can.

**Done when** the maintainer has played a game and watched it again.
