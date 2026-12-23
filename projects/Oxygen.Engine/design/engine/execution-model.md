# Execution model

- **Purpose:** Which work has to be finished within a frame, which can take
  longer, and which of it runs on other threads.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A frame has 16 ms, and loading a ship takes 300. So not everything can be done
in the frame in which it is asked for. The engine knows four kinds of work, by
two questions: is the result needed in this frame, and does the work change the
world? All that changes the world happens on one thread, in the order of the
[phases](frame.md). Everything else can go to other threads, and its results
come back at points that are known.

## Why

A ship enters the harbour. Its model has to be read from the disk, 40 MB of it.
If the loop reads the file itself, the picture stands still for a third of a
second. If another thread reads it and puts the ship into the harbour when it is
ready, the ship appears while the crane counts the ships, and the count is wrong
or the game crashes, once in a thousand times.

Both are the same question: who may do what, and when does the result count? If
each module finds its own answer, each has its own rare crash.

## What happens

| #   | Situation                                                 | What happens                                                                            |
| --- | --------------------------------------------------------- | --------------------------------------------------------------------------------------- |
| E1  | A script moves the crane                                  | On the main thread, in its turn. The next module sees it                                |
| E2  | It has to be found out which of 10,000 crates are in view | Several threads share it, and the frame waits until all have finished                   |
| E3  | A ship is loaded                                          | The harbour goes on. Some frames later the ship is there                                |
| E4  | A line is written to the log                              | It is handed over. Nobody waits until it is on the disk                                 |
| E5  | A module waits for something in its turn                  | Other modules of this phase have their turn. The phase ends when it has finished        |
| E6  | It waits for a file, and the disk is slow                 | The frame waits too, and the picture stands still. The module should not have done this |
| E7  | The ship is ready, but the player has left the harbour    | The result is thrown away                                                               |
| E8  | The file of the ship is damaged                           | Whoever asked for it gets the error, where they wait for the answer                     |
| E9  | The engine stops while the ship is loading                | The work is given up at the next point where it waits. Nothing comes back later         |
| E10 | There is more to do than fits into a frame                | What only makes the picture nicer is done less well, or later                           |

## The idea

**Only one thread changes the world. All others read a copy, or do not touch it
at all.**

```mermaid
flowchart TB
  work(["Some work"]) --> now{"Needed in<br/>this frame?"}
  now -->|yes| changes{"Changes the<br/>world?"}
  now -->|no| cares{"Will the game<br/>use the result?"}
  changes -->|yes| ordered["In order,<br/>main thread"]
  changes -->|no| parallel["This frame,<br/>many threads"]
  cares -->|yes| later["Over many<br/>frames"]
  cares -->|no| detached["Nobody<br/>waits"]
```

- What changes the world needs no locks, because nobody else changes it.
- What needs a long time never stands in the way of a picture.
- When somebody cannot decide where their work belongs, the two questions
  decide.

## Terms

- **Main thread**: the thread on which the loop and all turns of modules run.
- **Worker**: one of the other threads. The platform has a pool of them.
- **To wait**: a coroutine stops at `co_await`, and the thread does something
  else. It is not the same as a thread that stands still.
- **Snapshot**: the copy of what was decided in a frame. Nobody changes it.
- **Nursery**: the owner of running tasks. It is not gone before all its tasks
  are, and it can call them off.

## Design

### Parts

| Part                                                        | It decides                            | It refuses to                                  |
| ----------------------------------------------------------- | ------------------------------------- | ---------------------------------------------- |
| [Engine loop](../../src/Oxygen/Engine/AsyncEngine.cpp)      | When a phase is over                  | Begin the next while somebody is still working |
| [Module manager](../../src/Oxygen/Engine/ModuleManager.cpp) | How the modules of a phase take turns | Call a module on a worker                      |
| [Frame context](../../src/Oxygen/Core/FrameContext.h)       | What is in the snapshot               | Change it after it was published               |
| [Thread pool](../../src/Oxygen/OxCo/ThreadPool.h)           | Which worker takes which job          | Stop a job by force                            |
| [Nursery](../../src/Oxygen/OxCo/Nursery.h)                  | How long a task may live              | Let go of a task that still runs               |

What they promise:

- A phase is over when each module has finished its turn, also those that had to
  wait.
- A coroutine that has waited for a worker goes on **on the main thread**. After
  a `co_await` a module can touch the world as before it, if the phase is still
  one in which this is allowed.
- A snapshot stays as it is for as long as the parallel work of its frame runs.
- An error in a job comes out where somebody waits for it.

### Four kinds of work

| Kind             | Needed           | Changes the world | Where       | Examples                                                                       |
| ---------------- | ---------------- | ----------------- | ----------- | ------------------------------------------------------------------------------ |
| Ordered          | In this frame    | Yes               | Main thread | Input, scripts, physics, scene changes, places, commands to the graphics card  |
| Parallel         | In this frame    | No                | Workers     | Poses, particles, what is in view, level of detail, lights by region           |
| Over many frames | When it is ready | When it is ready  | Workers     | Loading, compiling shaders and scripts, navigation meshes, reading back images |
| Nobody waits     | Never            | No                | Any         | Log, measurements, reports of crashes                                          |

Some work looks as if it could be done by the way, and must not. It belongs to
the ordered kind:

- Destroying a texture. The graphics card may still use it, so it waits for
  [its slot](frame.md#three-frames-are-on-their-way).
- Adding and removing nodes, bodies and shapes. Somebody may just walk through
  the list.
- Reading keys and mouse. Two modules would see different keys in the same
  frame.
- Changing which textures a shader sees. It would change in the middle of a
  picture.

### The turn of a module

In most phases, a turn is a [coroutine](coroutines.md). The modules begin one
after the other, [by priority](modules.md#the-order), all on the main thread.
Who never waits has finished before the next one begins. So for most modules it
is as if they were simply called in turn.

**Who waits lets the others go first** (E5). A module that sends a heavy
computation to the workers, and waits for it, does not hold up the others. They
work while it waits. In return, they do not see what it does afterwards. Whoever
needs the result of another module in the same phase can only rely on it if that
module does not wait.

**Some phases allow no waiting.** In `kFrameStart`, `kSnapshot` and `kFrameEnd`
a turn is a plain function. `kPublishViews` and `kCompositing` go strictly one
after the other, also when one waits.

**Who waits holds up the frame.** The next phase begins when all have finished.
A module can wait for work that takes one millisecond. It should not wait for a
file (E6). The exception is a point at which the picture may stand still, for
example while content is exchanged between two scenes.

### Work for this frame

The question which of 10,000 crates are in view takes 4 ms on one thread and 1
ms on four (E2). It changes nothing, and that is why it can be shared:

1. In `kSnapshot`, each module adds what others will need, on the main thread.
   The engine adds the views, the surfaces, the keys, the time and the budget.
   Then it publishes the snapshot, last of all.
2. In `kParallelTasks`, modules get the snapshot, and nothing else. They cut
   their work into pieces and give them to the workers. Each piece writes to its
   own place. No piece writes where another one writes or reads.
3. When all pieces are done, the frame goes on.
4. In `kPostParallel`, each module puts its pieces together, on the main thread.
   Here it can change the world again.

There are two snapshots, one that is read and one that is filled for the next
frame. So a reader needs no lock.

No module has such work yet. The phase keeps its place in the frame, and the
engine calls nobody in it today.

The size of a piece matters. A piece of a few microseconds costs more to hand
over than it saves. One that takes half of the frame lets the other workers wait
for it.

### Work of many frames

Loading a ship goes through many steps: read the file, unpack it, send it to the
graphics card, make it known. None of them is worth a pause of the harbour (E3).

- **It is started and not waited for.** The task belongs to a nursery. Whoever
  started it owns the nursery, or has been given one that lives long enough.
- **Its steps run on workers. What comes between them runs on the main thread**,
  when the loop has nothing to do: after `kFrameEnd`, while it waits for the
  next frame, or while a module waits in its turn.
- **The result counts from a point that the module chooses.** The task leaves it
  where the module finds it, and the module takes it in one of its turns. So a
  ship does not appear in the middle of a phase. The player, for example, looks
  in each `kFrameStart` if its scene is ready.
- **`kAsyncPoll` is there for this**: a turn after the picture in which modules
  look at what has become ready, so that it is there at the beginning of the
  next frame. No module uses it yet, and it is empty today.

**The world has gone on in the meantime** (E7). Whoever takes a result asks
first if it is still wanted. The simplest way is to call off the task when
nobody wants it any more. A handle that knows if its thing is gone is the other.

**Until it is ready, something stands in for it**: a plain texture, or nothing.
The harbour does not wait for the ship, and a missing texture does not wait
either.

### Work that nobody waits for

A line of the log is handed over, and that is all (E4). Such work never touches
the world, and when it fails, the game does not notice. It has its own thread or
its own service, and ends with the engine.

### More work than time

A frame has a budget: at 60 pictures a second, 16.7 ms for the main thread and
as much for the graphics card (E10). After each frame, `kBudgetAdapt` compares.

- **Over budget**: what only makes the picture nicer is done less well or less
  often, for example distant shadows, fine particles, the light that walls throw
  on each other.
- **Under budget**: there is time for more of it, or for loading ahead.
- **Not at once.** One long frame means nothing. The change comes when several
  frames agree, and goes back later than it came. Otherwise the picture jumps to
  and fro between good and bad.

What decides about the game, such as physics or scripts, is never done less
well.

Today the budget is only shown. Nothing uses it yet.

### Walk through: a ship arrives

```mermaid
sequenceDiagram
  participant module as Harbour
  participant task as Task
  participant worker as Worker
  Note over module: 1. frame 100,<br/>gameplay
  module->>task: 2. start
  task->>worker: 3. read, unpack
  Note over module: 4. frames 101<br/>to 117
  worker-->>task: 5. done
  Note over task: 6. main thread,<br/>result is left
  module->>task: 7. ready?
  task-->>module: 8. the ship
  Note over module: 9. frame 118,<br/>scene mutation
```

1. The harbour's module learns that a ship is due.
2. It starts a task in its nursery, and its turn is over.
3. The task sends the reading to a worker, and waits. The main thread is free.
4. 17 frames are made. Cranes turn, crates fall.
5. The worker has finished during frame 117.
6. After the end of frame 117, the task goes on, on the main thread. It leaves
   the ship where the module will look for it.
7. The module looks in each frame.
8. In frame 118 there is something.
9. It puts the ship into the scene, in a phase in which it may. All places are
   computed after it, so the ship is at its berth in this picture.

**When it fails.** In step 4, the player leaves the harbour (E7). The module
ends, and its nursery calls off the task. The worker finishes reading, because
nobody can stop it by force. What it has read is thrown away. Step 6 does not
come.

### What is not so yet

The code departs from this design in these places:

- **Loading can read from the disk on the main thread**
  ([#144](https://github.com/abdes/DroidNet/issues/144)).

## Decisions

| #   | Decision                                                    | Why                                                                                            | Rejected                                                                                                                             |
| --- | ----------------------------------------------------------- | ---------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------ |
| D1  | Turns of modules run on one thread                          | A module reads and changes the scene without thinking of others. The order is always the same  | Modules run at the same time on several threads. Each node would need a lock, and faults would come and go                           |
| D2  | A turn is a coroutine                                       | A module can hand over heavy work in the middle of its turn, and the code still reads in order | Functions and callbacks. What belongs together would be spread over several places. Plain functions, the simplest: nobody could wait |
| D3  | Parallel work gets a copy, and writes to its own place      | No locks, and the result does not depend on who was faster                                     | Let it read the world itself. Whoever changes the world would have to wait for the last reader                                       |
| D4  | A result of many frames is taken by the module, in its turn | The world changes at points that are known                                                     | The task puts it into the world when it is ready. That can be in the middle of any phase                                             |
| D5  | Each task has an owner that outlives it                     | No task comes back to something that is gone                                                   | Let tasks run free. At the end of a session, nobody would know which are still on their way                                          |
| D6  | Jobs are asked to stop, and never stopped by force          | A thread that is stopped by force keeps its locks and its memory                               | Kill the thread                                                                                                                      |

## Limits

- **The main thread is what is scarce.** Everything that changes the world has
  to fit into one thread. What can be shared should only be computed there when
  it is small.
- **An endless loop in a turn stops everything.** Nobody can interrupt it.
- **There are as many workers as the application asks for**, and at most as many
  as the processor has threads. Jobs that wait for each other can use all of
  them up, so a job never waits for another one.

## Reference

| To do this                              | Use                                                                |
| --------------------------------------- | ------------------------------------------------------------------ |
| Compute something on a worker, and wait | `co_await pool.Run(function)`, the pool is in the frame context    |
| Do several things and wait for all      | `co::AllOf`                                                        |
| Start something and go on               | A [nursery](../../src/Oxygen/OxCo/README.md): `nursery.Start`      |
| Stop when it is asked for               | A function that takes a `ThreadPool::CancelToken`, and looks at it |
| Give others something in the snapshot   | `FrameContext::StageModuleData`, one of each type in a frame       |
