# RT-09: the numbers of the trial

- **Purpose:** What a complete tick costs, and why the GPU was idle: the
  evidence for [S1](RT-09-tick-and-frame.md#s1).
- **Reviewed:** Not yet

All of it was measured in Release on an AMD Ryzen 9 9950X, with less than 3% of
the processor in use by others. Before and after ran directly one after the
other.

## The same game

[`Oxygen.Engine.Tick.Tests`](../src/Oxygen/Engine/test/Tick_test.cpp) plays the
shot at the barrel in the real loop, with 25, 60 and 144 pictures a second.

| Question                                             | Before                                | After              |
| ---------------------------------------------------- | ------------------------------------- | ------------------ |
| Is it the same game at all three rates, bit for bit? | No. It differs at 25, from the hit on | Yes, for 180 ticks |
| When are the rules told of the hit?                  | At 25, one tick too late              | In the next tick   |
| How far is a node from its body, when nobody draws?  | 9.6 m                                 | Less than 0.1 mm   |
| Do the same 600 ticks give the same game again?      | Yes                                   | Yes                |

## The time of a tick

[`Oxygen.Engine.Tick.Benchmarks`](../src/Oxygen/Engine/Benchmarks/Tick_bench.cpp)
lets 4,000 crates lie on ice, of which some slide. It runs the real loop and
draws nothing. The numbers are the time of the main thread in one frame, the
median of five runs. The runs of a case differ by 1 to 4%, with 80 crates by up
to 7%.

| Pictures a second | 80 crates slide, before |   After | 4,000 slide, before |       After |
| ----------------- | ----------------------: | ------: | ------------------: | ----------: |
| 25                |                 0.43 ms | 0.49 ms |             11.4 ms | **14.2 ms** |
| 60                |                 0.21 ms | 0.22 ms |              6.1 ms |      6.0 ms |
| 144               |                 0.11 ms | 0.09 ms |              3.4 ms |      2.5 ms |

**At 25 pictures, the old loop left out work that the game needs.** A game has
60 ticks in each second. In each of them, physics computes where the crates are,
which takes 3.7 ms, and the result has to be written into the scene, which takes
2.2 ms: 1.2 ms for the places of the nodes and 1.0 ms for those in the world.
The old loop computed in each tick, and wrote once in a picture. So at 25
pictures, the rules saw old places in most ticks, and heard of the hit too late.

Now each tick is written, and the game costs the same however many pictures
there are:

| Pictures a second | Main thread in one second, 4,000 crates slide, before |  After |
| ----------------- | ----------------------------------------------------: | -----: |
| 25                |                            286 ms, with work left out | 355 ms |
| 60                |                                                364 ms | 357 ms |
| 144               |      492 ms, with places written that had not changed | 357 ms |

**Then the writing was made faster.** To write one place, the engine found the
same node several times. And the scene told physics of each place that physics
itself had written. Now the scene
[puts a node at a place in the world](../src/Oxygen/Scene/Scene.h) in one step,
and tells all but who asked for it:

| Pictures a second |       4,000 slide, old loop | Complete tick | With faster writing |
| ----------------- | --------------------------: | ------------: | ------------------: |
| 25                | 11.4 ms, with work left out |       14.2 ms |         **12.3 ms** |
| 60                |                      6.1 ms |        6.0 ms |          **5.1 ms** |
| 144               |                      3.4 ms |        2.5 ms |          **2.3 ms** |

The goal was at most 2 ms more than the old loop at 25 pictures. It is 0.9 ms,
with all of the work done. With 80 crates, it is faster than the old loop at
every rate.

## Two scenes in the player

Recorded with Tracy in 1920 × 1080, one run of three seconds for each rate. The
numbers are what the tick has changed: rules, physics, scene mutation and
places.

| Scene                    | At 25, before |   After | Whole frame without a limit, before |   After |
| ------------------------ | ------------: | ------: | ----------------------------------: | ------: |
| Tower defence, no towers |       0.45 ms | 0.47 ms |                             3.66 ms | 3.71 ms |
| Physics scene            |       0.50 ms | 0.53 ms |                             2.18 ms | 2.17 ms |

## Why the GPU was idle

Without a limit of the frame rate, the loop slept for 1.5 ms in each frame. This
is corrected.

|                   | Tower defence, before | After | Physics scene, before | After |
| ----------------- | --------------------: | ----: | --------------------: | ----: |
| Pictures a second |                   194 |   273 |                   244 |   455 |
| The GPU works     |                   66% |   88% |                   58% |   84% |

- **In Tower defence, the main thread now waits in `Present`** for 1.6 ms of a
  frame of 3.7 ms. Recording on several threads would not make this scene
  faster.
- **In the physics scene**, recording is 1.1 ms of a frame of 2.2 ms, and
  `Present` waits for 0.5 ms. It could gain a little.
- **The step of physics** takes 0.4 ms at 25 pictures there. There is not enough
  other work that waits for it to take it off the main thread.
