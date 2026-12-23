# Player

- **Purpose:** The program that runs one cooked scene as a game does, and tells
  whoever started it what happens.
- **Status:** Built.
- **Reviewed:** Not yet

[Launch](#launch) · [Command line](#command-line) · [Behavior](#behavior) ·
[Control and events](#control-and-events) · [Exit gates](#exit-gates)

The player runs a cooked scene through its active camera with scripting and
input, the way a shipped game would, and reports to whoever launched it. It
shows the scene exactly as it was made. How the scene is started, with its
camera and its input contexts, is [scene instantiation](scene-instantiation.md).

An SDK executable (`bin/Oxygen.Player.exe`) with a window, Vortex, input and
scripting, and no physics: it reads no physics sidecar. It is built on
`Oxygen.Host`, and its debug UI (console, command palette, viewport toolbar,
Play/Pause/Stop) and its pause and stop behaviour are specified in
[runtime host and debug UI](runtime-host.md).

## Launch

`Oxygen.Player.exe --launch <file>`; the file validates against
`oxygen.player-launch.schema.json`:

| Field            | Meaning                                                                                                                                                                 |
| ---------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `schema_version` | `4`.                                                                                                                                                                    |
| `mounts`         | Ordered cooked roots or PAK files (a `.pak` file), highest precedence last.                                                                                             |
| `scene`          | Scene virtual path, e.g. `/Content/Scenes/Level/Level.oscene`.                                                                                                          |
| `source_mounts`  | Source mount folders by mount name, which external scripts' mount paths name; enables source reload when non-empty.                                                     |
| `window`         | Title, `mode` (`windowed` or `borderless`), framebuffer size in physical pixels while windowed, VSync and frame cap (`0` is off, else frames per second); all optional. |
| `control`        | Optional; starts the control server below: `port` (`0`, the default, takes an ephemeral one) and `exit_when_owner_leaves` (default `false`).                            |

Relative paths are relative to the launch file's folder. A launch file that
breaks the schema, or names a mount or source mount folder that does not exist,
ends the process with an error naming the file, the value and the rule.

No setting persists between launches; the launch file is the whole input: the
player neither loads nor saves archived console variables or console history
(`EngineConfig::load_console_state` and `save_console_state` are both off).
Every Play reads the launch file again and takes its `mounts` and `scene`, so a
launcher that publishes content to new roots rewrites the file before Play.
`control` and `source_mounts` apply at launch only. `window` sets the window a
launch opens with; a launcher changes a running player's display mode, window
size, VSync and frame rate limit with `host.window.mode`, `host.window.size`,
`gfx.vsync` and `ngin.target_fps`. A borderless window covers its display at the
desktop resolution; its size applies once it is windowed again.

## Command line

`Oxygen.Player.exe -l <launch file> [options]`. The options are for runs that
somebody starts by hand, and override the launch file:

| Option                    | Effect                                                                                            |
| ------------------------- | ------------------------------------------------------------------------------------------------- |
| `-l`, `--launch <file>`   | The launch file; required.                                                                        |
| `-w`, `--resolution WxH`  | Client size.                                                                                      |
| `-F`, `--fullscreen`      | Full screen.                                                                                      |
| `-s`, `--vsync <bool>`    | VSync.                                                                                            |
| `-r`, `--fps <n>`         | Frame cap; `0` is off.                                                                            |
| `-f`, `--frames <n>`      | Stop after `n` frames.                                                                            |
| `-c`, `--cvar name=value` | Set a console variable at startup, parsed for its type; repeatable. An unknown name is a warning. |
| `--verify-hashes`         | Verify cooked content hashes when mounting.                                                       |
| `--control [port]`        | Start the control server on a loopback port; `0`, the default, takes an ephemeral one.            |
| graphics tooling, capture | `--debug-layer`, `--aftermath` and the frame capture options of `RuntimeCli`.                     |

`-v <level>` sets the log verbosity. `Examples/RenderScene/Tools/play` writes a
launch file for a cooked example scene and runs the player with it.

## Behavior

- Mounts the roots in order on its first frame, as a Play remounts them:
  prepared on the loop, a verified pak checked with awaited reads, the whole set
  committed or none of it. It then loads the scene, instantiates it with
  scripts, and renders through the scene's active camera every frame, so a
  script that moves or switches the camera moves the view. Aspect follows the
  window according to the camera's Auto/Fixed policy.
- A scene without an active camera, or a scene that fails to load, shows a
  message in the window and reports a lifecycle failure; the process stays up so
  the user can read it.
- A pak whose requirements the roots and paks mounted below it do not meet
  ([patch admission](../content/patch-resolution.md#compatibility-validation))
  is refused the same way, at launch or at a Play's remount: `scene_failed` with
  code `player.launch.dependency_missing`, a message naming the pak, and a
  `refusal` holding the pak and each failed requirement (mount, asset or
  texture, key, type, failure, and the type or mount found). Every other refusal
  of the mounts has its code too: `content_missing` (no such pak or index),
  `content_refused` (another format or version, corrupt or unverifiable),
  `source_key_conflict` (with a `refusal` naming both sources),
  `content_unreadable` (an I/O failure) or `mount_failed`, each under
  `player.launch.`. A refused launch begins no session.
- Input reaches the scene's mapping contexts. Closing the window, `ngin.quit`,
  or `oxygen.app.request_stop()` ends the process. The toolbar's Stop and
  `ngin.session.end` end only the play session
  ([runtime host](runtime-host.md#4-pause-frame-step-and-play-sessions)).

## Control and events

With `control` in the launch file, or `--control`, the player starts the
[control server](commands-and-remote-control.md#4-control-server): a launcher
reads the discovery file of the process it started, connects with `rpc.hello`
(as owner, when it set `exit_when_owner_leaves`) and runs commands as JSON-RPC
methods:

| Command                      | Effect                                                                                                                                                                                                                                                                                                                                                                    |
| ---------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `ngin.session.begin [scene]` | Reads the launch file again, remounts its cooked roots and PAK files as one prepared mount set and begins a session on `scene` (a scene virtual path; the launch file's scene when omitted); refused while one runs ([runtime host](runtime-host.md#44-session-lifecycle)). Replies with the load outcome: the scene and the camera it is viewed through, or the failure. |
| `ngin.pause`, `ngin.resume`  | Pause or resume the engine.                                                                                                                                                                                                                                                                                                                                               |
| `ngin.step [frames]`         | Simulates `frames` frames (default 1) and stays paused; replies once they have run.                                                                                                                                                                                                                                                                                       |
| `ngin.session.end`           | Ends the session; the process stays up. Replies once it has ended.                                                                                                                                                                                                                                                                                                        |
| `ngin.quit`                  | Ends the process.                                                                                                                                                                                                                                                                                                                                                         |

The toolbar's Play, Pause, Step and Stop run the same commands. The player
publishes these topics to the event log; their data is validated by
`oxygen.player-events.schema.json`, and `log` and `command` events come from the
control server:

| Topic        | Data                                                                                                                                                                |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `lifecycle`  | `session_started`, `scene_loaded`, `scene_failed` (with issues), `paused`, `resumed`, `session_ended`, `stopping`. `stopping` means the process is ending.          |
| `diagnostic` | A [script diagnostic](../scripting/script-diagnostics.md#what-a-diagnostic-says)                                                                                    |
| `gpu_work`   | A [GPU work summary](../vortex/gpu-work-summary.md#41-types), only when its `revision` changes (at most twice a second), while some client subscribes to `gpu_work` |
| `stats`      | `fps`, whole frames per second from the engine's sampled rate, when it changes (at most twice a second), while some client subscribes to `stats`                    |

A `scene_failed` is followed by `session_ended`, so the launcher can play again;
a play whose remount fails reports both too. While a client subscribes to
`gpu_work` the player holds a GPU timeline lease, released when the last
subscriber leaves; the lease survives sessions. When the owner disconnects and
`exit_when_owner_leaves` is set, the player stops.

Script diagnostics come from the scripting module's handlers (hook errors,
source reload) and from instantiation: attach problems are published after
`scene_loaded`, and a script whose compilation fails later is reported when it
fails (`SceneScriptAttachment`'s late diagnostic handler).

The `gpu_work` payload mirrors `GpuWorkSummary` field for field, with buckets
written as their catalog ids (`"base_pass"`), never enum values, and
`schema_version` from `GpuWorkSummary::kSchemaVersion`. The player module
serializes it on the engine thread when it sees a new `revision`; Vortex does
not know the event format.

## Exit gates

| ID    | Check                                                                                                                                                                                                                                       |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| SIP-1 | Instantiation tests for each record family, the starting camera and its first-camera fallback, the starting input contexts and their priorities, a missing asset and an unsupported record.                                                 |
| SIP-2 | RenderScene loads every maintained scene with the same result as before the move.                                                                                                                                                           |
| SIP-3 | The player loads a launch file, applies its window settings, renders through the starting camera with the starting input contexts active, follows a script's camera and context switches, and publishes lifecycle and log events.           |
| SIP-4 | A failing script in the player publishes its diagnostic; a source edit reloads it while running.                                                                                                                                            |
| SIP-5 | `ngin.session.end` ends the session and leaves the process ready for `ngin.session.begin`; `ngin.quit` ends the process cleanly; a bad launch file fails with a schema diagnostic.                                                          |
| SIP-6 | Subscribing to `gpu_work` produces schema-valid `gpu_work` events, one per summary revision; the last unsubscribe or disconnect stops them and releases the timeline lease; no `gpu_work` event is published before the first subscription. |
