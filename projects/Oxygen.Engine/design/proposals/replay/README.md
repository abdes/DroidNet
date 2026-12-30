# Recording and replay

- **Purpose:** How each session of a game is recorded without holding it up, and
  how it is played again, kept and cleaned up.
- **Status:** Built, in [Oxygen.Replay](../../../src/Oxygen/Replay/README.md).
  [Saved states](../../../ROADMAP.md#rt-11) within a level are missing.
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [It stands on](#it-stands-on) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

A game that wants it has every session recorded, from the first tick to the
last. Nobody presses anything, and nobody notices. Whoever presses "Replay" sees
it again up to that moment, from any side, and goes on playing from any point of
it. A recording holds only what the players did in each tick, because the game
works out all the rest again. It is written to disk while the game runs, and the
tick never waits for it. It goes with them through all scenes. The most
important limit: a recording plays the game again, so it takes the game with
which it was made.

## Why

Somebody defends a lighthouse. In the twentieth minute, one last cannon stops
three giants. They call a friend: "Look at this!" But nobody has recorded it.
Next time they press "record" at the beginning, forget it, and have an hour of
nothing on the disk.

The one who makes the game needs the same thing for another reason. A tester
says that a bot walked through a tower. Nobody can make it happen again. If the
session were there, it could be watched on another computer, as often as needed,
and run each night to see whether it still goes wrong.

In scope: one machine and its players, in a game that decides everything
[in the tick](../frame/README.md). Not in scope: a film for others to see, which
programs for the screen do well; sending a recording to somebody; and saved
games.

## What happens

| #   | Situation                                                          | What happens                                                                                                                                            |
| --- | ------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | The game wants recordings, and somebody plays                      | The session is recorded from its first tick. Nothing shows it, and nothing gets slower                                                                  |
| S2  | They want to see it again                                          | They press "Replay". The game begins anew, plays the same up to the moment at which they pressed it, and the camera is free. It can go slower or faster |
| S3  | They want to go on from there                                      | They press "Take over", or a key that the game has chosen. It is their game from this moment                                                            |
| S4  | This game was a great one                                          | They keep it, with a name. It is never deleted to make room                                                                                             |
| S6  | They click into the city on the line of time                       | The replay begins in the city, with its dice and with the gold that came along. The island is not played before it                                      |
| S7  | They want to begin again                                           | They press "Restart". No other button does that                                                                                                         |
| S8  | They click on another moment of the same level                     | Forward, the game runs up to it. Backward, the level begins anew first. "Preparing replay" shows how far it is                                          |
| S9  | The game crashes                                                   | The recording is there, up to about the last second                                                                                                     |
| S10 | The disk is slow, or stands still                                  | The game goes on. When too much has piled up, this recording ends, and a message says so                                                                |
| S11 | The disk is full, or the folder cannot be written                  | The same. What was written can be watched                                                                                                               |
| S12 | The recordings are larger than they may be                         | The oldest go. Those that were kept stay                                                                                                                |
| S13 | One session alone is larger than that                              | Its recording ends, with a message. The game goes on                                                                                                    |
| S14 | They go from the level into the cave, back out, and on to the city | It is one session, and one recording. "Replay" shows all of it. The game goes from scene to scene by itself, as it did then                             |
| S15 | The file is damaged                                                | It plays up to the damage, and says so                                                                                                                  |
| S16 | Two copies of the game run                                         | Each writes its own file. Neither deletes the file of the other                                                                                         |
| S17 | The game does not want recordings                                  | There is no button for it, no file, and no cost                                                                                                         |

The [toolbar and the line of time](../../runtime/debug-ui.md) show it.

## It stands on

| What                                                | Where                                                                                                   | What it does here                                                                                                                                          |
| --------------------------------------------------- | ------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A tick has a number, a seed and an input of its own | [`Tick`](../../../src/Oxygen/Core/Tick.h), [`InputSnapshot`](../../../src/Oxygen/Input/InputSnapshot.h) | The snapshot never changes, so it can be kept without a copy                                                                                               |
| Files                                               | [`NativeFile`](../../../src/Oxygen/Serio/NativeFile.h)                                                  | It writes on the thread of the recorder, and waits there. A write that makes a file longer [is synchronous on Windows][extending], also when it is awaited |
| Folders for what a game writes                      | [`Workspace`](../../../src/Oxygen/Config/Workspace.h)                                                   | It has a folder for recordings, and one for those that are kept                                                                                            |
| A checksum                                          | [`Crc32`](../../../src/Oxygen/Base/Crc32.h)                                                             | Each part of a file has one                                                                                                                                |

## The idea

**The tick only puts a pointer down. All else happens beside the game.**

```mermaid
flowchart LR
  tick["Tick"] -->|pointer| batch["Batch"]
  batch -->|once a second| job["Pack and write,<br/>own thread"]
  job --> file[("Recording")]
  file --> watch["Watch"]
  file --> kept[("Kept")]
```

- What a tick got as its input never changes, so nothing has to be copied while
  the game waits.
- A file only grows. Each part of it is whole or not there, so a crash takes the
  last second and no more.
- To watch is to play. So to reach a moment, the game runs up to it, unseen and
  as fast as it can.

## Terms

- **Session**: from the moment at which somebody begins to play until they stop,
  through all scenes on the way.
- **Recording**: the file of one session, made by the engine by itself. The
  engine may delete it.
- **Kept recording**: one that a person wants to have for good. Only a person
  deletes it.
- **Batch**: the ticks that are not packed yet, about one second.
- **Run up**: to run ticks without showing them, to reach a moment.
- **Watching**: a replay runs. It ends with its last tick, or when somebody
  takes over.

## Design

### Parts

All are in the module [Oxygen.Replay](../../../src/Oxygen/Replay/README.md),
unless the table says otherwise.

| Part             | It decides                                                       | It refuses to                      |
| ---------------- | ---------------------------------------------------------------- | ---------------------------------- |
| Replay module    | Whether a tick's input is kept, or replaced                      | Hold up a frame for a file         |
| Recorder         | When a batch is packed and written, and when to give up          | Hold up a tick                     |
| Recording format | How ticks are packed, and what is in a file                      | Know when it is written            |
| `MakeRoom`       | Which recording goes when there are too many                     | Delete one that was kept           |
| Run up (Engine)  | How many ticks fit into a frame while nobody looks               | Leave out a tick, or a part of one |
| Host of the game | Whether the game wants recordings, and how its scene begins anew | Know how they are kept             |

### Who asks for it

A game asks once, when it registers the module. It is a feature of the game, and
not a moment in it:

```cpp
auto replay = std::make_unique<ReplayModule>(ReplayModule::Config {
  .workspace = workspace,
  .present_scene = [&game] { return game.PresentStart(); },
  .play = [&game](const SceneStart& scene) { return game.Play(scene); },
});
```

- **A game of its own** does this in its `main`, and gives its players the
  buttons and keys that fit it.
- **The [player](../../runtime/player.md)** does the same when its launch file
  has `"recording": true`. Whoever starts it, such as a tool, says so there for
  each "play".
- **Without it, the module is not registered** (S17). Its commands and its
  buttons are not there either.

A person can switch it off for themselves with `replay.record_sessions`. What
the game wants is the most that there is.

### In the tick

The module stands right behind the input system. In each tick it appends one
pointer to the batch. The room for a batch is there before the session begins,
so nothing asks the heap for memory in the tick.

**Promise:** it never waits, never writes and never fails. When the recorder has
given up, it returns at once.

### From the tick to the disk

The recorder has one thread, which writes. It sleeps until there is something to
do:

1. After 60 ticks, the module hands over the full batch and takes an empty one.
   This is a swap below a lock that nobody holds for longer than a swap.
2. The thread wakes up, packs the batch, and writes it to the end of the file
   with an ordinary write that waits for the disk.
3. It gives the empty batch back, and sleeps.

- **The loop never touches the file.** It is made, written and closed on that
  thread. A growing file is written synchronously on Windows, whichever way it
  was opened. Awaited on the loop, the whole game would wait for the disk, and
  nothing in the code would show it.
- **Nobody else waits either.** The
  [pool](../../../src/Oxygen/OxCo/ThreadPool.h) is shared by all that is loaded
  and compiled. A disk that stands still would take one of its threads.
- **One batch after the other.** So the parts are in the file in their order.
- **What piles up is limited** to 60 batches, a minute. After that the recording
  ends (S10). Its file is whole up to there.
- **The session ends**: the last batch is written while the next scene is
  loaded. The program ends: modules leave it without waiting for a coroutine,
  but a thread can be waited for. So the recorder writes what it has, and is
  gone.
- **It never asks the disk to be certain.** The file is for the case that the
  game crashes, and not the power of the house. To make certain blocks, and
  would be felt.

```mermaid
sequenceDiagram
  participant tick as Tick
  participant rec as Recorder
  participant pool as Writer thread
  participant disk as Disk
  loop 60 times
    tick->>rec: 1. pointer
  end
  rec->>pool: 2. batch
  tick->>rec: 3. next batch
  pool->>disk: 4. packed, written
  tick->>rec: 5. goes on
  disk-->>pool: 6. done
  pool-->>rec: 7. result
```

**When it fails (S11).** In step 6 the system says that the disk is full. The
recorder closes the file, tells the module, logs one error with the path, and
shows a message. The ticks go on. "Watch" plays what is there.

### The file

A file begins with what the game was, and then has parts, one after the other.
Each part has its length and its checksum.

| Part    | Holds                                                                | When                        |
| ------- | -------------------------------------------------------------------- | --------------------------- |
| Head    | Version of the format, length of a tick                              | First                       |
| Scene   | Its path, the seed of its dice, and what the scene before gave to it | Before its first tick       |
| Actions | The key and the name of each action. Its number is its place         | Before the first use        |
| Rules   | Which actions the rules of the game have asked for until now         | When they ask for a new one |
| Ticks   | One packed batch                                                     | Each second                 |

**A tick has only what differs from the one before.** For a row of ticks without
a change there is one number: how many. Values are kept with all their bits,
because a rounded one would make another game.

**A damaged part ends the file** (S15). The reader takes all parts before it.

**A session goes through many scenes.** The game changes the scene at the start
of a frame, so each tick belongs to exactly one. The first tick of the next one
begins a new part of the same file. What is in a scene is the business of the
game. An empty one without any input is recorded like all others: nothing
happens in it, for so many ticks.

### Watching

1. The file is read beside the loop, once nobody writes it any more.
2. The session begins with the first scene and its seed. Each tick gets its
   recorded input. The rules decide as they did then, so the game goes into the
   cave by itself. With the first tick there, its own seed and ticks come. A
   host that gives each scene a session of its own is told when to go on, and
   with what was given then.
3. All outside the tick gets the real input, so the camera is free.
4. After the last tick, or when somebody takes over, the game goes on. It is
   recorded as a session of its own, which begins with a copy of what was
   watched. Nobody can take over before the first tick, because there is no game
   yet.

**To reach a moment** (S6, S8), the replay begins in the scene of that moment,
and runs up to it. A scene can begin without those before it, because it has all
that decides it: its path, its dice, and what was given to it. So a click into
the city does not play the island. In the scene that is played, the replay only
runs ahead.

While it runs up, the engine runs ticks for 12 ms, makes a frame that says
"Preparing replay" with a bar, and goes on. The wait is never hidden: who knows
what the game does, waits gladly. "Stop" ends it. All of each tick runs: rules,
nodes and physics.

### Keeping

There is nothing to record, because all is recorded already. So there is no
button for it, and no part of a game that would have to be cut out. What is left
is to say that a recording must not be deleted (S4). Its file moves to the
folder `kept-recordings` as soon as nobody writes it any more.

### Cleaning up

There are two folders, so the rule is simple: **what is in `recordings` can go,
and what is in `kept-recordings` cannot.**

The recorder cleans up when a session begins, and after each 16 MiB that are
written. It adds up the sizes, and deletes the oldest recordings until all of
them are below `replay.max_disk_mb` (S12).

- The one that is written now is never deleted. When it reaches the limit alone,
  it ends (S13).
- One that another program has open is left out (S16). The system says so.
- It deletes only files with the ending of a recording. Whatever else is there
  stays.
- It says in the log which one has gone.

## Decisions

| #   | Decision                                                                  | Why                                                                                                                         | Rejected                                                                                                                                                                                                                                                                                     |
| --- | ------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | A whole session is recorded, and nobody has to ask                        | The great moment is over before somebody presses a button. Games with matches do it like this                               | Only from "Record" on, the simplest for the disk. It needs the whole game to be saved at that moment, and still misses what has just happened                                                                                                                                                |
| D2  | A recording is the input of the ticks                                     | A few bytes for a tick, the camera is free, and somebody can take over                                                      | Where everything was, in each tick. It fits a changed program too, but is much larger, and nobody can go on playing                                                                                                                                                                          |
| D3  | The input is packed and written once a second                             | A crash takes a second. One write in a second is nothing for a disk                                                         | Each tick: 60 writes. Or at the end, the simplest: a crash takes everything                                                                                                                                                                                                                  |
| D4  | One thread of its own packs and writes, with a write that waits           | It is the only one that waits, and has nothing else to do. It can be waited for at the end, and is the same on every system | Await the write on the loop, as the assets are read. A write that makes the file longer is [synchronous on Windows][extending], so the loop would wait. Or a job on the thread pool, which says itself that it must not wait for a disk: when all its threads do, nothing is loaded any more |
| D5  | When the disk cannot follow, the recording ends                           | The game is worth more than its recording                                                                                   | Wait for the disk. Or leave out ticks: the rest would be worth nothing                                                                                                                                                                                                                       |
| D6  | To reach a moment, the game runs up to it from the beginning of its scene | The beginning of a scene is a saved state that costs nothing: its path, its dice, and what was given to it                  | Save the whole game now and then, and begin there. It is faster within a long level, and needs every node, every variable of a script and the physics to be saved. It can be added later without a change for anybody who watches. Or run up from the first scene: an hour takes minutes     |
| D7  | A game asks for it when it registers the module                           | It is a feature. Whether a script runs in time must not decide it                                                           | A function for scripts. It could be too late, and was                                                                                                                                                                                                                                        |
| D8  | The engine deletes only recordings that nobody has kept, the oldest first | It has made them itself. What a [person has kept](../../runtime/workspace.md#decisions), it never deletes                   | One limit for both. The best game of last year would go for the worst hour of today                                                                                                                                                                                                          |
| D9  | No button to record, and no clips                                         | All is recorded, so such a button would say something that is not true                                                      | A button that marks a part of a recording. The part needs all before it anyway, and the line of time goes to each moment                                                                                                                                                                     |

## Limits

| What                      | How much                                                                        | What follows                                                                          |
| ------------------------- | ------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| Time in the tick          | Below 1 µs, without a call to the heap                                          | Only a pointer is kept                                                                |
| Time to hand over a batch | Below 5 µs, once a second                                                       | Only a swap, and to wake a thread                                                     |
| Memory                    | One minute of batches                                                           | Then the recording ends                                                               |
| Disk                      | 1 GiB for all recordings, unless somebody says otherwise                        | The oldest go                                                                         |
| Length of a session       | Hours                                                                           | Nothing is kept in memory for the whole session                                       |
| Running up                | As fast as the ticks are. A game whose tick takes 0.5 ms has 30 times real time | The end of a long level needs patience. When that is too much, saved states come (D6) |
| Players                   | Several on one machine, or from other machines                                  | The input of a tick has them all                                                      |

## Proof

| Shows         | Given, when, then                                                                                                                   | How                                                  |
| ------------- | ----------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------- |
| S1            | 10,000 ticks with a disk that never answers. No tick waits, and none asks the heap                                                  | Unit test with a device that stands still, benchmark |
| S2            | A game with clicks, played at 144 pictures and watched at 25 and 60. The same events in the same ticks                              | Test of the whole program                            |
| S3            | Somebody takes over in the middle. The key counts in the next tick, and the new session can be watched from its beginning           | Unit test                                            |
| S4            | A recording is kept while it is written, and another game is played. It is there by its name, and is the same game                  | Unit test                                            |
| S6            | A game over four scenes, and a click into the last one. It begins there with the same dice, and what was given to it                | Unit test                                            |
| S7            | "Restart" begins the scene anew, and no other button does                                                                           | Unit test                                            |
| S8            | Forward and back on the line of time. The tick that is shown is the one that was chosen, and the game in it is the same             | Unit test                                            |
| S9, S15       | A file that is cut off at each of its bytes. The reader gives all whole parts before, and never fails                               | Unit test                                            |
| S10, S11      | A device that is slow, full, or refuses. The game goes on, one message comes, and the file can be read                              | Unit test                                            |
| S12, S13, S16 | Recordings of several sizes, one of them open. The oldest go until the rest fits. The open one stays                                | Unit test                                            |
| S14           | A game goes through three scenes, and an empty one between them, and is watched. The same dice and input in all ticks, and one file | Unit test                                            |
| S17           | A program without the module has no command, no file and no button                                                                  | Unit test                                            |

## Impact

- **Launch file of the player**: a new field `recording`, and so a new version.
  Tools that write it follow.
- **[Workspace](../../runtime/workspace.md)**: two more folders, `recordings`
  and `kept-recordings`. Its rule that the engine deletes nothing that a person
  has saved stays, and says that recordings are not saved by a person.
- **[The frame](../frame/README.md)**: a frame can run ticks for a given time.
- **Input**: a snapshot can be made from what a file has.
- **Scripts**: `oxygen.replay` loses `record`, and keeps `watch`, `take_over`
  and `is_watching`.
- **Commands**: `replay.record` and `replay.stop` go.
- **Tower defence**: its script asks for nothing any more. R watches.

## Reference

### Variables

| Variable                 | Usual value | What it says                                                                         |
| ------------------------ | ----------- | ------------------------------------------------------------------------------------ |
| `replay.record_sessions` | true        | Whether sessions are recorded, in a game that wants it. Counts from the next session |
| `replay.max_disk_mb`     | 1024        | How much all recordings may take, in MiB. The least is 1                             |
| `replay.show_timeline`   | true        | Whether the line of time is shown while somebody watches                             |

All of them are saved with the settings of the game.

### Commands

| Command                 | What it does                                                                                       |
| ----------------------- | -------------------------------------------------------------------------------------------------- |
| `replay.state`          | What goes on now: recording or watching, the file, its size, the tick, and what waits for the disk |
| `replay.list`           | All recordings, the newest first, and which of them were kept                                      |
| `replay.watch [file]`   | Plays this game again up to now, or a recording by its name                                        |
| `replay.take_over`      | Ends watching, and the game goes on from here                                                      |
| `replay.seek <time>`    | Goes to a moment, such as `1:20` or `+10`                                                          |
| `replay.speed <factor>` | How fast it is watched, from 0.1 to 4. Only while watching                                         |
| `replay.keep [name]`    | This recording is never deleted to make room                                                       |
| `replay.delete <file>`  | Deletes a recording, also one that was kept                                                        |
| `replay.clean`          | Deletes all recordings but the present one and those that were kept                                |
| `ngin.session.restart`  | Plays the scene anew. It belongs to the player, and needs no recording                             |

A plain name is a file in `kept-recordings` or `recordings`, as
[everywhere](../../runtime/workspace.md#a-plain-name).

### Folders

| Folder            | Who writes | Who deletes                  | Ending  |
| ----------------- | ---------- | ---------------------------- | ------- |
| `recordings`      | The engine | The engine, the oldest first | `.orec` |
| `kept-recordings` | People     | People                       | `.orec` |

[extending]:
  https://learn.microsoft.com/en-us/troubleshoot/windows/win32/asynchronous-disk-io-synchronous
