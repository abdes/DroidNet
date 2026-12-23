# Roadmap

- **Purpose:** Where this repository is going: the projects we work on, what
  each one brings, and where to follow it.
- **Reviewed:** 2026-12-23

[Projects](#projects) · [Codes](#codes) · [To decide](#to-decide)

## Projects

| Project     | What it brings                                                                                      | Roadmap                                         |
| ----------- | --------------------------------------------------------------------------------------------------- | ----------------------------------------------- |
| Engine V0.1 | Renders a scene, cooks it, and loads it in a game                                                   | [Engine](projects/Oxygen.Engine/ROADMAP.md#v01) |
| Editor V0.1 | Author a scene, see it as the engine renders it, and cook it, without ever repairing a file by hand | [Editor](projects/Oxygen.Editor/ROADMAP.md#v01) |

## Codes

A code names an area of work, and a milestone, a plan and an open item carry it,
such as `CP-01`. The roadmap of a project allocates its codes: the
[engine](projects/Oxygen.Engine/ROADMAP.md#codes), the
[editor](projects/Oxygen.Editor/ROADMAP.md#codes), and here, for the others:

| Code | Project | What belongs to it                            |
| ---- | ------- | --------------------------------------------- |
| AU   | Aura    | Windows, their decoration, tabs and documents |
| MN   | Menus   | The menu controls                             |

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

[Title bar options of Aura]: #title-bar-options-of-aura
[Window decoration of Aura]: #window-decoration-of-aura
[Services for each window]: #services-for-each-window
[Pinned tabs show no forbidden cursor]: #pinned-tabs-show-no-forbidden-cursor
[Menus]: #menus
