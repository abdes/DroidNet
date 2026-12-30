# Time

- **Purpose:** How much time a frame has for the game, how the physics gets
  equal steps out of it, and how fast frames follow each other.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

Frames are not equally long, and a falling crate must not notice. At the
beginning of each frame, the engine measures how much real time has passed, and
gives the game that much. The physics gets it in steps that are always the same.
What does not fill a step is kept for the next frame. When a frame takes far too
long, the game loses the time that cannot be caught up, and so does everything
in it.

## Why

On the computer of the author, the harbour makes 144 pictures a second. On the
one of a friend it makes 25. A crate that moves 5 cm per picture falls almost
six times as fast for the author. So the crate must ask how much time has
passed, and not how many pictures there were.

That is enough for a crane that turns. It is not enough for physics. A crate
that falls 2 mm per step lands on the quay. One that falls 40 cm per step is
above the quay in one step and below it in the next, and never touched it. A
stack that stands with 60 steps a second falls over with 25. So the physics
needs steps that are always equal, however long the pictures take.

And then there is the time that nobody wants. The player drags the window, and
for three seconds no frame is made. The harbour should not do three seconds of
work at once afterwards.

## What happens

| #   | Situation                                    | What the player sees                                                           |
| --- | -------------------------------------------- | ------------------------------------------------------------------------------ |
| T1  | 60, 25 or 144 pictures a second              | A crate falls equally fast, and lands in the same place                        |
| T2  | One frame takes half a second                | The harbour goes on where it was. It has lost most of this time. Nothing jumps |
| T3  | The computer makes only 10 pictures a second | The harbour runs slower than real time, all of it together                     |
| T4  | Slow motion                                  | Everything of the game is slow, and still even. Panels and keys are not        |
| T5  | [Pause](pause-and-sessions.md)               | The game has no time. The keys and the panels do                               |
| T6  | A limit of 60 pictures a second              | They come evenly, and the computer has less to do                              |
| T7  | One frame is late under this limit           | The next one begins at once, and the beat goes on from there                   |
| T8  | A key must be held for half a second         | It takes half a second, also in slow motion and in a menu                      |
| T9  | The clock of the computer is set back        | Nothing. The game does not look at it                                          |

## The idea

**There is one real time, and the game gets its own out of it, once in each
frame.**

```mermaid
flowchart LR
  real(["Real time"]) -->|once a frame| scale["Pause,<br/>slow motion"]
  scale --> store["Time not<br/>used yet"]
  store -->|equal steps| physics["Fixed<br/>simulation"]
  store -->|what was added| game["Gameplay"]
  store -->|part of a step| picture["Picture"]
```

- Everybody in a frame gets the same numbers. Nobody asks a clock on their own.
- What the store cannot hold is lost for the steps **and** for the game. So the
  two never drift apart.

## Terms

- **Real time**: what has passed for the player. It never stops and never goes
  back.
- **Game time**: what has passed in the harbour.
- **Delta**: how much time a frame has. There is one of real time and one of
  game time.
- **Step**: the time that the physics advances at once, always the same, usually
  1/60 s.
- **Store**: game time that no step has used yet.
- **Part of a step**: what is left in the store after the steps, as a number
  from 0 to 1.
- **Domain**: a kind of time with its own zero and its own speed. A moment of
  one domain means nothing in another.

## Design

### Parts

| Part                                                             | It decides                                         | It refuses to                   |
| ---------------------------------------------------------------- | -------------------------------------------------- | ------------------------------- |
| [Physical clock](../../src/Oxygen/Core/Time/PhysicalClock.h)     | What real time it is                               | Stop, or go slower              |
| [Simulation clock](../../src/Oxygen/Core/Time/SimulationClock.h) | How much game time a frame has, and how many steps | Look at another clock by itself |
| [Time manager](../../src/Oxygen/Engine/TimeManager.h)            | When the clocks go on                              | Do it more than once in a frame |
| [Engine loop](../../src/Oxygen/Engine/AsyncEngine.cpp)           | When the next frame begins                         | Change how long a step is       |
| [Frame context](../../src/Oxygen/Core/FrameContext.h)            | What modules are told                              | Change it during the frame      |

What they promise:

- The deltas of a frame are known before its first module has its turn, and stay
  until it is over.
- Over any number of frames, the deltas of the game and the steps add up to the
  same time, up to the one step that may still be in the store.
- A step is never shorter or longer than the others, and never cut.
- There are never more steps in a frame than the limit.

### Which time for what

| What                                                      | Time               | Why                                                             |
| --------------------------------------------------------- | ------------------ | --------------------------------------------------------------- |
| Physics, and scripts in `on_fixed_simulation`             | Steps              | The same path on every computer                                 |
| Cranes that turn, timers of the game, scripts in gameplay | Delta of the game  | Stops in a pause, is slow in slow motion                        |
| Panels, menus, holding a key (T8)                         | Delta of real time | The player feels it, whatever the game does                     |
| Drawing between two steps                                 | Part of a step     | [Drawn places](../physics/scene-and-simulation.md#drawn-places) |
| How long something took                                   | Physical clock     | It never jumps                                                  |
| A line of a log, a file name                              | Wall clock         | People compare it with their watch                              |

### Fixed steps

At the beginning of a frame, the delta of the game goes into the store. Then
steps are taken out of it as long as there is enough for one:

| Pictures a second | Delta   | Steps in a frame          |
| ----------------- | ------- | ------------------------- |
| 144               | 6.9 ms  | None in most, one in some |
| 60                | 16.7 ms | One                       |
| 25                | 40 ms   | Two or three              |
| 15                | 66.7 ms | Four                      |

For each step, the engine goes through `kFixedSimulation` once. All modules that
take part have their turn in it, before the next step begins. Then comes one
gameplay, with the delta of the whole frame.

**What is left over** stays in the store. Half a step in the store means that
the picture is half-way between two steps. Whoever draws can use this, so that
the crate moves evenly at 144 pictures a second.

### Too much time

The store holds four steps, 66.7 ms. What does not fit is lost (T2). After half
a second without a frame, the harbour goes on by 66.7 ms, and the rest never
happened.

Without a limit, a slow computer could never recover. A frame that took long
asks for many steps. They make the next frame longer, which asks for more. With
the limit, a computer that makes fewer than 15 pictures a second has a harbour
that runs slower than real time (T3). It is slow, and it is still the same
harbour.

**The delta of the game loses the same time.** Otherwise a crane that turns by
delta would be half a second ahead of the crate that falls in steps, and would
stay ahead for ever.

The delta of real time loses nothing. It says how long the frame really took.

### Slow motion

A number says how fast game time goes: 1 is normal, 0.5 half as fast (T4). It
works on the delta before it goes into the store. So a step stays as long as it
is, there are only fewer of them, and the crate falls along the same path. The
number cannot be negative, because physics cannot run back.

Only the program that owns the engine can set the number today. There is no
command for it.

### How fast frames follow each other

Without a limit, the next frame begins at once.

**Between two frames, all others who are ready have their turn**, with a limit
or without: tasks that have waited for a file or a worker, and the events of the
windows. For this, the engine lets the [loop of the host](../runtime/host.md) go
around once. It waits for no time: when nobody is ready, it takes microseconds.

**With a limit**, the engine keeps a beat (T6). Each frame should begin one
period after the one before it: 16.7 ms at 60. It sleeps until shortly before
the next beat, 0.2 ms by default, because a sleeping thread wakes up late now
and then. The rest it waits awake.

- **Short delays do not add up.** The next beat is counted from the last beat,
  and not from the moment at which the frame really began. A frame that is 1 ms
  late is followed by one that is on time again.
- **A frame that is late by more than a period** has nothing left to wait for
  (T7). The next one begins at once, and the beat is counted from there. The
  engine does not try to make up for it with a row of short frames.

The limit is the variable `ngin.target_fps`, from 0, which means none, to 240.
Independent of it, the graphics card can wait for the screen, with `gfx.vsync`.

The number of pictures a second that is shown is an average of half a second.
Shown for each frame, nobody could read it.

### The clocks

A moment is only a number, and it is easy to compare two that have nothing to do
with each other. So each domain has its own type. The compiler refuses to
subtract a moment of the game from one of real time.

| Domain       | Its clock tells                                           | Can stop | Can be slow | For                                   | Asked by   |
| ------------ | --------------------------------------------------------- | -------- | ----------- | ------------------------------------- | ---------- |
| Physical     | How long the program has been running                     | No       | No          | Frames, measurements                  | Everybody  |
| Simulation   | How many steps the game has made, as time                 | Yes      | Yes         | Physics, the game                     | Everybody  |
| Presentation | The same for what is only seen, with its own speed        | With it  | Yes         | Panels that move with the game, fades | Nobody yet |
| Network      | What time it is on another computer, and how sure this is | No       | No          | Games with several players            | Nobody yet |
| Audit        | What a watch shows                                        | No       | No          | Logs, files                           | Nobody yet |
| Timeline     | Where a cut scene is                                      | Yes      | Yes         | Cut scenes. It can be wound back      | Not built  |

There are functions that lead from one domain to another where this makes sense:
from real time to the watch and back, from the other computer to this one, from
the game to what is seen. The one for the network also says how far it can be
wrong.

**Real time and the watch are not the same.** The watch is set back in autumn,
and corrected now and then (T9). Whoever subtracts two readings of it can get
less than nothing.

**The time of another computer is a guess.** It is computed from messages, and
each has been on its way for an unknown time. The clock takes the average of
many, and trusts some more than others.

**A cut scene needs a clock of its own** because it can be stopped, wound to a
place, and shown in single pictures, while the harbour behind it goes on or
stands still. It has a length, can begin again at its end, and tells others when
it passes a mark.

**A replay needs a clock that counts steps** and nothing else. It is moved on by
hand, a number of steps at a time, and has no part of a step. Its state is one
whole number, so it can be saved, and it carries the seed of
[the dice](frame.md#the-phases). With the same steps, the same seed and the same
keys, the same game comes out. This is what a replay, a test and a game over the
network are built on.

### Walk through: 25 pictures a second

```mermaid
sequenceDiagram
  participant clock as Physical clock
  participant sim as Simulation clock
  participant physics as Physics
  participant game as Game
  clock->>sim: 1. 40 ms
  Note over sim: 2. store: 46.7 ms
  sim->>physics: 3. step 101
  sim->>physics: 4. step 102
  Note over sim: 5. 13.3 ms stay
  physics->>game: 6. gameplay,<br/>40 ms
```

1. Since the last frame began, 40 ms have passed.
2. There were 6.7 ms in the store.
3. A step takes 16.7 ms out of it. Scripts have their hook for steps, and then
   the physics moves the crate.
4. There is enough for another one.
5. 13.3 ms are less than a step. They are 0.8 of one.
6. The crane turns by 40 ms.

In the next frame, 53.3 ms are in the store, and there are three steps. In three
frames, the crate and the crane have both moved on by 120 ms, less what is in
the store.

**When it fails (T2).** The player drags the window, and the next frame begins
after 500 ms. The store takes 53.4 of them and is full. Four steps follow, and
the crane also turns by 53.4 ms. The panel that shows the length of a frame
says 500.

### What is not so yet

The code departs from this design in these places:

- **Objects are not drawn between two steps**
  ([#179](https://github.com/abdes/DroidNet/issues/179)), so they move unevenly
  at 144 pictures a second.

## Decisions

| #   | Decision                                                  | Why                                                                                            | Rejected                                                                                                                      |
| --- | --------------------------------------------------------- | ---------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| D1  | Equal steps for physics, one gameplay in each frame       | Physics needs equal steps to be stable. The game wants its turn in each picture, without delay | Everything in steps: cranes would move unevenly at 144. Everything by delta, the simplest: stacks fall over on slow computers |
| D2  | Time that cannot be caught up is lost for both            | The crane and the crate stay together                                                          | Only for the steps. The game would be ahead after each long frame, and never come back                                        |
| D3  | Four steps at most                                        | Real time down to 15 pictures a second. Below that, nobody can play                            | More: a computer that is too slow gets even slower. Fewer: the harbour is slow at 25                                          |
| D4  | Slow motion changes how many steps there are              | The crate falls along the same path                                                            | Shorter steps. The same fall would end differently in slow motion                                                             |
| D5  | Each domain has its own type                              | A mix-up is found when the program is compiled                                                 | One type for all. The fault is a number that looks right                                                                      |
| D6  | The beat is counted from the last beat                    | Short delays do not add up                                                                     | Sleep for the rest of the period. Each delay would make all later frames later                                                |
| D7  | A frame that is much too late starts a new beat           | The player sees one long frame                                                                 | Catch up. After it comes a row of frames without any pause, or, if one waits for the old beat, a second long frame            |
| D8  | The deltas are computed once, at the beginning            | Two modules in a frame that ask for the time get the same answer                               | Let everybody ask the clock. The one that comes later has more time                                                           |
| D9  | Between two frames, the loop of the host goes around once | All who are ready have their turn, and nobody waits                                            | Sleep for 1 ms. Windows makes 1.5 ms of it, and the graphics card has nothing to do meanwhile                                 |

## Limits

- **Moments are whole nanoseconds.** Adding steps does not get less precise,
  also after days.
- **1/60 s is not a whole number of nanoseconds.** A step is 16,666,667 ns,
  which makes 1.2 µs in a minute.
- **How exact the beat is depends on the system.** Windows wakes the threads of
  a window that is hidden less exactly.

## Reference

`TimingConfig` in [EngineConfig](../../src/Oxygen/Config/EngineConfig.h):

| Setting                | Default       | Meaning                                                        |
| ---------------------- | ------------- | -------------------------------------------------------------- |
| `fixed_delta`          | 16,666,667 ns | Length of a step                                               |
| `max_accumulator`      | 66,666,668 ns | Size of the store. It should hold exactly `max_substeps` steps |
| `max_substeps`         | 4             | Steps in a frame, at most                                      |
| `pacing_safety_margin` | 200 µs        | How long before the beat the engine wakes up                   |

Modules read the time from the frame context: `GetGameDeltaTime`,
`GetFixedDeltaTime`, `GetInterpolationAlpha`, `GetTimeScale`, `IsGamePaused`,
`GetCurrentFPS`, and all together, with the real delta, in
`GetModuleTimingData`.
