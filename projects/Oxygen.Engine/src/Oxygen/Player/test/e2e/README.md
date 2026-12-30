# End-to-end tests of the player

They start the real `Oxygen.Player`, drive it by
[remote control](../../../../../design/runtime/remote-control.md) as a person or
another program does, and check what it shows and answers. They run on the
desktop, with the graphics card, and are no part of `ctest`.

## Run

Build `Oxygen.Player`, `Oxygen.Cooker.ImportTool` and `oxygen-engine-content`
first. From the root of the repository:

```powershell
uv run --locked --no-sync --no-active python projects/Oxygen.Engine/src/Oxygen/Player/test/e2e/run.py
```

Name scenarios to play only these: `console`, `mouse`, `game`, `sessions`,
`views`, `debug-ui`, `variables`, `connection`, `statistics`, `scripts`,
`captures`.

| Option                | What for                                                              |
| --------------------- | --------------------------------------------------------------------- |
| `--display 2`         | The window opens on the second display                                |
| `--ask`               | Tells what you will see, and waits for Return before each scenario    |
| `--keep-open`         | Leaves the player open, and tells its number                          |
| `--join <number>`     | Plays in a player that is open already                                |
| `--build`, `--config` | Another build tree, or another configuration than `Release`           |
| `--output`            | Another folder for the results                                        |
| `--renderdoc`         | Where `renderdoc.dll` is. Only `captures` starts a player that has it |

The window does not take the focus. `console` and `mouse` move the mouse of the
machine, and type: keep your hands off while they play.

## Results

Each run has a folder of its own in `out/player-e2e`, and nothing is deleted:

```text
20261228-221530/
├── cooked/                  the scenes, cooked for this run
├── launch.json
└── workspace/               the workspace of the player
    ├── captures/            pictures
    ├── logs/
    │   ├── engine.log           what the player has logged
    │   └── remote-control.log   every request, answer and event, complete
    ├── scripts/
    └── settings/
```

The scenario `captures` has its own `workspace-renderdoc`.

A command that no scenario runs is a fault of a full run.

## Files

| File                                   | What is in it                                                       |
| -------------------------------------- | ------------------------------------------------------------------- |
| [`remote_player.py`](remote_player.py) | A running player: start or join it, send, read, take pictures       |
| [`scenarios.py`](scenarios.py)         | What is played, and what has to come out                            |
| [`window.py`](window.py)               | The window of the player, and other programs, as Windows knows them |
| [`run.py`](run.py)                     | The command line                                                    |

The scenes are the examples
[`PlayerValidation`](../../../../../Examples/Showcase/Content/Scenes/PlayerValidation/README.md)
and `PhysicsDomains`.
