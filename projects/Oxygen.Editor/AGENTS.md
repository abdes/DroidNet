# Oxygen.Editor

## What to read

| Work                                        | Must read                                               |
| ------------------------------------------- | ------------------------------------------------------- |
| C++ in the editor: interop, native commands | [The engine's C++ rules](../Oxygen.Engine/rules/cpp.md) |

## Rules

- The editor owns authoring; the engine owns execution; interop exposes stable
  engine capabilities. Use the engine through its supported APIs, never through
  its private headers, renderer internals or cooked binary layouts. Native DLL
  discovery is bootstrap infrastructure.
- An authoring feature is complete only with its undo and redo, unsaved state,
  saving, live preview, cooking and validation.
- The user sees every failure, with its reason, in the editor. A log is not
  enough. A missing optional input warns, and the work goes on.
- Never offer less than the engine can do. A limit in the editor that the engine
  does not have is a fault to report.
- Look for the existing control first: `Aura` for windows, tabs and menus, then
  `Controls`, `Oxygen.Editor.Controls` and `Oxygen.Editor.Pickers`. Extend it
  there.
- Write authoring data through its schema, and give it to the cooker. Never edit
  cooked output, or build it by hand.
- Missing native APIs or field mappings are implementation work, in the engine
  and under [its rules](../Oxygen.Engine/AGENTS.md); an unsupported warning does
  not complete a required capability.
- Before public release, the editor reads only the engine's current cooked
  formats. Do not add private version pins, compatibility readers or fallback
  paths.
- The editor's actual startup is `projects/Oxygen.Editor/src/Program.cs`, not
  the default WinUI XAML entry point; its DI and routing wiring is
  `projects/Oxygen.Editor.Composition/src/EditorModule.cs`.
- The editor and interop builds use the engine SDK installed in
  `projects/Oxygen.Engine/out/install/<Configuration>`; they do not build the
  engine. When the editor needs a new SDK, ask the maintainer to build and
  install it.
- The editor's C++ is C++20. Keep C++23 types out of what it includes, and use
  the Oxygen `Result` at its APIs.
- Where new code belongs is decided by the
  [project layout](../../design/editor/PROJECT-LAYOUT.md).
- Maintain one concise milestone validation summary in
  [IMPLEMENTATION_STATUS.md](../../design/editor/IMPLEMENTATION_STATUS.md), not
  an execution log. Assign new fixes to named gap-closing milestones; do not
  reopen or supersede delivered milestones to absorb them.
