# Replay

Records each session of a game, from its first tick to its last and through all
of its scenes, and plays it again for somebody to watch.

A game that decides everything in its ticks comes out the same when it gets the
same dice and the same input. So a recording is only the seed and the
[input snapshot](../Input/Docs/input-snapshot.md) of each tick. A replay is the
real game, and no film: the camera is free, and somebody can go on playing from
any moment.

A game that wants recordings registers the module, after the input system:

```cpp
engine.RegisterModule(std::make_unique<ReplayModule>(ReplayModule::Config {
  .workspace = engine.GetPathFinder().Workspace(),
  .present_scene = [&game] { return game.PresentStart(); },
  .play = [&game](const SceneStart& scene) { return game.Play(scene); },
}));
```

The [player](../../../design/runtime/player.md#launch-file) does so when its
launch file says `"recording": true`. A game that does not register it has none
of it, and no cost.

## Parts

| Part                              | It decides                                          | It refuses to                            |
| --------------------------------- | --------------------------------------------------- | ---------------------------------------- |
| [Replay module](ReplayModule.h)   | Whether the input of a tick is kept, or is replaced | Touch the input of the rest of the frame |
| [Recorder](Recorder.h)            | When ticks are written, and when to give up         | Hold up a tick                           |
| [Recording file](RecordingFile.h) | How ticks are packed                                | Know when they are written               |

In the tick, the module stands right behind the input system. Both are first in
their phase, and then the order of registration counts.

The tick only puts a pointer down. A thread of the recorder packs the ticks of
each second and writes them. A write to a growing file waits for the disk on
Windows, also when it is awaited, so neither the loop nor the
[thread pool](../OxCo/ThreadPool.h) does it.

## Recordings

A recording is made without being asked for, in the folder `recordings` of the
[workspace](../../../design/runtime/workspace.md). When all of them take more
than `replay.max_disk_mb`, the oldest go. `replay.keep` moves one to the folder
`kept-recordings`, where only people delete it.

A recording also knows which input actions the rules of the game have asked for,
in a tick. So a host can show what a player has done in the game, without all
that they did to look around.

To see a late moment, the replay begins in its scene, and runs up to it from
there. A scene has all that it needs for this: its path, its dice, and what the
scene before gave to it.

`help replay` in the console says which commands and variables there are.
Scripts have the most used ones as `oxygen.replay`. The rules of a game cannot
ask whether somebody watches, because they have to do the same as the first
time.

When the last recorded tick is over, or somebody takes over, the game goes on in
a recording of its own, which begins with what was watched. The key with which
they take over counts in the next tick.

## Ticks and frames

A recording counts ticks, from the first one of the session. It knows no frames.
The [number of the frame](../../../design/engine/frame.md) is that of the
program: it goes on while somebody watches, and never goes back, because the
graphics card, the memory that it has still to give back, and effects that need
the last picture all go by it. The same tick is in another frame each time that
it runs, and at 25 pictures a second in other ones than at 144. So the rules of
a game cannot ask for the number of the frame.

## Limits

- A replay is the game played again. After a change to its rules, it may go
  another way.
- To see a late moment of a level, the game runs all ticks of that level before
  it, as fast as the machine can. [Saved states](../../../ROADMAP.md#rt-11)
  would begin closer.
