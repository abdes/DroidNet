# The editor's engine on the host

- **Purpose:** How the editor starts, reaches and ends the engine that draws its
  viewports.
- **Status:** Proposed. [#31](https://github.com/abdes/DroidNet/issues/31)
- **Reviewed:** Not yet

The editor starts its engine the way every other program does: with the engine's
host. Today it has a copy of the host's start and end, and the copy lacks what
the host has learned since: it takes no commands, and two editors overwrite each
other's variables. The copy goes. What is special about the editor, that it has
no window and starts and stops its engine from another thread, becomes options
of the host. A program has remote control only when it asks for it, so nothing
opens in a game.

[Why](#1-why) · [What happens](#2-what-happens) · [Today](#3-today) ·
[The idea](#4-the-idea) · [Terms](#5-terms) · [Design](#6-design) ·
[Decisions](#7-decisions) · [Limits](#8-limits) · [Proof](#9-proof) ·
[Impact](#10-impact)

## 1. Why

A lighting artist has the Harbor project open in two editors, to look at two
scenes side by side. In the first one they turn the contact shadows off for
good, because their computer is slow. They close it, and an hour later the
second one. The next morning the shadows are back. The second editor has written
its own values over those of the first, without a word.

The same artist asks a colleague how to switch the fog off for a moment. In the
running game one types a line. In the editor nobody can: its engine does not
listen to anyone.

Both work in every other program that is made with the engine. They were solved
once, in the part that starts those programs, and the editor does not use it.

**In scope:** starting and ending the editor's engine, telling why it did not
start, saving its variables, and letting the editor send it commands.

**Not in scope:** what the author does with commands, which is
[commands and variables](../engine-console/README.md); scenes, views and
surfaces, which stay as they are in
[runtime integration](../../preview/runtime-integration.md); remote control of a
game, which is the engine's
[remote control](../../../../Oxygen.Engine/design/runtime/remote-control.md).

## 2. What happens

Only S4, S5 and S6 change what somebody sees. They use the message of the
viewport and the log in Output as these are today, so there is no mockup.

| #   | Situation                                               | What the person does and sees                                                                                                                            |
| --- | ------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | A project is opened                                     | The viewports draw it, as today                                                                                                                          |
| S2  | The editor is closed, or the engine is restarted        | The engine ends, and what was changed in its variables is kept                                                                                           |
| S3  | The project is closed while the engine is starting      | The start is called off. No error is shown                                                                                                               |
| S4  | The engine cannot start: no suitable graphics card      | The viewport says so with the engine's own reason, and offers Retry. Today it says "Failed to create engine context.", and the reason is only in the log |
| S5  | A second editor runs                                    | It reads the saved variables and saves none. Output says so in the engine's words. What the first one has changed stays                                  |
| S6  | The engine ends by itself, or is told to with a command | The viewport says that it has stopped, and offers Retry                                                                                                  |
| S7  | The editor sends its engine a command                   | It runs, and the editor gets the answer                                                                                                                  |
| S8  | A game is started, by Play or by a player               | It has remote control when its launch asks for it, as today, and otherwise none                                                                          |

## 3. Today

What is there and is used as it is:

- **The host starts and ends a program.**
  [`RunHost`](../../../../Oxygen.Engine/src/Oxygen/Host/RunHost.cpp) starts the
  platform, the graphics and the engine, then the dispatcher of the commands and
  the modules of the program. It brings everything down in the opposite order,
  whatever has failed.
- **The host opens remote control only when it is asked to**, by
  [`HostConfig::control`](../../../../Oxygen.Engine/src/Oxygen/Host/HostConfig.h)
  or `--control`. The player sets it when its launch file has it.
- **The host runs inside another program.** It
  [can be run on a second thread](../../../../Oxygen.Engine/design/runtime/host.md#a-program-inside-another-one),
  without a window and with the graphics card. It tells when the engine has
  started, when it ends and why it has failed, and can be stopped at any time.
- **The host locks the saved variables**, so that a second copy of a program
  does not save over the first.
- **The editor supervises its engine.**
  [`EngineService`](../../../../Oxygen.Editor.Runtime/src/Engine/EngineService.supervision.cs)
  notices when the loop ends, and says why.

What is in the way:

- **The editor has a copy of the host.**
  [`EngineRunner.cpp`](../../../../Oxygen.Engine/src/Oxygen/EditorInterface/EngineRunner.cpp)
  has an event loop, a start and an end of its own. It has no dispatcher, no
  remote control and no lock.
- **It is started in two steps.** `CreateEngine` loads the graphics and creates
  the engine on the UI thread. The
  [interop](../../../../Oxygen.Editor.Interop/src/EngineRunner.cpp) then adds
  the renderer and the editor's module, and `RunEngine` runs it on a thread of
  its own. `RunHost` does all of it in one call.
- **A failure loses its reason.** `CreateEngine` writes it to the log and
  returns nothing.
- **Settings are given to an engine that does not run yet.**
  [`PreviewSettingsService`](../../../../Oxygen.Editor.LivePreview/src/Settings/PreviewSettingsService.cs)
  applies them when the engine is ready and again when it runs. The first time
  works only because the engine and its modules already exist.
- **The editor's engine has no workspace.** The host needs one.

## 4. The idea

**The editor is one more program of the host, and what is special about it is an
option that any program could set.**

```mermaid
flowchart LR
  service["Engine<br/>service"] --> interface["Editor<br/>interface"]
  player["Player"] --> host["Host"]
  examples["Examples"] --> host
  interface --> host
  host --> engine["Engine"]
  host -. when asked .-> control["Remote<br/>control"]
```

What follows from it:

- What the host learns tomorrow, the editor has tomorrow.
- The engine knows nothing of the editor. The host has options, and no case for
  one program.
- Remote control stays a decision of the program, in one place for all of them.

## 5. Terms

- **Host:** the part of the engine that starts and ends a program, as in
  [its design](../../../../Oxygen.Engine/design/runtime/host.md).
- **Editor's engine:** the engine that draws the viewports, in the process of
  the editor. There is at most one.
- **Ready:** the editor has said how its engine shall be started. Nothing of it
  exists yet. This is less than today, where the engine exists.
- **Running:** the platform, the graphics and all modules are there, and frames
  are made. Only now can it be given settings, scenes and commands.
- **Windowless:** without a window of its own, but with a graphics card. The
  editor's engine is always windowless.

## 6. Design

### Parts

| Part                                                                                      | Module                           | It decides                                         | It refuses to                    |
| ----------------------------------------------------------------------------------------- | -------------------------------- | -------------------------------------------------- | -------------------------------- |
| [Host](../../../../Oxygen.Engine/src/Oxygen/Host/RunHost.cpp)                             | Engine, `Oxygen.Host`            | What is started, in which order, and how it ends   | Know which program it runs       |
| [Command line](../../../../Oxygen.Engine/src/Oxygen/Host/RuntimeCli.cpp)                  | Engine, `Oxygen.Host`            | What `--headless` means                            | Start anything                   |
| [Editor interface](../../../../Oxygen.Engine/src/Oxygen/EditorInterface/EngineRunner.cpp) | Engine, `Oxygen.EditorInterface` | The host options of a windowless engine            | Start or end parts of the engine |
| [Engine runner](../../../../Oxygen.Editor.Interop/src/EngineRunner.cpp)                   | `Oxygen.Editor.Interop`          | Which modules the editor adds, and on which thread | Decide the order of the start    |
| [Engine service](../../../../Oxygen.Editor.Runtime/src/Engine/EngineService.cs)           | `Oxygen.Editor.Runtime`          | When the engine runs, and what the author is told  | Know how it is started           |

### What the host offers

The options are described in the
[design of the host](../../../../Oxygen.Engine/design/runtime/host.md#a-program-inside-another-one).
The editor uses all four parts of `HostConfig::lifetime`:

| Part          | What the editor does with it                                                                   |
| ------------- | ---------------------------------------------------------------------------------------------- |
| `stop`        | `StopEngine` asks for it, from any thread. Before the start is over, this is no failure (S3)   |
| `on_started`  | The context can lend the engine, and the engine service says Running                           |
| `on_stopping` | The context lends the engine no more, and waits until everybody has given it back              |
| `on_failed`   | The reason that `RunEngine` throws. Everything is released by then, so Retry can start at once |

The calls come on the thread that has called `RunHost`, which is the thread of
the engine, and must not throw. `on_stopping` comes only after `on_started`.
When the engine is stopped or fails while its modules are being added, there was
no `on_started`, so the context has nothing to give back.

**No window means no debug UI and no last window.** The host leaves out the one,
and never sees the other. So the editor needs no option for them.

### The editor's options

| Option              | Value for the editor's engine                                          |
| ------------------- | ---------------------------------------------------------------------- |
| `platform.headless` | On: it has no window                                                   |
| `backend`           | Direct3D 12                                                            |
| `lifetime`          | Stop, started, stopping and failed go to the engine service            |
| `control`           | On, with any free port, and "Oxygen Editor" as the name of the program |
| Workspace           | `Engine`, in the data folder of the editor                             |

**The editor asks for remote control because it is its client.** It connects as
it connects to the game that Play starts, with
[`RemoteControlClient`](../../../../Oxygen.Editor.Runtime/src/RemoteControl/RemoteControlClient.cs),
over the file that carries the number of the process and the secret. What it
does there is said in [commands and variables](../engine-console/README.md). It
does not claim to be the owner: its engine ends with the editor anyway, and
never because a connection has broken.

### Editor interface

- **`CreateEngine(config)`** checks nothing and starts nothing. It gives a
  context that remembers the configuration, and is always valid.
- **`RunEngine(context, register_modules, on_started)`** calls `RunHost` and
  returns when the engine has ended. When it could not start, or ended with a
  failure, it throws with the reason.
- **`StopEngine(context)`** can be called from any thread, before, during and
  after the run, and as often as one likes.

**The context lends the running engine.** The engine lives on its own thread,
and the interop is called on the UI thread. So `EngineContext` gives a pointer
to the engine for one call, from `on_started` until `on_stopping`, and none
before and after. The engine is not released before all of these are given back.
Whoever has one must not wait for the engine meanwhile. The modules get what
they need, the graphics and the configuration of the renderer, in
`register_modules`.

### Engine runner

The interop does in `register_modules` what it does today after `CreateEngine`:
it adds the scene observers, the renderer with all its capabilities, and the
editor's module. The host has added the input before.

The graphics are now loaded on the thread of the engine. So opening a project
does not hold the window of the editor while the graphics card starts.

### Engine service

The states stay, and Ready means less: there is no engine yet that could refuse
a setting. So the limit of the frame rate, VSync, the drawing of all panes and
the grid are applied when the engine **runs**, and not before. The limit that is
in the configuration counts from the first frame.

A failure of the graphics now comes from the start, and not from the
initialization. The service has a path for both, and shows the reason in the
same place.

### Walk through: a project is opened

```mermaid
sequenceDiagram
  participant service as Engine service
  participant interface as Editor interface
  participant host as Host
  participant interop as Engine runner
  service->>interface: 1. create, run
  interface->>host: 2. RunHost, options
  Note over host: 3. platform, graphics,<br/>engine, dispatcher
  host->>interop: 4. add your modules
  Note over host: 5. remote control
  host-->>service: 6. started
  Note over service: 7. Running:<br/>settings, scene
```

The service starts a thread, and everything from step 2 on happens there. In
step 4 the renderer and the editor's module join, and find the platform, the
graphics and the input in place. Remote control opens last (5), so whoever comes
in finds everything. Only after step 6 does the editor give its engine settings,
folders and the scene (7).

### Walk through: closed while it starts

```mermaid
sequenceDiagram
  participant service as Engine service
  participant interface as Editor interface
  participant host as Host
  service->>interface: 1. run
  interface->>host: 2. RunHost
  Note over host: 3. loads graphics
  service->>interface: 4. stop
  Note over host: 5. sees the stop,<br/>adds nothing more
  host-->>interface: 6. all is released
  interface-->>service: 7. ended, no failure
```

The stop (4) comes while the graphics are being loaded, which cannot be
interrupted. When this is over (5), the host does not go on. It releases what is
there, in the opposite order, and `on_started` is never called. The service
waits for step 7 before it opens the next project, so there are never two.

## 7. Decisions

| #   | Decision                                                 | Why                                                                                                                                       | Rejected                                                                                                                                        |
| --- | -------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | The editor's engine runs on the host                     | One start and one end for all programs. The copy has already fallen behind                                                                | Add the dispatcher, remote control and the lock to the copy, the simplest: the same code twice, and the next thing would be missing again       |
| D2  | What is special about the editor are options of the host | Each is a question that another program could answer too                                                                                  | A host for the editor beside the other: a copy again. A function of the host for the editor: the engine would know the editor                   |
| D3  | Remote control is off, and a program asks for it         | It is a door into a program. A game that is given to players has none, and nobody has to remember to close it                             | On for every program that is made with the engine: a door in each game. A switch in the engine itself: every program would have to know of it   |
| D4  | The editor's engine is asked through remote control      | The editor has a client for it, and one way serves its own engine and the game                                                            | Functions in the interop to run commands: a second way with a second contract, only to save a connection inside one computer                    |
| D5  | One call creates and runs the engine, on its own thread  | One place that knows the order, and one thread that owns everything                                                                       | Split the host in "create" and "run": each program would have to pair them, and the failures between the two are what a host is there to handle |
| D6  | Without a window does not mean without a graphics card   | They are two facts, and the editor has one and not the other                                                                              | A third kind of "headless" for the editor: a name for a combination, where two plain options do                                                 |
| D7  | Only the first editor saves variables                    | It is the [rule of the host](../../../../Oxygen.Engine/design/runtime/host.md#settings-that-stay)                                         | Each project its own file: a value for a slow computer would have to be set in each project                                                     |
| D8  | No option for what a windowless program does not have    | It has no debug UI and no last window by itself                                                                                           | `debug_ui` and `quit_with_last_window`: two switches that nobody would ever set to anything else                                                |
| D9  | The workspace is in the editor's data folder             | It belongs to the editor, and `Oxygen/games` is for games. Everything of the engine is in it: variables, history, lock, scripts, captures | `Oxygen/games/editor`: the editor is no game. The variables in a file of their own, as before: a workspace in two places                        |

## 8. Limits

- **One engine for each editor process.** The file of remote control has the
  number of the process as its name, and there is one graphics device.
- **A stop waits for what cannot be interrupted**, such as loading the graphics.
  The window of the editor stays usable meanwhile.
- **Whoever runs programs as this user can control the editor's engine**, as
  with every program that has remote control. The secret keeps out other users
  and web pages, and there is no way in from another computer.
- **No frame is made slower.** Without a request, remote control does nothing.

## 9. Proof

| #   | Given, when, then                                                                                                                   | How                                   |
| --- | ----------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------- |
| S1  | Given a windowless configuration, when it starts, then `on_started` comes once, the graphics card is used, and there is no debug UI | Engine test, Host; by hand            |
| S2  | Given a changed variable, when the engine is stopped and started again, then it has the value                                       | Integration test, Interop             |
| S3  | Given a stop before the start is over, then `on_started` never comes, nothing is left, and it is no failure                         | Engine test, Host; unit test, Runtime |
| S4  | Given a graphics backend that does not load, then `on_failed` has the reason, and the service shows it                              | Engine test, Host; unit test, Runtime |
| S5  | Given an engine that runs, when a second one with the same file starts and ends, then the file is as the first one left it          | Engine test, Host                     |
| S6  | Given `ngin.quit`, when it has run, then the service is Faulted, and can start again                                                | Integration test, Interop             |
| S7  | Given the running editor's engine, when a client asks for `cmd.list`, then it gets the commands                                     | Integration test, Interop             |
| S8  | Given a host without `control`, when it runs, then it listens on no port and writes no file                                         | Engine test, Host                     |

Also: given settings that were changed while the engine was starting, when it
runs, then it has them (unit test, LivePreview).

## 10. Impact

- **Engine, Host:** nothing more. The options are there.
- **Engine, EditorInterface:** its event loop, its start and its end are
  deleted, and it links the host. `EngineContext` hides what it keeps, and only
  lends the engine. The functions `CreateScene` and `RemoveScene`, which did
  nothing, go.
- **Editor, Interop:** the modules are added in `register_modules`.
  `CreateEngine` no longer fails. Every call reaches the editor module through
  the pointer that the context lends.
- **Editor, Runtime:** what Ready means, and the configuration of the workspace
  and of remote control.
- **Editor, Runtime, settings:** `Headless` and `EnableImGui` go. The editor has
  overruled the first, and the second did nothing.
- **Editor, LivePreview:** `PreviewSettingsService` applies to an engine that
  runs, and not to one that is ready. `PreviewSession` shows the engine's own
  reason, and calls a start off when its project is closed.
- **Other designs:** [runtime integration](../../preview/runtime-integration.md)
  gets the states and the start.
- **Engine, Config:** a program can no longer put its variables outside its
  workspace. `WithCVarsArchivePath` goes.
- **Editor, Runtime, workspace:** the setting `CVarsArchivePath` goes, and
  `WorkspaceRootPath` is called what it is, `EngineRootPath`.
- **What is saved** keeps its format. The variables and the history move into
  the workspace. The old files are not read: they had only VSync and the frame
  rate, which each project sets again.
