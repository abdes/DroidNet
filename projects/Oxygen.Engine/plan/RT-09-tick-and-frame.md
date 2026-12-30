# RT-09: the tick and the frame

- **Purpose:** Build
  [the tick and the frame](../design/proposals/frame/README.md), after a trial
  has given its numbers.
- **Status:** Active on the branch `feature/frame-loop`. S1 waits for a
  decision.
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
slice before S2. S3 can be left out or moved: nothing in the tick needs it.

| Slice             | Result                                                                      | Needs | Size      | State       | Proof                       |
| ----------------- | --------------------------------------------------------------------------- | ----- | --------- | ----------- | --------------------------- |
| S1                | The trial: a complete tick in the real loop, and its numbers                | -     | 1 session | Done        | [Numbers](RT-09-results.md) |
| S2                | The tick for all modules and scripts. The old ways are gone                 | S1    | 1 session | Not started | -                           |
| S3                | Smooth motion between two ticks, and a wait for the GPU that does not block | S2    | 1 session | Not started | -                           |
| Full verification | Once, for the whole feature                                                 | S3    | -         | Not started | -                           |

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

| What                                                                                                                      | Closes                                               |
| ------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------- |
| Seeds, and nodes that come and go in a tick                                                                               | New                                                  |
| Bodies at rest follow their parents                                                                                       | [#181](https://github.com/abdes/DroidNet/issues/181) |
| Contacts are told at the beginning of the next tick, and then dropped                                                     | [#171](https://github.com/abdes/DroidNet/issues/171) |
| Modules that change the world have their turns one by one                                                                 | New                                                  |
| Scripts: `on_start` in the rules, the hook `on_fixed_scene_mutation`, and pushes and questions in the rules               | [#274](https://github.com/abdes/DroidNet/issues/274) |
| What comes from outside has the number of its tick, and actions have their player. An engine without an input system runs | New                                                  |

**What it deletes:** `SceneObserverSyncModule`, the turn of physics in
`kSceneMutation`, `ConsumeSceneEvents`, the special case for the renderer in
`kPreRender`, the execution classes and `thread_safe`. The renderer no longer
computes places.

**Tests:** S3, S5 to S8, S10 to S13 and S16 to S18 of the proof. Tests that
check the numbers of the phases, and when physics writes, change with it.

**Done when** the barrel of the walk through bursts in the same tick at 25, 60
and 144 pictures and without a renderer, and the maintainer has seen the physics
scene and Tower defence play as before.

## S3

**What changes:**
[drawn places](../design/proposals/frame/README.md#drawn-places)
([#179](https://github.com/abdes/DroidNet/issues/179)), and the
[beginning of a frame](../design/proposals/frame/README.md#the-beginning-of-a-frame).

**Tests:** S9 and S15 of the proof.

**Done when** the maintainer has seen a crate on a moving lift at 144 pictures a
second, with a camera that follows it, and nothing trembles.
