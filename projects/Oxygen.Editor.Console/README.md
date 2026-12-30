# Oxygen.Editor.Console

The UI of the engine's commands and variables in the editor. An author presses
Ctrl+Shift+P and types a line for the engine that draws the viewports, or for
the game that Play has started. This project completes the line, and shows which
of the two gets it. To change several variables, the author opens a dialog,
moves it beside the picture, and closes it when done.

The editor uses it by listing one module among those of a project session:

```csharp
new LivePreviewSessionModule(),
new ConsoleSessionModule(),
```

## How it works

- `EnginePaletteSource` is the `IPaletteSource` of the session. It completes
  names, then the values that a variable or a parameter accepts, from what the
  engine has told of itself. It holds no list of its own.
- `EngineTargetSwitch` stands before the line and in the dialog while a game
  runs, and chooses between Editor and Game.
- `EngineVariablesWindow` is the Shell's `IEngineVariables`: it shows the dialog
  in a tool window beside the window that asks. `EngineVariablesViewModel` has
  its sections, search, the changed ones and the reset. An `EngineVariableCard`
  is one variable, shown by the control of `Oxygen.Editor.Controls` that fits
  its kind.
- `EngineDomain` has a title, an icon and a sentence for the domains it knows.
  The sentence says when to open the section, by the problem somebody has. A new
  domain of the engine shows under its own name; add a row to give it a better
  one.

What a line means is decided by the engine. What is known of an engine, and what
runs in it, is in Runtime's `EngineConsole`; which of the two engines a line
goes to is in LivePreview's `EngineConsoles`.

## Where to go next

- [The design](../Oxygen.Editor/design/preview/engine-console/README.md): what
  the author sees, and why it is built this way.
- [Runtime](../Oxygen.Editor.Runtime/README.md): the console of one engine.
- [Shell](../Oxygen.Editor.Shell/README.md): the command palette.
