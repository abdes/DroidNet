# Roadmap

- **Purpose:** Where this repository is going: the projects we work on, what
  each one brings, and where to follow it.
- **Reviewed:** 2026-12-23

[Projects](#projects) · [Shared projects](#shared-projects) · [Codes](#codes) ·
[To decide](#to-decide) · [The items in full](#the-items-in-full)

## Projects

| Project     | What it brings                                                                                      | Roadmap                                         |
| ----------- | --------------------------------------------------------------------------------------------------- | ----------------------------------------------- |
| Engine V0.1 | Renders a scene, cooks it, and loads it in a game                                                   | [Engine](projects/Oxygen.Engine/ROADMAP.md#v01) |
| Editor V0.1 | Author a scene, see it as the engine renders it, and cook it, without ever repairing a file by hand | [Editor](projects/Oxygen.Editor/ROADMAP.md#v01) |

## Shared projects

What Docking and Controls bring to every application that uses them.

| Milestone       |     | State            | What it brings                                                        |
| --------------- | --- | ---------------- | --------------------------------------------------------------------- |
| [DK-01]         | 🚧  | In&nbsp;progress | Docking is complete: a panel can float, and leave its tab group alone |
| [CT-TEXT-01]    | ⬜  | Later            | A small text editor for Lua, JSON, YAML, HLSL and plain text          |
| [CT-CANVAS-01]  | ⬜  | Later            | A drawn surface to pan, zoom, select on and change values by gestures |
| [CT-GRAPH-01]   | ⬜  | Later            | Graphs of nodes and wires, on that surface                            |
| [CT-CHOOSER-01] | ⬜  | Later            | One way to find and choose something from many                        |

The [asset editors](projects/Oxygen.Editor/ROADMAP.md#asset-editors) of the
Oxygen editor need them, and say in which order.

## Codes

A code names an area of work, and a milestone, a plan and an open item carry it,
such as `CP-01`. The roadmap of a project allocates its codes: the
[engine](projects/Oxygen.Engine/ROADMAP.md#codes), the
[editor](projects/Oxygen.Editor/ROADMAP.md#codes), and here, for the others:

| Code | Project  | What belongs to it                                      |
| ---- | -------- | ------------------------------------------------------- |
| AU   | Aura     | Windows, their decoration, tabs and documents           |
| MN   | Menus    | The menu controls                                       |
| DK   | Docking  | Panels, where they are docked, and how they are moved   |
| CT   | Controls | The other shared controls: text, canvas, graph, chooser |

The same rules hold in every roadmap:

- A code is permanent, and is never used again for something else. It has no
  state, because only milestones begin and end.
- It is unique in the repository: two letters that no roadmap has allocated.
- It names one area that a person can point at in the code. Work that fits no
  area gets a new code, never the nearest one, and there is no code for "the
  rest".
- Work that touches two areas is split, one part in each. When it cannot be
  split, it belongs to the area whose behavior the user sees change.

## To decide

Open items of Aura and of the menus that belong to no milestone. The maintainer
decides what happens to each: a proposal, a GitHub issue, or drop it.

| Item                                   |     | Kind         | What it is                                         |
| -------------------------------------- | --- | ------------ | -------------------------------------------------- |
| [Title bar options of Aura]            | 🐞  | Fault        | Options that nothing reads.                        |
| [Window decoration of Aura]            | 💤  | Put&nbsp;off | Change it while the application runs.              |
| [Services for each window]             | 💤  | Put&nbsp;off | A container of services with the life of a window. |
| [Pinned tabs show no forbidden cursor] | 🐞  | Fault        | The README promises one.                           |
| [Menus]                                | 💤  | Put&nbsp;off | Tests of whole scenarios, and two keys.            |

### Title bar options of Aura

`ShowTitle`, `DragBehavior` (`TitleBarOptions.cs`) and the button `Placement`
(`WindowButtonsOptions.cs`) can be set and do nothing. The plan was to show the
title, bound to the window and shortened with a tooltip, to let the application
choose the regions that drag the window or none, and to place the buttons on the
left.

### Window decoration of Aura

Edit the decoration of a window while it runs, save it for each window, and
follow a change of the settings. A title bar from a custom template. A smooth
change of backdrop with the theme.

### Services for each window

For view models, data and services that must end with their window. The menu
providers would come from it, and shared services from the application. It was
put off because nothing needed it.

### Pinned tabs show no forbidden cursor

The [README](projects/Aura/src/Drag/README.md) says that the pointer shows a
forbidden sign over pinned tabs. No code sets a cursor.

### Menus

Tests of pointer navigation, keyboard traversal, access keys and every way to
close a menu. The Home and End keys in the menu bar and in columns
(`MenuBar.cs`, `ColumnPresenter.cs`).

The original plans of Aura are in Git:
`git show fd7811cd5:plan/phase11-analysis.md` and
`plan/window-decorations-spec.md`.

## The items in full

What each one must make possible. How it is done is for its design, and in what
steps is for its plan.

### DK-01

**Panels are arranged once or twice, and then stay.** Where a dock stands is
chosen: the author presses the button of a panel, points at a place, and takes
left, right, top, bottom or the middle of it. That exists, and it stays the way
it is. Tabs are dragged, as those of documents: along each other, to the tabs of
another dock, or out of them to float.

What it must make possible:

- An author with two displays drags Output to the second one. It floats in a
  window of its own, stays above the main window, and closes with it.
- They bring it back, and it is where it was before.
- Of three panels in one place, they move only one.
- They do all of it with the keyboard.
- The same docking works in a window and in a panel of another application.
  Docking says what it needs of its host. Aura.Docking, a new project, is the
  host for windows.
- What they arranged can be described completely, so that it can be saved: what
  is docked where, its size, what is minimized and what floats.

Design: [docking](projects/Docking/docs/design.md).

Docking and Aura.Docking are built, with a demo. What remains is to change the
projects that use docking to it: the shell of the Oxygen editor, the debugger of
Routing, and the tests of the cooking panel. They do not build until then.

### CT-TEXT-01

**A few lines of code are changed where they are used.** The full code editor of
the author stays for everything longer.

What it must make possible:

- The author opens a Lua script, a JSON or a YAML file, corrects a value and
  saves, without leaving the application.
- They write the function of a node in a material and see its connectors appear.
- An error stands at its line, with its reason, and Problems leads to it.
- Several texts are open at once, and each keeps its cursor and its scroll
  position.
- Accents, emoji and other languages can be typed.
- A new language is a set of rules, not a new editor.

It has colors, line numbers, selection, find, and copy and paste. It has no
features for huge files, for touch or for a pen. Undo is the document's.

### CT-CANVAS-01

**A drawn surface, without any control in it.** The graph needs it first. Input
mappings, animation curves and the texture view need the same movements.

What it must make possible:

- The author moves and zooms with the mouse and the keyboard, zooms to what is
  selected or to everything, and always sees the zoom.
- They select one thing or many, with a click, with Shift or with a frame.
- They drag a number or a color where it is drawn. A click leads to its field.
- A menu or the color picker opens at the point they clicked.
- A drag is one step of undo, and Escape takes it back.
- With thousands of drawn things, moving stays smooth.
- A screen reader can tell what is there.

The gestures of the number box and the picker of the color box exist, but only
inside these controls.

### CT-GRAPH-01

**A graph that knows nodes, connectors and wires, and nothing about materials.**

What it must make possible:

- The author connects nodes, and a wire that makes no sense is refused with the
  reason.
- They pull a wire to an empty place and are offered what makes sense there.
- They group nodes, name and tint the group, and make a reusable node of it.
- They press one key, and a graph of forty nodes can be read.
- They find a node by its name, and go into a reusable node and back.
- Another editor uses it with its own kinds of nodes and values.

### CT-CHOOSER-01

**Finding one of many is the same everywhere.** The asset picker, the command
palette and Add node in the mockup each solve it on their own.

What it must make possible:

- The author types a part of a name, or the name another tool uses, and presses
  Enter.
- They browse places, each with its own things, when they do not know the name.
- They mark favorites, which are the same wherever they show.
- They see a picture where a picture tells more than a name.
- They are offered only what fits where they started.

[DK-01]: #dk-01
[CT-TEXT-01]: #ct-text-01
[CT-CANVAS-01]: #ct-canvas-01
[CT-GRAPH-01]: #ct-graph-01
[CT-CHOOSER-01]: #ct-chooser-01
[Title bar options of Aura]: #title-bar-options-of-aura
[Window decoration of Aura]: #window-decoration-of-aura
[Services for each window]: #services-for-each-window
[Pinned tabs show no forbidden cursor]: #pinned-tabs-show-no-forbidden-cursor
[Menus]: #menus
