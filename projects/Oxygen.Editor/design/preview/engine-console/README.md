# Command palette and engine variables

- **Purpose:** How an author runs engine commands and changes engine variables
  from the editor, in the editor's own engine and in the running game.
- **Status:** Built. [#31](https://github.com/abdes/DroidNet/issues/31)
- **Reviewed:** Not yet

An author who tunes a picture or looks for a fault can reach every command and
every variable of the engine without leaving the editor. A key brings the
editor's command palette, and it goes when the line has run. To change several
variables, the author opens a dialog, moves it beside the picture, changes what
they want and closes it. Nothing of this is on the screen of somebody who does
not need it. Both speak to the engine that draws the viewports, or to the game
that Play has started. The engine describes its commands and variables itself,
so the editor holds no list of them. Both are reached in one way, the remote
control that the engine has already. The palette belongs to the whole editor:
engine commands are the first it knows, and the editor's own can follow.

[Why](#1-why) · [What happens](#2-what-happens) · [Today](#3-today) ·
[The idea](#4-the-idea) · [Terms](#5-terms) · [Design](#6-design) ·
[Decisions](#7-decisions) · [Limits](#8-limits) · [Proof](#9-proof) ·
[Impact](#10-impact)

## 1. Why

A lighting artist works on the Harbor scene. The feet of the two people on the
quay look too dark, and there are three things that could cause it. They want to
switch off the contact shadows, look, and switch them on again. It takes two
seconds in the running game, which has a console. In the editor they have to
close the project, find a file in their profile, write the right name into it by
hand, and start again.

It gets worse on Monday. On Friday they had switched off the fog to see better.
The engine has kept this, as it should. Now the fog of the scene is gone, the
fog volume says that it is enabled, and nothing in the editor tells them why.

A gameplay programmer has the same wish for the game that Play has started:
change the gravity, go forward by sixty frames, ask how much memory is used.
They do not want to click into the game for it, because the game takes the
mouse.

Most days nobody needs any of this. Then it must not take any room.

**In scope:** the palette; commands and variables of the editor's engine and of
the game that Play has started; what is kept, and how to see it and put it back.

**Not in scope:** the settings of a project or of a scene, which belong to
[settings](../../application/editor-settings.md) and to the
[scene](../../scenes/scene-authoring-model.md). The editor's own commands in the
palette, for which it has the place. A list of everything that runs in the
background.

## 2. What happens

The [mockup](mockups/engine-console.html) shows the first eight; S9, S12 and S14
can be tried in them, and the others change nothing to see. It fixes what is
where and how it behaves. The look is that of the editor's own controls
([section 6](#the-variables-dialog)).

| #   | Situation                                                                             | What the author does and sees                                                                                                                                                                                                                                                                                                                                                                  |
| --- | ------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | A normal day                                                                          | Nothing of this is on the screen: no panel, no tab, no button                                                                                                                                                                                                                                                                                                                                  |
| S2  | One quick thing                                                                       | Ctrl+Shift+P opens the palette, with the cursor in it. A few letters list the names that hold them, each with its value. Tab takes a name, and the values it accepts follow, with the present one and the default. Enter runs the line; the palette goes and the picture has changed. Resting on a name, or moving to it, tells what it is for                                                 |
| S3  | Try things on a picture                                                               | "Engine variables" in the palette opens the dialog. The author moves it beside the picture and makes it as large as they like. Typing "shadow" leaves the cards that have to do with shadows. They switch one, turn the camera, look, and switch it back. A changed card has the bar and the reset arrow of every property. Then they close it. Next time it is where it was, in the same size |
| S4  | Ask the running game                                                                  | While a game runs there are two engines, and the palette and the dialog have a switch for them. Play turns it to the game. What is set changes the game, and not the viewports. When the game ends, the switch goes                                                                                                                                                                            |
| S5  | Monday: where is the fog?                                                             | The viewport says "2 engine variables changed", beside its statistics. A click opens the dialog with only these two. The reset arrow brings the fog back, now and for the next start                                                                                                                                                                                                           |
| S6  | A mistake: `foobar`, or a value that is not accepted                                  | The palette goes, as after every line. Output comes forward with the line and the engine's own words. When a name is wrong, nothing of the line has run. A value that is not accepted ends the line there                                                                                                                                                                                      |
| S7  | It takes time: `ngin.step 600`                                                        | The palette goes, as after every line. A ring turns in the toolbar. A click on it tells what runs and can call it off. The answer comes in Output                                                                                                                                                                                                                                              |
| S8  | The editor's engine has stopped, also after `ngin.quit`                               | The dialog says so, and offers "Start engine", as the banner over the viewports does. The palette says so in its line and takes nothing                                                                                                                                                                                                                                                        |
| S9  | The game ends while something runs in it                                              | The ring goes. Output says that the player has closed the connection                                                                                                                                                                                                                                                                                                                           |
| S10 | Somebody changes a variable in the game's own console                                 | The dialog shows the new value                                                                                                                                                                                                                                                                                                                                                                 |
| S11 | Ctrl+Shift+P while the cursor is in a text field                                      | The palette opens. The text stays as it was, and has the cursor again when the palette goes                                                                                                                                                                                                                                                                                                    |
| S12 | Ctrl+Shift+P or Esc while the palette is open                                         | It goes. Nothing has run                                                                                                                                                                                                                                                                                                                                                                       |
| S13 | Play starts while a line is being typed                                               | The line still goes to the editor's engine, as the palette says. Both turn to the game when the palette goes                                                                                                                                                                                                                                                                                   |
| S14 | "Reset all" with nine variables changed                                               | The dialog asks once, and says how many, and of which engine. Then all have their defaults                                                                                                                                                                                                                                                                                                     |
| S15 | VSync is switched in the dialog                                                       | The viewport's settings show it switched too. It is one setting                                                                                                                                                                                                                                                                                                                                |
| S16 | A new version of the engine has a variable more                                       | It is there, with its name, unit and help. Nobody had to change the editor                                                                                                                                                                                                                                                                                                                     |
| S17 | The dialog is asked for while it is open                                              | It comes to the front, where it is, with what was typed in it                                                                                                                                                                                                                                                                                                                                  |
| S18 | The project window is minimized or closed                                             | The dialog goes with it                                                                                                                                                                                                                                                                                                                                                                        |
| S19 | Several at once: `vtx.occlusion.enable false; gfx.vsync false`, or a file with `exec` | They run one after the other, and the first that fails ends the line. Output has the answer of each                                                                                                                                                                                                                                                                                            |

## 3. Today

What is there and is used as it is:

- **Commands and variables describe themselves.**
  [`cvar.get`](../../../../Oxygen.Engine/src/Oxygen/Console/Internal/Registry.cpp)
  gives type, value, default, origin, help, limits and allowed values of a
  variable as data.
  [`cmd.describe`](../../../../Oxygen.Engine/src/Oxygen/Commands/README.md) does
  the same for a command, with its label.
- **Commands run in order, can take frames and can be called off**, in a
  [dispatcher](../../../../Oxygen.Engine/design/runtime/commands.md#when-it-runs).
- **The editor talks to the game already.**
  [`RemoteControlClient`](../../../../Oxygen.Editor.Runtime/src/RemoteControl/RemoteControlClient.cs)
  calls a command by its name and gets its answer. The game tells of each
  command that has run in the topic `command` of its
  [events](../../../../Oxygen.Engine/design/runtime/remote-control.md).
- **The engine writes every change of a variable to the log**, with its old and
  new value, and Output shows the log of both engines.
- **Windows.** Aura keeps the place and size of a window.
- **The commands of the editor.** The Shell has a
  [descriptor](../../../../Oxygen.Editor.Shell/src/Commands/CommandDescriptor.cs)
  with label, group and keys for each, and one service that runs them.
- **The controls.** `PropertiesExpander`, `PropertyCard`, `NumberField` and
  `ToggleField` of the
  [editor's controls](../../../../Oxygen.Editor.Controls/README.md), with the
  override bar, the reset button and units from a schema.

- **Remote control does the rest.** A program asks for the
  [list of commands and of variables](../../../../Oxygen.Engine/design/runtime/remote-control.md#asking)
  once, and for the description of those that it needs. It can send many
  requests at once, call one off, and follow the topic `command`, which tells
  each command that has run, with its arguments.
- **`exec` runs a file of lines**, from the scripts of the workspace.
- **A line is run by the engine.**
  [`cmd.run`](../../../../Oxygen.Engine/design/runtime/commands.md#lines) takes
  it as it was typed, and answers with what each of its commands has said.
- **A variable tells its unit**, and `cmd.describe` the order of the parameters,
  as `positional`.
- **A variable tells where its value comes from**, as `origin`. `AppDefault` is
  a value that nobody has set.

What was missing:

- **The editor's engine listens to nobody.** That it does is the subject of
  [the editor's engine on the host](../engine-hosting/README.md), on which this
  design builds.
- **The client does not call off.** `RequestAsync` gives up its answer when it
  is cancelled, but does not send `rpc.cancel`.
- **The viewports would not notice.** They are drawn again after an
  [edit, a load or a camera](../../scenes/viewport-and-tools.md), and a variable
  is none of these.
- **Keys stop at text fields.** The Shell gives a key to
  [no command](../../../../Oxygen.Editor.Shell/src/Commands/CommandKeyBindings.cs)
  while the cursor is in text.
- **There is no palette.** The [Shell](../../application/editor-shell.md) names
  it among what is not designed.
- **The Shell has no tool window.** Aura has
  [one](../../../../Aura/README.md#tool-windows), which belongs to another
  window and goes with it.
- **`PropertyCard` has no description.** The tooltip of its label repeats the
  label.

## 4. The idea

**The editor is a client of remote control, for its own engine as for the
game.**

```mermaid
flowchart LR
  palette["Palette"] --> console["Engine console"]
  dialog["Variables dialog"] --> console
  console -->|"Editor"| own["Editor's engine"]
  console -->|"Game"| game["Running game"]
  console -->|"lines and answers"| output["Output"]
```

What follows from it:

- The palette and the dialog are written once. Which engine they speak to is a
  choice in one place.
- The editor holds no list of commands or variables. What it shows, it has asked
  for.
- The engine decides what a line means, what a command does, what it accepts and
  what it says. The editor sends the line as it was typed.

## 5. Terms

- **Command, variable, line, answer:** as in the engine's
  [commands](../../../../Oxygen.Engine/design/runtime/commands.md#terms).
- **Target:** the engine that lines and changes go to, _Editor_ or _Game_. There
  is always exactly one. It becomes Game when a game starts and Editor when it
  ends. The author can switch it while a game runs; without one there is nothing
  to choose, and no switch.
- **Source:** what gives the palette its entries and runs the lines that begin
  with one of them. The engine is the first.
- **Default:** the value that a variable has when nobody has changed it, as the
  engine tells it now. The editor keeps no defaults.
- **Changed:** a variable whose value is not its default, and that somebody has
  set: its `origin` is not `AppDefault`. A program starts some variables with a
  value of its own, such as a hot reload that is off, and nobody has changed
  those. A variable is changed until it is reset, also over the end of the
  editor, when the engine keeps it.
- **Domain:** the first part of a variable's name: `vtx`, `gfx`, `ngin`. It is a
  section of the dialog. The parts between it and the last one are a heading in
  the section.

## 6. Design

### Parts

| Part               | Module                                         | It decides                                                         | It refuses to                                |
| ------------------ | ---------------------------------------------- | ------------------------------------------------------------------ | -------------------------------------------- |
| Declarations       | Engine, `Oxygen.Console` and `Oxygen.Commands` | Everything there is to know about a variable and a command         | Know who shows it                            |
| `IEngineCommands`  | `Oxygen.Editor.Runtime`                        | How one engine is asked                                            | Know which of the two is meant               |
| `EngineConsole`    | `Oxygen.Editor.Runtime`                        | What is known of one engine's variables; what runs in it           | Know which engine it is, or change its words |
| `EngineConsoles`   | `Oxygen.Editor.LivePreview`                    | Which of the two engines is the target                             | Draw                                         |
| Palette            | `Oxygen.Editor.Shell`                          | When it shows, the line, the list under it, the lines typed before | Know what an entry is, or run it             |
| Engine source      | `Oxygen.Editor.Console`                        | What completes the word at the cursor, with its value              | Decide what a line means                     |
| Tool window        | `Oxygen.Editor.Shell`, over Aura               | One of a kind for each project window, and its place               | Know its content                             |
| Variables dialog   | `Oxygen.Editor.Console`                        | Which cards show, and in which section                             | Have controls of its own                     |
| `EngineLineOutput` | `Oxygen.Editor.Output`                         | How a line and its answer look in the log                          | Change the engine's words                    |

The ring in the toolbar belongs to `Oxygen.Editor.SceneEditor`, which has the
toolbar. The note is in `Oxygen.Editor.Viewports`, as `EngineVariablesAccess`:
the viewports of the scene editor and of the model editor are drawn by the same
engine, so both have it. In a layout with several panes, the focused one says it
for all. They read `EngineConsoles`. The editor of the viewport opens the dialog
in its window, through the port `IEngineVariables` of the Shell.

### What the engine declares

**A variable has a unit**, as the properties of a scene node have:

```cpp
CVarDefinition {
  .name = "vtx.local_fog.global_start_distance_m",
  .unit = data::units::kMetre,
  .help = "Global local fog start distance in meters",
  .default_value = 20.0,
  .flags = CVarFlags::kArchive,
  .min_value = 0.1,
  .max_value = 1000.0,
}
```

`unit` is the id of a unit in the list that the
[scene components](../../../../Oxygen.Engine/src/Oxygen/Data/Schema/SceneComponents.yaml)
use. The generator writes the ids for C++ too, so a wrong one does not compile.
For the console a unit is only a text; the module that declares the variable
knows the list. `cvar.get` gives the id, and the editor shows the unit as it
does in the inspector. An id that the editor does not know is shown as it is.

**What only tells how things are is no variable.** It would always differ from
its default. It is the answer of a command, such as `cntt.dump_stats`.

### `IEngineCommands`

```csharp
public interface IEngineCommands
{
    bool IsAvailable { get; }
    event EventHandler? AvailabilityChanged;
    event EventHandler<CommandRanEventArgs>? CommandRan;
    Task<EngineAnswer> RunAsync(string command, JsonObject? arguments, CancellationToken cancellationToken);
}
```

- `RunAsync` gives the engine's answer whether the command worked or not. It has
  the values of the command. When the command failed, it has the number, the
  message and the data of the error. It throws only when there is no engine to
  answer. Cancelling it sends `rpc.cancel`, and the answer then says that the
  command was called off.
- `CommandRan` tells the names and arguments of the commands that have run,
  whoever has sent them.
- All of it is used from the UI thread, and answers there.

There is one implementation, over the client that Play uses today.
`EngineService` has one for the editor's engine: it connects when the engine
runs, and is available as soon as this is done. `PlaySession` has one for the
game, over the connection that it has already.

**It has one connection to its engine**, which asks for
[values](../../../../Oxygen.Engine/design/runtime/remote-control.md#asking) and
follows the events. The answer of `cmd.run` has the words that the engine has
for people among its values, for each command of the line.

**The viewports are drawn again after each command** that has run in the
editor's engine. `EngineService` hears of it, and asks the editor's module to
draw every pane in the next frame. The news comes after the frame in which the
command has run, and
[a frame takes its variables first](../../../../Oxygen.Engine/design/engine/frame.md).
So the next one has the new value. A command that only asks costs one frame too.

### `EngineConsole` and `EngineConsoles`

**`EngineConsole` is the console of one engine**, over its `IEngineCommands`. It
knows nothing of a viewport or a game. **`EngineConsoles`** has the two of a
project session and the target, so every window of the project types its lines
for the same engines, a document window that was torn out too.

**What it asks, and when:**

| When                                       | What                                                                   |
| ------------------------------------------ | ---------------------------------------------------------------------- |
| An engine becomes available                | `cmd.list` and `cvar.list`, then `cvar.get` for each variable, at once |
| The palette is about to complete a command | `cmd.describe` for this one, once                                      |
| `cvar.set` has run, whoever has sent it    | `cvar.get` for this variable                                           |
| `ngin.cvars.load` has run                  | `cvar.get` for each variable                                           |
| A setting of the viewports was switched    | `cvar.get` for VSync and the frame rate: no command tells of it        |
| The palette or the dialog opens            | Nothing. All of it is there already                                    |
| The engine ends                            | Nothing. What was known of it is forgotten                             |

The requests for all variables go out together, and are answered in the frame
that follows. A request is one line, so this costs what it costs once.

**What others use:**

- **`RunLineAsync(line)`** sends the line with `cmd.run`, as it was typed. It
  tells the line and then the answer to whoever listens, which is Output: the
  `output` of each command that has run, and the error of the one that ended the
  line. It never fails itself: when there is no engine, this is the answer.
- **`SetAsync(name, value)`** sends `cvar.set`, and gives the engine's error
  when it did not take the value. What is shown afterwards is the value that the
  engine has, not the one that was asked for: an engine may bring a number back
  into its limits.
- **A reset** is `SetAsync` with the default. The engine tells the default with
  the variable, so it is always the one of the engine that runs. When a later
  engine has another default, the variable counts as changed there, and shows
  it.
- **`Running`** is what has no answer yet; `EngineConsoles` has those of both
  engines, each with the engine it runs in. An entry appears after half a
  second, so that a ring does not blink at every line.
- **`ChangedIn(target)`** of `EngineConsoles` is computed from what is known.
  For the editor's engine, it leaves out what is a setting of the viewports
  (below).

**VSync and the frame rate** are settings of the viewports, kept per project by
[`PreviewSettingsService`](../../../../Oxygen.Editor.LivePreview/src/Settings/PreviewSettingsService.cs).
It stays their owner. When `cvar.set` has changed `gfx.vsync` or
`ngin.target_fps` in the editor's engine to what it does not have, it takes the
new value and keeps it. When it is changed in the viewport's settings instead,
it reaches the engine without a command, so the service has the variables read
again. So there is one setting with two places to change it, and it never counts
as changed.

### A line

The editor does not read a line. The engine does, and `cmd.run` keeps its
promises: a line is read whole before any of it runs, so a wrong name leaves
nothing half done. Then its commands run one after the other, and the first that
fails ends the line. Calling the line off calls off the command that is running.

Each command of the line is an event of its own. So `cvar.set` in a line is
known as such, and its variable is read again.

### The palette

The palette is a part of the Shell, one for each window, with the command
`View.CommandPalette` and the key Ctrl+Shift+P. Its key gesture says that it
works in text fields too, which is new in `CommandKeyGesture`: a key with Ctrl
that types nothing takes nothing from the text.

**The key belongs to the editor's windows.** Many programs open their palette
with Ctrl+Shift+P. So the editor takes it only as a key that a window of its own
receives, on the frame of that window, as it does for every command. It never
asks Windows for a key of the whole system, and does not listen to the keyboard
beside its windows. While another program is in front, the key is that
program's, and nothing happens in the editor. The same holds for the running
game: it is a program of its own, and there the key opens the game's palette.

It lies over the window, at the top, where it hides sky and not ground. It has a
line, and under it a list of entries. An entry is a name and a short text at its
end: for a variable its value. What it is for comes in a tooltip, for the
pointer and for the row that the arrow keys have reached, and as the help text
of the row for a screen reader.

With an empty line, the list has the last five lines typed, then everything that
the source knows, so an author who knows no name yet can look through them. Down
goes into the list, where Enter runs a line typed before and completes a name.
Up brings the lines typed before into the line, one after the other. They are
kept with the editor's settings.

It knows nothing of engines. The project session has a source for it:

```csharp
public interface IPaletteSource
{
    event EventHandler? Changed;
    string Prompt { get; }
    bool TakesLines { get; }
    IDisposable Open();
    UIElement? CreateHeader();
    PaletteCompletion Complete(string line, int cursor);
    void Run(string line);
}
```

- `Complete` answers at once, from what the source knows already: which word is
  completed, the entries for it, and a note, such as the present value and the
  default. It is help for typing, and decides nothing about what the line means.
  It looks for the word at the cursor, and nothing more.
- `Prompt` and `TakesLines` say what an empty line shows, and whether a line can
  run: an engine that has stopped takes none (S8).
- `Open` tells that a palette shows. The source keeps where its lines go until
  the palette goes (S13).
- `CreateHeader` gives what stands before the line: here, the switch for the
  target.
- `Run` takes the whole line and returns at once. What becomes of it is the
  affair of the source.

After Enter there is one rule, for a good line as for a bad one: the palette
goes, the focus is where it was, and the source runs the line. For a line to an
engine, Output then comes forward.

One command does not reach the editor's engine: `ngin.quit`. The editor owns
that engine and the viewports that show its pictures, so it runs its own
shutdown: the viewports let go, then the engine stops (S8). A game is a program
of its own, and quits as it is told.

The engine source completes names, then the accepted values of a variable or the
parameters of a command, in the order of `positional`, and gives the line to the
console of the target. All names are there from the start; the parameters of a
command come a moment after its name was typed for the first time. It also has
one entry that is not of the engine: "Engine variables", which opens the dialog.
Such an entry says what taking it does, in the window of the palette, and
completes nothing: the palette goes, and no line runs. Its whole name with Enter
does the same.

**The editor's own commands** can come in as a second source, over the commands
that the Shell has already. Then one source joins the two: each name in the list
belongs to one of them, which gets the lines that begin with it, and a line that
nobody knows goes to the engine, which says so. Nothing has to change in the
palette for it.

### The variables dialog

A window of its own, with the title "Engine Variables". It does not stop the
editor: the author can turn the camera, select and play while it is open. What
is changed counts at once, so it has a close button and nothing to accept or
cancel. Esc closes it too.

It is a **tool window**, a new kind of window of the Shell, which shows Aura's
[tool window](../../../../Aura/README.md#tool-windows). A tool window belongs to
the window it was opened from: it stays above it and not above other programs,
is minimized and closed with it, and has no entry in the taskbar. It can be
moved to another display, has a smallest size, and opens where it was last, in
the same size, or over its window when that place is gone. There is one of a
kind for each project window. The Shell's `IToolWindows` opens it, or brings the
open one to the front, and keeps its place with the editor's settings. A close
that would end the editor does not wait for a tool window: only windows without
an owner count.

It opens from the palette, from the viewport's note, and from the viewport's
settings, which have the engine's VSync and frame rate today.

It is made of the editor's controls, and has none of its own:

| What                             | Control                                                                                                      |
| -------------------------------- | ------------------------------------------------------------------------------------------------------------ |
| A domain                         | `PropertiesExpander`, with its icon, its title, when to open it, and how many are changed                    |
| A heading in it                  | A heading on the section, and its cards on a layer under it, so that the two are never taken for one another |
| A number                         | `NumberField`, with `PropertyUnit`, the limits and the whole numbers of the variable                         |
| On or off                        | `ToggleField`                                                                                                |
| One of several values, or a text | `PropertyCard` with a `ComboBox` or a `TextBox`                                                              |
| Changed, and reset               | The card's `OverrideState`, `ResetCommand` and `ResetToolTip`: "Reset to on"                                 |
| The name on a card               | The last part of the variable's name, with spaces for underscores: "global start distance m"                 |
| What it is for                   | The card's `Description`                                                                                     |
| Nothing can be used              | A message in the place of the sections, with "Start engine"                                                  |

**`PropertyCard` gets a `Description`.** It is the tooltip of the row, and the
help text of its editor for a screen reader. Nothing of it is in the row: a
sentence under each name would make rows of every height, and take away what the
rows are good for, to be read at a glance and to fit a narrow window. Every
inspector can use it. The tooltip here says what the variable is for, then the
name to type, the default and the limits, and when a new value applies: "not
kept for the next start", or "used after a restart".

**The top is one line:** the search box, then two buttons with an icon. The
first shows only the changed variables, and has their number on it. The second
resets all of them, after a question. While a game runs, the switch for the
target is under it.

**A change goes to the engine at once**, also while a number is dragged. While
one value is on its way, the card shows the last one that was asked for, and
sends only that one after it. Then it shows what the engine has. When the engine
did not take a value, the card goes back and has the engine's words under it. A
value that waits for a restart is shown as the value: it is what the author has
chosen.

The dialog has a title, an icon and a sentence for each domain it knows. The
sentence says when to open the section, by the problem that the author has: "The
picture tears, or the frame rate is stuck". It does not list what is in it, and
not the prefix, which means something to nobody who has not typed it; the
tooltip of a card has the whole name. A domain that it does not know shows its
prefix and no sentence. This is the only thing about the engine's variables that
the editor holds, and nothing depends on it.

Search looks in names and help. While somebody searches or shows only the
changed ones, every section with a match is open; afterwards each is as it was.

### Output

`Oxygen.Editor.Output` puts each line and its answer into the output buffer, as
it does with the log of the game. The line has the source of its engine and a
`❯` before it, the answer follows in the engine's words, as an error when it
failed. A command that has worked and says nothing shows its status, such as
`ngin.pause: Ok`. What an answer holds beside its text, such as the statistics
of `cntt.dump_stats`, is in the details of the entry. Output gets no line to
type in.

### Walk through: the fog on Monday

```mermaid
sequenceDiagram
  participant author as Author
  participant view as Viewport
  participant dialog as Variables dialog
  participant console as Engine console
  participant engine as Editor's engine
  console->>engine: 1. lists, then each variable
  engine-->>console: 2. all, with values
  console-->>view: 3. two are changed
  author->>view: 4. clicks the note
  view->>dialog: 5. show the changed ones
  author->>dialog: 6. reset arrow
  dialog->>console: 7. reset the fog
  console->>engine: 8. cvar.set, the default
  Note over engine: 9. command runs,<br/>next frame has fog
  engine-->>console: 10. answer, cvar.set ran
  console->>engine: 11. cvar.get the fog
  console-->>view: 12. one is changed
```

The engine has loaded what it had kept before the first question (1). The
command runs in one frame, and the fog is back in the next (9), because a frame
takes its variables before it runs commands. The event names the variable, so
only this one is read again (11). The bar on the card goes, and the note counts
one less (12). When the editor ends, the engine keeps the default for the fog,
and the other one as it is.

### Walk through: the game ends too soon

```mermaid
sequenceDiagram
  participant author as Author
  participant console as Engine console
  participant client as Player connection
  participant game as Game
  author->>console: 1. ngin.step 600
  console->>client: 2. ngin.step, 600
  client->>game: 3. request
  Note over console: 4. half a second:<br/>the ring turns
  author->>game: 5. closes the window
  game--xclient: 6. connection ends
  client-->>console: 7. no engine to answer
  Note over console: 8. target is Editor,<br/>ring goes
  console-->>author: 9. Output says why
```

The palette was gone at (1), so nothing has to be closed. Everything that waited
for this game gets the same end (7), and none of it is sent to the other engine:
a line belongs to the target it was typed for.

## 7. Decisions

| #   | Decision                                                                                                                                | Why                                                                                                                                                                                | Rejected                                                                                                                                                                                                                                                                                        |
| --- | --------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | One command palette for the editor, that a key brings                                                                                   | It is needed now and then. Then it should be there at once, and otherwise take no room. Whoever has learned it for the engine has it for the editor                                | A line at the foot of Output: Output is for messages, and it would always be there. A console panel: a second log beside the first. A palette for the engine only: a second one would come beside it                                                                                            |
| D2  | The variables have a dialog that one can move, and that does not stop the editor                                                        | To compare, one switches several values and looks each time, so it has to stay while one works. It has as much room as somebody gives it, and is gone afterwards                   | A panel: one more tab for everybody, also for those who never touch a variable, in the little room beside the others. A dialog that stops the editor: one could not turn the camera. Only the palette: it goes after each line, and does not show what is changed                               |
| D3  | The dialog has property sections and cards                                                                                              | An author knows them: the bar, the reset, units, search                                                                                                                            | A table: a second look for the same thing                                                                                                                                                                                                                                                       |
| D4  | The palette goes after every line                                                                                                       | One rule. Who types a name that does not exist has seen an empty list before pressing Enter                                                                                        | Stay after a mistake, or while something runs: two special cases that one has to learn                                                                                                                                                                                                          |
| D5  | Output comes forward after every line to an engine                                                                                      | The answer is never where nobody sees it                                                                                                                                           | Only after a mistake: again a special case, and the answer to a question such as `gfx.memory.stats` would be hidden                                                                                                                                                                             |
| D6  | A variable describes itself, with its unit                                                                                              | Only a running engine has variables, and the editor's and the game's are not the same. So the description always fits the engine it comes from                                     | A YAML file, as for scene components. The editor needs those when it is built, and for scenes without an engine. For variables, it would be a second place to keep in step. A label for each variable beside its name: a second name to invent and to search for, when the help says it already |
| D7  | The engine reads the line                                                                                                               | Only the console knows what a line means, and it can change that. Nothing in the editor has to follow                                                                              | The editor takes it apart, and sends its commands: a second reader of the same grammar. It differs already: the text of `scripting.run` is code, and a `;` in it ends nothing. `exec` with a file for each line: a file for each word that somebody types                                       |
| D8  | The editor's engine is asked through remote control                                                                                     | One client and one contract for both engines, and every command that there is. The editor asks for it when it [starts its engine](../engine-hosting/README.md#the-editors-options) | Functions in Interop to list and set variables, or to send a command as JSON: a second way that differs from the first                                                                                                                                                                          |
| D9  | The engine keeps changes, as it does for every program                                                                                  | Who has found a good value has it tomorrow. The note, the filter and the reset take away the danger                                                                                | Forget them when the editor ends: a value for a slow computer would have to be typed every morning                                                                                                                                                                                              |
| D10 | Reset sets the default that the engine tells                                                                                            | The default is read from the engine that runs, so it is never old. When another version has another default, the variable is shown as changed, and one click takes it              | A command `cvar.reset` that also forgets what was kept: the variable would follow a new default by itself. This happens once in a long time, and the author sees it anyway                                                                                                                      |
| D11 | Ctrl+Shift+P                                                                                                                            | It is the key of the game's palette, and the one that people know from other editors                                                                                               | Ctrl and the key of the game's console: it would fit an engine console, and this is the palette of the editor. A key of the whole system, with which the editor could be reached from other programs: it would take the palette away from all of them                                           |
| D12 | No undo                                                                                                                                 | It is not in a document. The default is always one click away                                                                                                                      | An entry in the history of the scene: Ctrl+Z would change the engine while somebody edits a scene                                                                                                                                                                                               |
| D13 | A picture is drawn again after every command, and a variable read again after `cvar.set`                                                | A frame too many costs nothing that anybody sees, and nothing old stays on the screen. The event says which variable was set                                                       | A mark in each command that says if it only asks: for one frame less, something that every command has to declare. Read all variables after each command                                                                                                                                        |
| D14 | The palette lives in the Shell and takes its entries from sources                                                                       | It is of the editor and not of the engine. A source is three members, and the Shell does not learn what an engine is                                                               | In the engine's project, the simplest today: the editor's commands would have to go through it                                                                                                                                                                                                  |
| D15 | What is known of an engine is read once for each connection                                                                             | The palette and the dialog open at once, and nobody waits for an answer. The events keep it true                                                                                   | Ask when the palette opens: the same lists, over and over                                                                                                                                                                                                                                       |
| D16 | One connection, also for typed lines                                                                                                    | The answer of `cmd.run` has both: the words of the console for Output, and the values                                                                                              | A second connection that asks for text: two things that can break, and must end together. Write a text from the values: words of the editor for what the engine has said                                                                                                                        |
| D17 | Changed is what somebody has set                                                                                                        | A program starts with values of its own, and on a normal day nothing is changed (S1)                                                                                               | Whatever is not the default: the note would say "1 engine variable changed" in a new workspace, and Reset would switch on what the editor has switched off                                                                                                                                      |
| D18 | The console of one engine is in Runtime, the choice between the two in LivePreview, and their UI in a feature project that uses Runtime | A console needs an engine and does not care whose it is; Runtime has the connection to both. Only LivePreview knows that there are two. A UI project holds no service              | All of it in `Oxygen.Editor.Console`: Output and the scene editor would refer to another feature. All of it in LivePreview: a console would know who uses it. The UI reaching Runtime's types through LivePreview without a reference: a dependency that nobody sees                            |
| D19 | What a variable is for is in the tooltip of its card, and not in the card                                                               | The rows stay even, read at a glance, and fit a narrow window. Who needs the sentence rests on the row                                                                             | The sentence under the name, when the dialog is wide: rows of every height, and the layout of the property rows is lost                                                                                                                                                                         |
| D20 | A section says when to open it, by the problem that an author has                                                                       | An author comes with a problem, and does not know the parts of the engine                                                                                                          | The prefix of the names: it means something only to whoever has typed it. A list of what is in the section: longer than the section                                                                                                                                                             |

## 8. Limits

- **A few hundred variables.** Today there are some dozens. They are read once,
  in one frame; the dialog makes the cards of a section when it opens.
- **At most one frame until a line begins**, in the engine it was sent to, and
  one more until a variable counts.
- **A variable that the engine changes without a command** shows its old value
  until it is set or the engine starts again.
- **Reset gives the default of the engine**, and not the value with which the
  program has started. For the few variables where these differ, it is a change
  like any other.
- **A wrong value ends a line where it stands.** What stood before it has run.
  Only wrong names are found before anything runs.
- **The UI thread never waits for an engine.** An engine that hangs leaves the
  ring turning and the editor usable.
- **The engine keeps changes when it ends in order.** After a crash, the values
  of the last start are there.
- **Answers can be long.** `find` in a big game has hundreds of lines. They go
  where long texts belong, into Output, which has its own limit.

## 9. Proof

| #   | Given, when, then                                                                                                                                                                                                                   | How                                                           |
| --- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------- |
| S1  | Given a new workspace, then no part of this shows                                                                                                                                                                                   | By hand                                                       |
| S2  | Given "contact" typed, when Tab, "false" and Enter, then the source gets the full line, and the palette is gone                                                                                                                     | Unit test, Shell                                              |
| S3  | Given the dialog with "shadow", then the cards are those whose name or help has it; when one is switched, then it has bar and reset; given it was moved and closed, when it opens, then it is there                                 | Unit test, Console and Shell; its place on the screen by hand |
| S4  | Given a game, when it starts, then the target is Game and there is a switch; when it ends, then it is Editor and there is none                                                                                                      | Unit test, LivePreview                                        |
| S5  | Given two kept values, when the engine is ready, then the note says two; when both are reset and the engine starts again, then none                                                                                                 | Unit test, Viewports; by hand over a restart                  |
| S5  | Given a variable with the origin `AppDefault` and a value that is not its default, then it does not count as changed                                                                                                                | Unit test, Console                                            |
| S6  | Given an engine that knows no `foobar`, when `vtx.occlusion.enable false; foobar` runs, then the line was sent once, as it was typed, and Output has the error of the engine                                                        | Unit test, Runtime and Output                                 |
| S7  | Given `ngin.step 600`, when it is called off, then `rpc.cancel` was sent, the answer says so, and `Running` is empty                                                                                                                | Unit test, Runtime                                            |
| S8  | Given no engine, then the dialog has "Start engine"; when the engine is back, then its variables are                                                                                                                                | Unit test, Console                                            |
| S9  | Given a line that runs in the game, when the connection ends, then it has its end and is not sent again                                                                                                                             | Unit test, LivePreview                                        |
| S10 | Given `cvar.set` from somebody else, when it has run, then this variable is read once and has the new value                                                                                                                         | Unit test, Runtime                                            |
| S11 | Given the cursor in a text field, when Ctrl+Shift+P, then the palette is open; when Esc, then the field has the cursor                                                                                                              | By hand                                                       |
| S11 | Given two windows with a palette each, when the key comes to one, then only its palette opens; given that another program is in front, then none does                                                                               | By hand                                                       |
| S12 | Given an open palette with a line, when Esc or Ctrl+Shift+P, then no source got it                                                                                                                                                  | Unit test, Shell                                              |
| S13 | Given a line for the editor, when a game starts and Enter follows, then the editor's engine gets it                                                                                                                                 | Unit test, LivePreview                                        |
| S14 | Given nine changed, when "Reset all" is confirmed, then each was reset once, and those of the other engine were not                                                                                                                 | Unit test, Console                                            |
| S15 | Given VSync on, when `gfx.vsync false` has run, then the viewport setting is off, and nothing counts as changed                                                                                                                     | Unit test, LivePreview                                        |
| S16 | Given a variable of an unknown domain with unit and help, then its card shows them                                                                                                                                                  | Unit test, Console                                            |
| S17 | Given an open dialog, when it is asked for again, then there is one, in front                                                                                                                                                       | By hand                                                       |
| S18 | Given an open dialog, when its window is minimized or closed, then so is the dialog                                                                                                                                                 | UI test, Aura; by hand                                        |
| S19 | Given a line with three commands of which the second fails, when it has run, then Output has the answer of the first and the error of the second. That nothing runs after it, and what `;` and quotes mean, is tested in the engine | Unit test, Runtime and Output                                 |

Also: given `gfx.memory.stats`, then Output has the text of the console, and not
JSON (unit test, Output); given a command that has run in the editor's engine,
then every pane is asked for once (unit test, Runtime), and the viewport shows
the new value without any input (by hand); given an open palette and dialog,
when they are closed and opened again, then nothing was asked of the engine
(unit test, Console); every unit that a variable names is in the list (it
compiles); the dialog is drawn beside the Scene Inspector and compared by eye.

## 10. Impact

- **Engine:** nothing more. The units, the order of the parameters and `cmd.run`
  are there.
- **Editor, scene schema:** the generator gives a unit by its id.
- **Editor, Interop and Runtime:** a call that draws every pane in the next
  frame. The client of remote control serves two engines now, and has no player
  in its names.
- **Editor, closing:** whether a window is the last one counts the windows
  without an owner only.
- **Editor:** in the Shell the palette with its sources, the tool window, and a
  key gesture that works in text; the new project `Oxygen.Editor.Console`, with
  its row in the [project layout](../../../PROJECT_LAYOUT.md); `IEngineCommands`
  and `EngineConsole` in Runtime; `EngineConsoles` in LivePreview; `Description`
  in `PropertyCard`; the ring in the toolbar, the note in the viewport and an
  entry in its settings.
- **Other designs:** [viewport and tools](../../scenes/viewport-and-tools.md)
  that a command draws the panes, and
  [editor shell](../../application/editor-shell.md) the palette, which leaves
  its open issues, and the tool window in its table of windows.
