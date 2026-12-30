# Oxygen Player

`Oxygen.Player` is a program that plays a cooked scene as a game would, with its
scripts, its physics and its input. Somebody who builds a scene uses it to try
the scene out. A tool, a test or an agent starts it and plays from outside.

## Playing a scene

An example of the engine is one command away. Cook it first, with `Tools/cook`:

```powershell
Examples/RenderScene/Tools/play CameraSwitch
```

Your own scene needs a launch file. It names the cooked content, and the scene
in it:

```json
{
  "schema_version": 6,
  "mounts": ["cooked"],
  "scene": "/Harbour/Scenes/Quay.oscene",
  "window": { "title": "Harbour", "width": 1600, "height": 900 }
}
```

```powershell
Oxygen.Player --launch harbour.json
```

Paths are relative to the folder of the launch file. `--help` lists all options,
and they win over the file.

The window stays open when the scene cannot be played, and says why. Correct it,
cook again, and click "play".

## Playing from another program

Add `--control`, and [connect](../Control/README.md#sending-a-command). A game
begins and ends with a command:

```json
{"jsonrpc":"2.0","id":2,"method":"ngin.session.end"}
{"jsonrpc":"2.0","id":3,"method":"ngin.session.begin","params":{"scene":"/Harbour/Scenes/Quay.oscene"}}
```

`ngin.session.begin` answers when the scene is there, or has failed:

```json
{
  "jsonrpc": "2.0",
  "id": 3,
  "result": {
    "data": {
      "state": "scene_loaded",
      "scene": "/Harbour/Scenes/Quay.oscene",
      "camera": "FrontCamera"
    }
  }
}
```

Without a `scene`, it plays the one of the launch file. Who subscribes to
`lifecycle` also hears of the games that others start and end.

## How it works

- **Each "play" is a session of its own.** It reads the launch file again,
  mounts the content again, and begins from nothing. The start of the program is
  a "play" too.
- **One session at a time.** End the one that runs before you begin the next.
- **The player does not know who listens.** It tells an interface how its
  sessions go, and the protocol makes events of it.

| Start reading at                              | What it is for                                                       |
| --------------------------------------------- | -------------------------------------------------------------------- |
| [`LaunchFile`](LaunchFile.h)                  | Reads and checks the launch file                                     |
| [`PlaySession`](PlaySession.h)                | One game: loads its content, plays it or fails, and ends             |
| [`PlayerModule`](PlayerModule.h)              | The module of the engine that begins sessions and shows their scenes |
| [`IPlayerListener`](IPlayerListener.h)        | What the player tells others                                         |
| [`PlayerProtocol`](Protocol/PlayerProtocol.h) | How this is written as JSON                                          |

`main_impl.cpp` puts them together on the [host](../Host/README.md).

## Where to go next

- [Player](../../../design/runtime/player.md): what happens in each situation,
  why it is built this way, and all fields, events and codes of failures.
- [Launch file schema](Schemas/oxygen.player-launch.schema.json) and
  [protocol schema](Schemas/oxygen.player-protocol.schema.json): what exactly is
  allowed, and what exactly is sent.
- [Workspace](../../../design/runtime/workspace.md): where the player keeps its
  settings, logs and pictures.
- [End-to-end tests](test/e2e/README.md): a driver that plays the real player by
  remote control, and a Python client to copy from.
