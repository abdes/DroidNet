# The editor remembers

- **Purpose:** Deliver
  [what the editor keeps](../design/application/project-workspace-shell.md#10-persistence-and-round-trip),
  [the layouts of the workspace](../design/application/editor-shell.md#54-layout-and-routing)
  and
  [the kinds of windows](../design/application/editor-shell.md#52-window-kinds).
- **Status:** Built on the branch `feature/editor-remembers`, cut from
  `feature/material-emission`, which has the docking it needs. It is not merged.
- **Reviewed:** Not yet

At the end, an author closes the editor in the evening and finds it in the
morning as it was: the panels, also the one on the second display, the open
documents, the windows, and inside each panel what they had arranged. When they
go from a scene to a material, the panels change with them, and change back.

This is [ED-LAYOUT-01](../ROADMAP.md#ed-layout-01) and
[#89](https://github.com/abdes/DroidNet/issues/89).

[What is forgotten today](#what-is-forgotten-today) ·
[Not included](#not-included) · [Slices](#slices) ·
[S1](#s1-one-way-to-keep-state) · [S2](#s2-the-workspace-comes-back-as-it-was) ·
[S3](#s3-the-layout-follows-the-document) · [S4](#s4-kinds-of-windows) ·
[S5](#s5-the-documents-come-back) · [S6](#s6-panels-keep-what-is-in-them) ·
[What was verified](#what-was-verified)

## What is forgotten today

| What                                                                         | Today                                               | Slice |
| ---------------------------------------------------------------------------- | --------------------------------------------------- | ----- |
| The arrangement of the panels                                                | The same at every start, for every project          | S2    |
| An arrangement for each kind of document                                     | There is one for all                                | S3    |
| The position of the workspace window                                         | One for all projects, because it is kept by its URL | S4    |
| The open documents, and those in windows of their own                        | The default scene opens alone                       | S5    |
| Content Explorer: view, order, tile size, details pane, widths, open folders | Only the folder is kept                             | S6    |
| Scene Explorer: open nodes, the selection                                    | Only folders of a scene are kept, in the scene      | S6    |
| Open sections of Properties, the Material Editor and the Model Editor        | Always as they are made                             | S6    |
| Cooking: the width of the list, Show all                                     | Lost                                                | S6    |
| Problems: whether errors and warnings show                                   | Lost                                                | S6    |
| Engine variables: open sections, only the changed ones                       | Lost, only its window comes back                    | S6    |
| The order of the recent projects                                             | Always by date                                      | S6    |

What is kept is kept in four ways: a setting, two columns of `ProjectsUsage`,
and the table `WindowPlacements`. Eleven classes load and save settings, and
seven of them have their own copy of the same code for versions, the order of
writes and failures. S1 makes one of them all.

## Not included

- What the design says ends with the session, such as searches and undo.
- Layouts that people name, share, export or choose from a list.
- Panels in a document window: [ED-WINDOW-01](../ROADMAP.md#ed-window-01).
- One Properties panel for every document:
  [ED-PROPS-01](../ROADMAP.md#ed-props-01). Until then a material is edited in
  its document.
- Opening something in another window on request:
  [#90](https://github.com/abdes/DroidNet/issues/90).

## Slices

Six slices. S1 changes how everything that is kept today is kept, so every later
slice only says what its record is. It is a session of its own because it
changes eleven classes in eight projects. The maintainer has to live with S2
before S3 lets the layout change by itself. S3 comes early because it has the
greatest risk: floating windows would be closed and made again each time another
document is activated. S4 has to come before S5, which opens windows from what
was kept. S6 is many small records in many panels, and nothing waits for it.

One fact can change S3: how long a change of layout takes with two floating
panels. S3 starts by measuring it. When the author would notice it, `Docker`
keeps the windows of panels that float in both layouts, and that is part of S3.

| Slice             | Result                                                         | Needs  | Size      | State   | Proof                                                                                                              |
| ----------------- | -------------------------------------------------------------- | ------ | --------- | ------- | ------------------------------------------------------------------------------------------------------------------ |
| S1                | Everything that is kept today is kept in one way               | -      | 1 session | Done    | 2026-12-31: 2,359 tests passed; the maintainer saw all three come back                                             |
| S2                | A project opens with its panels as they were, and can be reset | S1     | 1 session | Done    | 2026-12-31: 552 tests passed; the maintainer saw the panels come back                                              |
| S3                | Scenes, materials and models each have their own layout        | S2     | 1 session | Done    | 2026-12-31: 1,353 tests passed, a change takes 141 ms instead of 483; the maintainer saw each kind keep its layout |
| S4                | Each project has its window where it was                       | S1     | 1 session | Done    | 2026-12-31: 1,066 tests passed; the maintainer saw the windows come back, and torn-out ones close with the project |
| S5                | A project opens with its documents, also in their windows      | S3, S4 | 1 session | Done    | 2026-12-31: 2,572 tests passed; the maintainer saw the documents come back, also in their own windows              |
| S6                | The panels are inside as they were left                        | S1     | 1 session | Done    | 2026-12-31: 2,306 tests passed; the maintainer saw the panels and the selection come back                          |
| Full verification | Once, for the whole feature                                    | S6     | -         | Reduced | 2026-12-31: see [what was verified](#what-was-verified)                                                            |

## S1: one way to keep state

Builds `KeptState` of
[what the editor keeps](../design/application/project-workspace-shell.md#10-persistence-and-round-trip).

**Changes in `Oxygen.Editor.Data`:** `KeptState<T>`, over
`IEditorSettingsManager`, which from now on serves one operation at a time. It
knows the key, the version and the scope of a record, and for a project also the
project's id, so a copied project does not take over the state of another one.
Whoever closes a window, a session or the editor asks it to write what is left.

**Changes in the eleven classes that load and save settings:** each keeps its
record and the text of its failures, and nothing else of it. They are
`BuildPakWorkflow`, `PlaySettings`, `PreviewSettingsService`,
`ModelEditorLayout`, `OutputViewModel`, `SceneNodeInteraction`,
`CodeEditorService`, `PaletteHistory`, `ToolWindowPlacements`,
`TransformToolSettingsService` and `ViewportStateService`. Their keys and
records stay, so nothing that is kept now is lost.

**Deletes:** their own loops of writes, checks of versions and projects, and
flags for a change made while loading. The settings manager and the database
context that the preview settings had for themselves go too.

**Tests**, all unit tests: `KeptStateTests` (a round trip, another version,
another project, an unreadable record, a store that fails and then works, one
write after several changes, a change made while loading wins, a write before
the close). The tests of the eleven classes lose the cases that repeat these.

**Done when** those tests pass, no class outside `KeptState` calls
`SaveSettingAsync`, and the maintainer sees that Output, the snapping steps and
the viewports of a scene are as before the change.

## S2: the workspace comes back as it was

Builds the steps 1 to 3 of
[layout and routing](../design/application/editor-shell.md#54-layout-and-routing)
with the one layout `scene`, the store, the preset and the reset.

**Changes in `Oxygen.Editor.Shell`, `Layout/`:**

- `WorkspacePreset`: the name of a layout and the first place of each panel. The
  Shell makes a `DockingLayout` of it with a `Docker` that shows nothing.
- `WorkspaceLayouts`: opens a layout by its name, turns its open panels into
  routes, restores it when they are active, keeps it with `KeptState`, and
  resets it. It is the layout store of the design.
- `DockingWorkspaceViewModel` leaves all of this to it. The workspace gives it
  the project's settings scope, because the Shell does not know projects.
- `PanelRoutes`: a panel without a place opens where the preset has it.
- `ShellCommands`: `View.ResetLayout`, and its item in the View menu.

**Changes in `Oxygen.Editor.Composition`:** `WorkspaceViewModel` opens the
layout `scene`. `WorkspaceLayoutModule` has its preset, with the places that the
URL has today, and gives the Shell the project's settings scope.

**Changes in `Aura.Docking`:** a window that floats shows only when the main one
does, and without taking the focus from it.

**Deletes:** the parameters of places in the routes of panels
(`ParametersExtensions`, `RoutedDockable.DeferredDockingInfo` in the Shell), the
code that docks each panel by them, and the fixed URL in `WorkspaceViewModel`.

**Tests**, all unit tests: `WorkspacePresetTests` (the preset of scenes gives
today's arrangement) and `WorkspaceLayoutsTests` (a round trip as JSON, nothing
kept while restoring, a panel that no longer exists, a panel that the layout
does not know, reset).

**Done when** those tests pass, and the maintainer sees in the editor:

- After closing and opening the project again, a moved, a minimized, a closed
  and a floating panel are as they were, and the floating one is on the second
  display. The View menu shows one that was closed while it floated where it
  floated.
- The same after switching to another project and back. The other project has
  its own arrangement.
- After five starts without touching anything, no panel has another size.
- Floating windows come with the main window, and not before it or in front of a
  question it asks.
- View > Reset Layout brings back the first arrangement.

## S3: the layout follows the document

Builds
[the layout follows the document](../design/application/editor-shell.md#54-layout-and-routing).

**Before the code:** the
[design of the Model Editor](../design/asset-editors/model-editor.md) promises
that opening a model changes no layout (ME-3, M-ED3). That promise goes, as the
roadmap says.

**Changes in `Oxygen.Editor.Shell`:**

- `DocumentEditorDescriptor` names the layout of its kind.
- `WorkspaceLayouts` follows `IDocumentArea.ActiveDocumentChanged`. It keeps the
  layout that goes, and navigates to the other one only when the name changes.
- `DockingWorkspaceViewModel`: another name makes the router activate every
  route again, and today a second activation fails because the document area and
  the panels exist already. It keeps what is open.

**Changes in the features:** the Material Editor and the Model Editor name their
layouts. `FirstLayouts` in `Oxygen.Editor.Composition` has the presets of all
kinds, because a preset names the panels of other features. That of materials
leaves out the Scene Explorer and Properties, which show nothing of a material
yet. That of models is the one of scenes, because both panels follow the active
model.

**The measurement** of 2026-12-31, by `LayoutSwitchBenchmarks` in Release, with
40 changes between the layouts of a scene and of a material. The panels are
lists and no route is activated, so the editor itself takes longer.

| In milliseconds                        | No panel floats | Two float, before  | Two float, after |
| -------------------------------------- | --------------- | ------------------ | ---------------- |
| Until anything changes, median         | 10              | 307                | 23               |
| The change itself, median              | 9               | 42                 | 16               |
| Until it is drawn, median (95 %, most) | 106 (274, 325)  | 483 (1,044, 1,072) | 141 (560, 608)   |
| The main window lost the focus         | 0 of 40         | 40 of 40           | 0 of 40          |

An author notices half a second, and typed into the wrong window after each
change. So the windows of panels that float in both layouts stay, and one that
is in its place already is not moved. `Aura` asks the display whether it is on
only after it placed a window, so nothing waits for the answer.

The slow ones were collections of garbage, which stopped everything for up to
373 ms and longer each time, because no `DockPanel` was ever released: its timer
and its handler held each other through WinUI. Now a timer has a handler only
while its owner is in use, also in the output console, the viewport and the
window of a floating dock. Measured again with two floating panels: median 125
ms, 95 % 156 ms, most 170 ms. Without: 82, 105 and 106 ms. Of 99 docks that were
made, only the 4 open ones are left.

**Change in `Docking`:** `RestoreLayoutAsync` keeps the hosts whose panels float
in both layouts, with their place and size of the new layout. A host that has to
be made does not take the focus. In `Aura`, a window that is put in its place is
not activated by that.

**Tests**, all unit tests: `WorkspaceLayoutsTests` (another kind changes the
layout, the same kind does not, each keeps its own changes, no document keeps
the layout, a kind without a preset, quick changes end with the last document).
`DockingLayoutTests` when `Docking` changes.

**Done when** those tests pass, the measurement is written here, and the
maintainer sees in the editor:

- Activating a material hides the panels of scenes, and going back shows them as
  they were, with their selection.
- Output is moved with a material active. It is there for every material, also
  after a restart, and not for scenes.
- With two floating panels, changing between a scene and a material does not
  flicker, and does not take the focus from the document.
- The first layouts of materials and models are the ones they want.

## S4: kinds of windows

Builds
[the kinds of windows](../design/application/editor-shell.md#52-window-kinds)
and the position of each window.

**Change in `Routing.WinUI`:** the router asks an `IWindowSource` for the window
of a target. The default one takes it from the container by its key, as before.

**Change in `Aura`:** a new window's first place is noted before anybody is told
of it, so that it can be put in its place before it shows.

**Changes in `Oxygen.Editor.Shell`, `Windows/`:** `WindowKind` (its target, its
page, its Aura category, its style with the menu, and whose position is kept)
and `WindowKindFactory`, which is the router's window source and creates every
window that it opens. All of them have the same frame, `RoutedWindow`.

**Changes in `Oxygen.Editor.Composition`:** the kinds Start, Workspace and
Document replace the constants of `EditorWindows`. `WindowPlacementService`
keeps a position with `KeptState`: that of the workspace for its project, and
that of the Start window for the user. It follows Aura's new windows, and no
longer the router.

**Deletes:** the three keyed `Window` registrations of `ApplicationModule`, and
the table `WindowPlacements` with its positions by URL. Each window opens once
at its default position after this change.

**Tests**, all unit tests: `WindowKindFactoryTests` (each kind has its category,
style and menu, an unknown kind is refused), `WindowPlacementServiceTests` (two
projects, the Start window), `TopologyTests` without the three registrations and
with the router over the real window manager, and the test of the migration of
the database.

**Done when** those tests pass, no keyed `Window` registration is left, and the
maintainer sees that two projects open their windows in different places, and
that the Start window and a torn-out document behave as before.

## S5: the documents come back

Builds the open documents of
[what the editor keeps](../design/application/project-workspace-shell.md#10-persistence-and-round-trip).

**Changes in `Oxygen.Editor.Shell`, `Documents/`:** `OpenDocumentsState` keeps
the files of the open documents, the order of their tabs, the active one, and
the window that has each, with the position of a document window. It opens them
again through `IDocumentArea`. A file that is gone is left out, and named in one
result for all.

**Changes in `Documents` and `Aura`:** the source of the tabs is told when
somebody drags a tab to another place in its window. Only Aura knew the order
before.

**Changes in `Oxygen.Editor.Composition`:** `WorkspaceViewModel` opens what was
kept, and the default scene when there is nothing. Closing the project keeps the
documents as they were before the close.

**Deletes:** `LastOpenedScene` with its column, its method and its writer in
`SceneDocumentLifetime`, and the step that made a default scene of it
(`MigrateDefaultSceneAsync`). A project from before default scenes opens without
a scene once.

**Tests**, all unit tests: `OpenDocumentsStateTests` (order and active one, a
file that was moved or is gone, a document in its own window, a close that was
cancelled keeps the state, nothing kept opens the default scene) and the test of
the migration of the database.

**Done when** those tests pass, and the maintainer sees in the editor: a scene
and two materials, one of them in a window of its own on the second display,
come back with the same tab active; the default scene opens in a new project;
and a deleted material is told once and does not stop the others.

## S6: panels keep what is in them

Builds the rest of
[what the editor keeps](../design/application/project-workspace-shell.md#10-persistence-and-round-trip),
each with one `KeptState`.

**Changes:**

- `Controls/DynamicTree`: a tree tells what somebody opened or closed, and not
  what it opened on its own for a search or a selection.
- `Oxygen.Editor.ContentExplorer`: `AssetBrowserPresentation` and the widths of
  the panes for the user; the folder and the open folders for the project, in
  `KeptFolders`.
- `Oxygen.Editor.Scenes`: `SceneNodeInteraction` also keeps the open nodes and
  the selection. A folder of the Scene Explorer keeps its state in the scene, as
  before.
- `Oxygen.Editor.Controls`: `PropertiesExpander` gets the name of its section,
  and `OpenSections` keeps which the user opened and closed. The sections of
  Properties, the Material Editor and the Model Editor have names.
- `Oxygen.Editor.Cooking`, `Oxygen.Editor.Problems`, `Oxygen.Editor.Console` and
  `Oxygen.Editor.ProjectExplorer`: what the table above says of them. The widths
  of the list of recent projects are in the same record as its order.
- `Oxygen.Editor.Data.Testing`: the settings in memory that these tests share.

**Deletes:** `ContentExplorerState` in `ProjectsUsage` with its column and its
method, and the setting `HomeViewColumnWidths`. The Content Explorer opens once
at its first folder after this change, and the recent projects with their first
widths.

**Tests**, all unit tests, one per panel: what is changed is there with a new
view model, and a value that no longer exists, such as a deleted folder, is left
out. And the test of the migration of the database.

**Done when** those tests pass, `ProjectsUsage` has no state of a panel, and the
maintainer sees each row of the table above survive a restart.

## What was verified

The maintainer replaced the full verification by a smaller one, because a run of
everything costs more than it would find.

- The unit tests of the projects that each slice changed, and the UI tests of
  `Aura` and of `Oxygen.Editor.Controls`.
- Each slice in the editor, by the maintainer.
- The C# analyzers on `Docking`, `Oxygen.Editor.Data` and the libraries they
  use, which give no warnings.

Not run at the end: the other UI and integration tests, and the analyzers on the
other projects. They may hold tests that this feature broke.
