# Coroutines

- **Purpose:** Why everything in Oxygen that takes time is a coroutine, and what
  this means for whoever writes a part of the engine or a game.
- **Status:** Built.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A game waits all the time: for the next frame, the disk, the graphics card, a
window, another program. In Oxygen, all of this waiting is written in the same
way, with `co_await`, and from top to bottom in one function. The loop that
makes the frames is a coroutine, and so are the turns of its modules, the passes
of the renderer, a loading scene, a command and a connection. They share one
thread, so they need no locks. Each one has an owner, who can call it off, and
who hears when it fails.

## Why

Somebody presses "play". The files of the harbour have to be mounted. The scene
is read, then everything that it uses. Then its nodes are made, then its scripts
are compiled. This takes two seconds, or a hundred frames, and in each of them
the picture must be made.

Without coroutines, this is a machine of states. There is a flag for each step,
and in each frame somebody looks which flag is set. Each step ends in a callback
that sets the next one. Nobody can read in one place what "play" does.

Then the player presses "stop" in the middle. Which callbacks are still to come?
What have they got hold of? Is the harbour that they want to finish still there?
This is where such engines crash, now and then, and never for the developer.

What one wants to write is the story:

> Mount the files. Load the scene. Build it. If somebody presses "stop", forget
> it.

## What happens

| #   | Situation                                                  | What happens                                                                           |
| --- | ---------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| C1  | A task needs the next frame, a file or the graphics card   | It waits with `co_await`. The picture goes on, and later it continues in the next line |
| C2  | It needs ten things at once                                | It starts all of them and waits until the last has come                                |
| C3  | It waits for a scene, or for "stop", whichever comes first | It waits for either. The other one is called off                                       |
| C4  | Ten others want the same script compiled                   | It is compiled once, and all of them wait for this one                                 |
| C5  | The owner of a task goes away                              | The task ends where it waits. What it holds is given back, as at the end of a function |
| C6  | A task fails                                               | The exception comes out where somebody waits for it                                    |
| C7  | Nobody waits for it                                        | Its owner calls off the others that it owns, and gets the exception                    |
| C8  | A task computes for a long time and never waits            | Everything else stands still. It has to give this work to a [worker][workers]          |
| C9  | A task looks at the harbour, waits, and looks again        | It is another moment. Others have been there. It must not rely on what it saw before   |

[workers]: execution-model.md#four-kinds-of-work

## The idea

**Whatever takes time is a function that waits, on one thread, and belongs to
somebody.**

Three rules follow, and they belong together:

- **It waits and does not block.** While one waits, the thread does the work of
  the others.
- **One thread.** Between two `co_await`, nobody else touches the world. So one
  can read and change it without a lock.
- **It has an owner.** No task lives longer than what it was started for.

Each one is worth little without the others. Coroutines on several threads need
locks. Coroutines without an owner are callbacks in disguise: nobody knows which
are still to come.

```mermaid
flowchart LR
  host["Host"] --> engine["Engine"]
  engine --> loop["Frame loop<br/>turns, passes"]
  engine --> loader["Asset loader<br/>loads"]
  engine --> compiler["Script<br/>compiler"]
  host ---> windows["Platform<br/>windows, keys"]
  host ---> remote["Control server<br/>connections"]
  host ---> play["Player<br/>loading a scene"]
```

This tree is the running program. When a box goes, everything below it has gone
before.

What does not wait is a plain function. A coroutine is for waiting, and not a
style.

## Terms

- **Coroutine**: a function that can stop at a `co_await` and continue there
  later, with all its local variables.
- **Task**: a coroutine that has been started.
- **Nursery**: the owner of tasks. It is not over before all its tasks are.
- **To call off**: to ask a task to end. It ends at the point where it waits.
- **Live object**: an object that has tasks of its own, in a nursery of its own,
  such as the engine or the asset loader.
- **Loop**: what runs on the main thread when nobody has anything to do. It
  looks for what has happened, and lets those continue who have waited for it.

## Design

### Parts

| Part                                                   | It decides                                            | It refuses to                            |
| ------------------------------------------------------ | ----------------------------------------------------- | ---------------------------------------- |
| [OxCo](../../src/Oxygen/OxCo/README.md)                | How tasks wait, end and fail                          | Know what a frame or a game is           |
| [Nursery](../../src/Oxygen/OxCo/Nursery.h)             | When its tasks are over                               | Let go of one that is still running      |
| [Live object](../../src/Oxygen/OxCo/LiveObject.h)      | Which tasks of its own it needs                       | Run before somebody has given it a place |
| [Loop of the host](../../src/Oxygen/Host/RunHost.cpp)  | When to look for files, sockets and windows           | Make frames                              |
| [Engine loop](../../src/Oxygen/Engine/AsyncEngine.cpp) | When a frame begins, and [whose turn it is](frame.md) | Have the main thread for itself          |

What they promise:

- A task continues on the thread on which it has waited, whoever has done the
  work.
- Between two `co_await`, no other task runs.
- When a nursery is over, none of its tasks is left, whether they have finished,
  failed or been called off.
- A task that is called off gives back what it holds. Its local variables are
  destroyed in order, as when an exception goes through.
- An exception is never lost. It comes out at whoever waits, or at the owner.

### One way to wait for everything

The value is not that one thing can be waited for. It is that everything can, in
the same way, and so everything can be put together:

| To wait for                     | One writes                               | In the engine                                                                     |
| ------------------------------- | ---------------------------------------- | --------------------------------------------------------------------------------- |
| The next frame                  | `co_await NextFrame()`                   | [Commands](../../src/Oxygen/Control/CommandDispatcher.h) that take several frames |
| That all others had their turn  | `co_await async.NextTurn()`              | The engine loop [between two frames](time.md#how-fast-frames-follow-each-other)   |
| A time                          | `co_await async.SleepFor(100ms)`         | The engine loop until its next [beat](time.md#how-fast-frames-follow-each-other)  |
| A file or a socket              | `co_await file.async_read_some_at(…)`    | The asset loader, the control server                                              |
| A computation on a worker       | `co_await pool.Run(…)`                   | Decoding, compiling scripts                                                       |
| The graphics card               | `co_await Until(fence >= value)`         | [Uploads][uploads], [reading back images][readback]                               |
| An asset with all that it needs | `co_await loader.LoadAssetAsync<…>(key)` | [Loading](../content/asset-loader.md)                                             |
| A window, a key, the user       | `co_await windows.LastWindowClosed()`    | The host, which then gives the command to quit                                    |
| The end of the engine           | `co_await engine.Completed()`            | The host                                                                          |
| All of these                    | `co_await AllOf(a, b)`                   | The turns of the modules in a [phase](execution-model.md#the-turn-of-a-module)    |
| The first of these              | `co_await AnyOf(a, stop)`                | Everything that can be called off                                                 |

[uploads]: ../vortex/upload.md
[readback]: ../../src/Oxygen/Graphics/Common/ReadbackManager.h

A socket does not know what a graphics card is. Still one can wait for "the
image has been read back, or the client has gone", in one line, and what is left
over is called off (C3).

### What code looks like

The command `ngin.step` lets a paused game go on by some frames, and answers
when they are over. Shortened, it is
[this](../../src/Oxygen/Control/CommandDispatcher.cpp):

```cpp
auto Step(std::uint32_t frames) -> co::Co<CommandResult>
{
  engine_->Step(frames);
  do {
    co_await NextFrame();
  } while (engine_->GetPendingSteps() > 0U);
  co_return CommandResult::Success("stepped");
}
```

It lives for as many frames as it takes. There is no object that remembers how
far it is, no function that is called in each frame, and no list in which it has
to be entered. The local variables are the memory, and the line is the state.

If the client who has sent the command goes away, the command is called off, and
ends in the line with `co_await` (C5). The command contains no line for this.

### Everything is made of it

**The frame loop** is one coroutine with a `while` in it. Its phases are awaited
one after the other. That is why the end of a phase means that everybody is
done. It has no thread of its own, and no right of its own: while it waits for
the next beat, all others have their turn.

**The turn of a module** is a coroutine
([when it may wait](execution-model.md#the-turn-of-a-module)). It can hand over
heavy work in the middle, and use the result in the next line.

**The renderer.** A pass prepares and draws in coroutines, and
[the render graph is a coroutine](../vortex/architecture.md#512-rendergraph-coroutine-identity-and-ue5-positioning):
the author writes down what is drawn, in order, and it can wait between two
passes. Nothing is first declared and then worked out by somebody else. A stage
that only records commands has nothing to wait for, and is a plain function.

**Loading** follows what an asset needs. A material starts all its textures in a
nursery and is ready when the last one is (C2). Who asks for something that is
already on its way joins the wait (C4). That a texture may need a file, a worker
and the graphics card is not visible from outside.

**Commands, connections, the watch over script files, the windows** are loops
that wait: "wait for the next event, handle it, again". Each is written as if it
had the computer for itself.

The [cooker](../cooking/README.md) works the same way, on a loop and a thread of
its own.

### Owners

**A task is started in a nursery.** Whoever can start one says by this who has
to wait for it. Usually this is one of three:

| The task                             | Its nursery                        | It ends at the latest        |
| ------------------------------------ | ---------------------------------- | ---------------------------- |
| Is a part of a function              | Opened in the function             | When the function returns    |
| Belongs to an object                 | The one of the live object         | When the object is stopped   |
| Is work of a module over many frames | The one that the host has given it | When the module calls it off |

**A live object comes to life in two steps.** It is made, and then its nursery
is opened in the one of its owner, with `ActivateAsync`. Only then can it `Run`.
So the tree above is not a drawing. It is built in this way when the
[engine starts](start-and-stop.md#starting), and taken down in the opposite
order.

**To call off is normal** (C5), and not an error. A task that waits is ended
where it waits. A task that must not be interrupted, because half of its work
would be worse than none, says so: `NonCancellable`. What runs on a worker
cannot be ended. It is asked, and its result is thrown away.

**A failure goes to the owner** (C7). If it goes on being the affair of nobody,
it comes to the host, and the program ends with this error. So whoever starts a
task in the nursery of the host catches in the task what is their affair. A
scene that cannot be loaded ends the session, and not the program.

### Walk through: "play", and then "stop"

```mermaid
sequenceDiagram
  participant frames as Frame loop
  participant player as Player
  participant task as Loading
  participant loader as Asset loader
  frames->>player: 1. session begins
  player->>task: 2. start
  task->>loader: 3. scene?
  Note over frames: 4. 60 frames
  loader-->>task: 5. scene
  Note over task: 6. next line:<br/>build it
  task->>loader: 7. all it uses?
  Note over frames: 8. 20 frames
  frames->>player: 9. session ends
  player->>task: 10. stop
  Note over task: 11. ends here,<br/>gives all back
```

1. At the beginning of a frame, the player is told that a session begins.
2. It starts one task that loads the scene, and its turn is over.
3. The task asks for the scene, and waits for it or for "stop".
4. The frame loop does not know that there is such a task.
5. Between two frames, the scene is there.
6. The task continues in the next line. All that it has found out is still in
   its variables.
7. It makes the nodes, and waits for the meshes and scripts.
8. The picture goes on.
9. The player has pressed "stop".
10. The player triggers "stop", for which the task has been waiting as well.
11. The task ends in the line in which it is. Half a harbour is destroyed, in
    order. No flag has to be reset. What the loader has already begun is
    finished, and nobody takes it.

**When it fails.** In step 5, the file is damaged. The task learns this in the
line in which it asked for the scene (C6). It leaves the reason where the player
will find it in its next turn. The player ends the session, and the harbour is
not shown. All frames in between have been made.

## Decisions

| #   | Decision                                              | Why                                                                          | Rejected                                                                                                                                              |
| --- | ----------------------------------------------------- | ---------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Coroutines everywhere, from the loop down             | Everything can wait for everything, without a bridge in between              | Only at the edge, for loading or for scripts, over an engine of callbacks. Each border would need a translation, and lose who owns what               |
| D2  | All tasks of the engine on one thread                 | No locks. What is read is true until the next `co_await`                     | Let tasks continue on any thread. Each line could then be a race                                                                                      |
| D3  | Each task has an owner that outlives it               | At the end of a session or of the engine, it is certain that nothing is left | Start and forget, the simplest. It works until the first "stop"                                                                                       |
| D4  | To call off is built in                               | "Stop" needs no code in what is stopped                                      | A flag that each task has to look at. Whoever forgets it goes on                                                                                      |
| D5  | Rendering is written in the order in which it happens | Whoever reads it knows what the graphics card does                           | Declare passes, and let a graph put them in order and place the barriers, as in Unreal. It saves some barriers, and takes the control from the author |
| D6  | One library, OxCo, taken from Corral and adapted      | Owners, calling off and failing are hard to get right, and had been          | Write one, or use the bare coroutines of C++. They have no owner, no way to call off, and no way to wait for two things                               |

## Limits

- **A task that does not wait holds up everybody** (C8). This includes the
  picture. Work of more than about a millisecond belongs on a worker.
- **After a `co_await`, the world is another one** (C9). A node can be gone, a
  scene exchanged. Whoever continues asks again. Within a turn, the phase does
  not end before the turn does, so only the other modules of this phase can have
  changed something.
- **What a task gets must live as long as it does.** A reference to a variable
  of the caller is a trap, when the caller does not wait. Values and owners are
  safe.
- **Each running coroutine takes some memory from the heap.** This is nothing
  for a load or a turn. For each of 10,000 crates in each frame, it would be too
  much.

## Reference

How each part of the library is used is in
[OxCo](../../src/Oxygen/OxCo/README.md) and its documents on
[live objects](../../src/Oxygen/OxCo/Docs/live-objects.md),
[files and sockets](../../src/Oxygen/OxCo/Docs/async-io.md) and the
[thread pool](../../src/Oxygen/OxCo/Docs/thread-pool.md).

| Need                                         | Use                                   |
| -------------------------------------------- | ------------------------------------- |
| A function that can wait                     | `co::Co<T>`                           |
| Something happens once, and some wait for it | `co::Event`                           |
| Something happens again and again            | `co::ParkingLot`                      |
| A value, and to wait until it is as wanted   | `co::Value`, with `Until`             |
| Hand over items from one task to another     | `co::Channel`, `co::BroadcastChannel` |
| At most so many at a time                    | `co::Semaphore`                       |
| Several wait for the same result             | `co::Shared`                          |
| Owning tasks                                 | `co::Nursery`, `co::LiveObject`       |
