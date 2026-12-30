# Commands and variables of the engine in the editor

- **Purpose:** Deliver
  [the editor's engine on the host](../design/preview/engine-hosting/README.md)
  and
  [the command palette and engine variables](../design/preview/engine-console/README.md).
- **Status:** Active on the branch `feature/engine-console`. S1 to S3 are done.
  The full verification is next.
- **Reviewed:** Not yet

At the end, an author presses Ctrl+Shift+P, runs any command of the engine that
draws the viewports or of the running game, and changes its variables in a
dialog that they can move beside the picture. Today the editor's engine takes no
commands at all, and has a start and an end of its own.

This is item 29 of the [V0.1 gaps](ED-M09-v01-gaps-and-blocking-issues.md),
[#31](https://github.com/abdes/DroidNet/issues/31). The tool window that the
dialog needs is in [Aura](../../Aura/README.md#tool-windows).

[Not included](#not-included) · [Slices](#slices) ·
[S1](#s1-the-editors-engine-runs-on-the-host-and-takes-commands) ·
[S2](#s2-the-palette-runs-commands) · [S3](#s3-the-variables-dialog) ·
[Only for this work](#only-for-this-work)

## Not included

- The editor's own commands in the palette. The design has the place for them.
- The command `cvar.reset`, labels for variables, and a mark for commands that
  only ask. The design rejects them.
- A change of the player or of remote control: both are used as they are.

## Slices

Three slices. S1 replaces how the editor's engine starts and ends, on which
every viewport rests. The maintainer has to see it work with a real project
before anything is built on it. It has all that still changes in the engine, so
the engine is built and installed once. S2 and S3 do not fit in one session: S2
has the connection, the lines, the palette and Output, and S3 the dialog with
its cards, and the settings of the viewports. After S2 every variable can be
read and set already, by typing.

The one fact that could have changed this is settled. The renderer and the
graphics can be loaded, used and released on the thread of the engine, more than
once in one process.

| Slice             | Result                                                                     | Needs | Size      | State       | Proof                                                                                                                                                   |
| ----------------- | -------------------------------------------------------------------------- | ----- | --------- | ----------- | ------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1                | The editor's engine runs on the host, and a program can send it commands   | -     | 1 session | Done        | Engine 98/98, Schema generator 33/33, Runtime 116/116, Interop 37/37 and native 151/151, LivePreview 186/186 and integration 5/5, Composition 85/85     |
| S2                | The palette runs commands in the editor's engine and in the game           | S1    | 1 session | Done        | Unit: Runtime 132/132, LivePreview 190/190, Shell 137/137, Console 10/10, Output 20/20, Viewports 90/90, SceneEditor 28/28                              |
| S3                | The dialog shows and changes the variables, and the viewport tells of them | S2    | 1 session | Done        | Unit: Runtime 135/135, LivePreview 193/193, Shell 143/143, Console 30/30, Viewports 92/92, SceneEditor 28/28, ModelEditor 93/93, Schema generator 33/33 |
| Full verification | Once, for the whole feature                                                | S3    | -         | Not started | -                                                                                                                                                       |

## S1: the editor's engine runs on the host and takes commands

Builds [engine hosting](../design/preview/engine-hosting/README.md) whole, its
S1 to S8, and
[what the engine declares](../design/preview/engine-console/README.md#what-the-engine-declares).

**Changes in the engine:**

- `Oxygen.EditorInterface`: `RunEngine` calls `RunHost`. `EditorEngineConfig`
  and `EngineContext` as in the design.

The rest is in the engine already: `HostConfig::lifetime`, a windowless program
with the graphics card, `cmd.run`, the units of the variables and the order of
the parameters.

**Changes in the editor:**

- `Oxygen.Editor.Interop`: `EngineRunner` adds its modules in
  `register_modules`.
- `Oxygen.Editor.Runtime`: the workspace `Engine` in the data folder of the
  editor, and remote control, in `NativeEngineSession.CreateConfig`.
- `Oxygen.Config`: a program can no longer put its variables outside its
  workspace.
- `Oxygen.Editor.LivePreview`: `PreviewSettingsService` applies its settings to
  an engine that runs. `PreviewSession` shows the engine's own reason, and calls
  a start off when its project is closed.

**Deletes:** the event loop, `RegisterEngineModules`, `AsyncMain` and the end of
the engine in `EditorInterface/EngineRunner.cpp`; the parts of the engine in
`EngineContext`, which now only lends the running engine; `CreateScene` and
`RemoveScene` of the editor interface; the settings `Headless` and
`EnableImGui`.

**Tests:**

- The generator of the scene schema: the snapshot of
  `SceneComponentsGeneratorTests` has the six new units. They were added by
  hand, so this test is run first.
- Interop, `EngineTests`: kept variables after a second start, `cmd.list` from a
  client, and `ngin.quit`.
- Runtime, `EngineLoopSupervisionTests` and
  `EngineServiceShutdownTests.Startup`: the reason of a failed start, a stop
  while it starts.
- LivePreview: settings that were changed while the engine starts, and a project
  that is closed meanwhile.

**Documents:** [runtime integration](../design/preview/runtime-integration.md),
and the README files of Interop and Runtime.

**Done when:**

- The tests above pass.
- The maintainer opens a project: the viewports draw it, and it closes, restarts
  and opens again without an error.
- While the editor runs, its file is in `%LOCALAPPDATA%\Oxygen\control`, and a
  client that reads it gets the answer to `cvar.get gfx.vsync`. While a player
  runs that nobody has asked for control, there is no file for it.
- A variable that was changed in the first of two editors is there after both
  were closed.

## S2: the palette runs commands

Builds S1, S2, S4, S6 to S13 and S19 of
[the design of the console](../design/preview/engine-console/README.md#2-what-happens),
for the palette and Output. What S4, S8 and S10 say of the dialog is in S3.

**Changes:**

- `Oxygen.Editor.Runtime`: `IEngineCommands` with its implementation over the
  client of remote control, which sends `rpc.cancel`. `EngineService` connects
  when the engine runs. `EngineConsole` for one engine: lines go to it as they
  were typed, with `cmd.run`. The client and what belongs to it lose the player
  in their names.
- `Oxygen.Editor.Interop`: a call that draws every pane in the next frame.
- `Oxygen.Editor.LivePreview`: `PlaySession` gives `IEngineCommands` of the
  game, and follows the topic `command`. `EngineConsoles` has the consoles of
  the two engines, and the target.
- `Oxygen.Editor.Console`, new: the source of the palette, and the switch for
  the target.
- `Oxygen.Editor.Shell`: the palette with `IPaletteSource`,
  `View.CommandPalette`, and a key gesture that works in text.
- `Oxygen.Editor.Output`: `EngineLineOutput`.
- `Oxygen.Editor.SceneEditor`: the ring in the toolbar.

**Deletes:** the names of the client that have the player in them. Nothing else
is replaced.

**Tests:** those that the
[proof](../design/preview/engine-console/README.md#9-proof) names for these
situations, in the unit tests of Runtime, LivePreview, Console, Output and
Shell. One integration test, `EngineCommandsEngineTests`: the real engine takes
a typed line, answers it and tells that it has run. That every pane is drawn
after a command is a unit test of Runtime; no test can see what a pane shows.

**Documents:** the [editor shell](../design/application/editor-shell.md), the
[viewports](../design/scenes/viewport-and-tools.md), the
[project layout](../PROJECT_LAYOUT.md), and the README files of Console, Shell,
Runtime and Output.

**Done when:**

- The tests pass, and the drawn palette was compared with the mockup.
- The maintainer switches the fog off with a line, sees the picture change, and
  finds line and answer in Output.
- The maintainer does the same in a game that Play has started, and calls off
  `ngin.step 600`.
- Opening the palette a second time asks the engine nothing. The test counts the
  requests.

## S3: the variables dialog

Builds S3, S5 and S14 to S18 of
[the design of the console](../design/preview/engine-console/README.md#2-what-happens),
and S4, S8 and S10 for the dialog.

**Changes:**

- `Oxygen.Editor.Controls`: `Description` of `PropertyCard` and of the fields
  over it, and the limits of `NumberField`.
- `Oxygen.Editor.Schemas`: the generator gives a unit by its id.
- `Oxygen.Editor.Runtime`: `EngineVariable` with its kind, unit, limits and
  whether it is changed, and `EngineConsole.SetAsync`.
- `Oxygen.Editor.Shell`: the tool window as a kind of window, over Aura's.
- `Oxygen.Editor.Console`: the dialog, its sections and cards, search and reset.
- `Oxygen.Editor.LivePreview`: `PreviewSettingsService` takes over VSync and the
  frame rate when a command has changed them.
- `Oxygen.Editor.Viewports`: the note in the viewport, and the entry in its
  settings, for the scene editor and the model editor.
- `CloseAndExit`: the last window is the last one without an owner.
- `Aura`: `ToolWindow` has a size and a smallest size, and opens over its owner
  when the place it had is gone.

**Deletes:** nothing.

**Tests:** those of the
[proof](../design/preview/engine-console/README.md#9-proof) for these
situations, in the unit tests of Runtime, LivePreview, Console, Viewports and
Shell. `CloseAndExitTests` gets a window with an open tool window. What only a
real window shows, its place, its owner and its look, the maintainer sees by
hand.

**Documents:** the tool window in the
[editor shell](../design/application/editor-shell.md), and the README files of
Controls and Console. Both designs move from the proposals to their places, and
say that they are built.

**Done when:**

- The tests pass, and the drawn dialog was compared with the mockup and with the
  Scene Inspector.
- The maintainer opens the dialog, moves it to another display, changes a shadow
  variable and resets it, and finds the dialog in the same place the next time.
- After a restart of the editor with two changed variables, the viewport says
  two, and none after both were reset.
- Closing the project window closes the dialog, and the editor goes on to where
  it goes today.

## Only for this work

- S1 needs an engine that is built and installed before the editor is built. S2
  and S3 need no other one.
