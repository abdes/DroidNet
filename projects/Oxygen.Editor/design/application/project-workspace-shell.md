# Project workspace shell

Status: `review`

## 1. Purpose

Define the V0.1 startup and project activation shell: Project Explorer first,
project create/open workflows, workspace window activation, workspace
restoration, and visible failure behavior.

This LLD owns the user-facing flow across Project Explorer and workspace shell
boundaries. It does not own project metadata policy, editor runtime internals,
scene documents, or content pipeline execution.

## 2. PRD Traceability

| ID            | Coverage                                                                                                 |
| ------------- | -------------------------------------------------------------------------------------------------------- |
| `REQ-001`     | Project Explorer is always the first visible editor experience on normal launch.                         |
| `REQ-002`     | Recent projects, create/open project, invalid project state, and transition to workspace.                |
| `REQ-003`     | Workspace and recent document/layout restoration after project activation, with visible partial failure. |
| `REQ-022`     | User-triggered project workflows expose success/failure results.                                         |
| `REQ-024`     | Open/create failures are not silent log-only failures.                                                   |
| `SUCCESS-001` | V0.1 starts from Project Explorer and reaches an authoring workspace without manual file edits.          |

## 3. Architecture Links

- `ARCHITECTURE.md` sections 6, 7, 8, 10, 13, 15.
- `editor-workflows.md` sections 3, 4.1, 5.
- `PROJECT_LAYOUT.md` ownership for `Oxygen.Editor`,
  `Oxygen.Editor.ProjectExplorer`, `Oxygen.Editor.Projects`,
  `Oxygen.Editor.Runtime`, `Oxygen.Editor.Documents`, and
  `Oxygen.Editor.Routing`.
- `diagnostics-operation-results.md` for operation result shape and presentation
  rules.
- `project-services.md` for project metadata, content roots, and validation.
- [scope-topology.md](scope-topology.md) for the project session, its lifecycle
  and the workspace window's scope.

## 4. Current Baseline

- `Oxygen.Editor.App` starts normal launch by navigating to `/pe/home` in a
  `wnd-pe` window. Only that startup navigation stops the application when it
  fails.
- `Oxygen.Editor.ProjectExplorer` provides Home, New, and Open surfaces. Its
  view models build a `ProjectActivationRequest` and call
  `IProjectActivationCoordinator.ActivateAsync`, which returns one
  `OperationResult`; the view models present it inline.
- `ProjectActivationCoordinator` (`Oxygen.Editor.Composition`) recovers the
  project's cooked publication, validates and stages the project load, prepares
  closing the open session's documents, then closes the previous session, opens
  the project's session through `IProjectSessionHost` and navigates `/we` in
  `wnd-we` with target replacement. A failed navigation closes the session it
  opened ([scope-topology.md](scope-topology.md) 5.6).
- The workspace window creates its scope under the session's
  (`ISessionWindows.OpenWindow`), applies the initial dock route, starts the
  preview, which starts the engine and mounts the project's content, and opens
  the project's initial scene.
- `WindowPlacementService` opens the workspace window where that of the same
  project was closed, and the Start window where the user left it.
- Project Explorer view models still return `bool` to their views after
  presenting the operation result.
- Workspace restoration is the initial dock route, the window's placement and
  the initial scene; it is not yet an operation with its own partial-failure
  diagnostics.

## 5. Target Design

Project activation is a staged workflow with one shell-owned coordinator. The
coordinator receives a create/open request from Project Explorer, calls project
services, runs workspace activation, requests workspace restoration, and
publishes one operation result.

The Project Explorer is engine-independent. Native runtime directory discovery
belongs to process bootstrap. Engine startup, surface creation, cooked-root
mounts, and scene sync happen only after a project context exists and the
workspace/runtime path needs them.

```mermaid
flowchart LR
    Launch[Application Launch]
    Browser[Project Explorer]
    Request[Create/Open Request]
    Validate[Request Validation]
    Project[Project Services]
    Activate[Workspace Activation]
    Restore[Workspace Restoration]
    Result[Operation Result]

    Launch --> Browser
    Browser --> Request
    Request --> Validate
    Validate --> Project
    Project --> Activate
    Activate --> Restore
    Restore --> Result
    Validate -. failure .-> Result
    Project -. failure .-> Result
    Activate -. failure .-> Result
    Restore -. partial failure .-> Result
```

Target invariants:

1. The Project Explorer is always reachable and is the first visible route on
   normal launch.
2. Opening or creating a project does not navigate to the workspace until the
   project's session is open.
3. Navigation to workspace is owned by a shell-level activation workflow, not
   scattered across individual Project Explorer controls.
4. Workspace restoration is best effort. Critical project activation failure
   blocks workspace entry; non-critical restoration failure allows entry and is
   visible.
5. Project Explorer remains usable after a failed open/create attempt.
6. Closing a workspace does not corrupt the active project record or recent
   project state.
7. A failed workspace activation after window creation closes the partially
   created workspace window and returns the visible result to Project Explorer.

## 6. Ownership

| Owner                           | Responsibility                                                                                                                                      |
| ------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------- |
| `Oxygen.Editor`                 | application bootstrap, Project Explorer startup route, native runtime discovery failure routing                                                     |
| `Oxygen.Editor.Composition`     | project activation coordinator, project session host, workspace window and its scope, window placement, close and exit participants                 |
| `Oxygen.Editor.ProjectExplorer` | Project Explorer pages, create/open/recent-project UX, request construction, inline project workflow result presentation                            |
| `Oxygen.Editor.Projects`        | project load/create validation and project context creation; no workspace UI and no native interop                                                  |
| `Oxygen.Editor.Runtime`         | runtime lifecycle and mount preparation requested after workspace activation; no Project Explorer UI and no startup dependency for Project Explorer |
| `Oxygen.Editor.Shell`           | docking workspace, initial dock layout, document areas, close and exit                                                                              |
| `Oxygen.Editor.Documents`       | recent document restoration contract once a project workspace exists                                                                                |
| `Oxygen.Editor.Data`            | persistent recent project, layout, placement, and workspace-restoration records                                                                     |
| `diagnostics services`          | operation result publication, aggregation, and output/log panel correlation                                                                         |

## 7. Data Contracts

### Project Activation Request

Represents a user intent from the Project Explorer.

Required fields:

- `Mode`: `OpenExisting` or `CreateFromTemplate`.
- `CorrelationId`: stable ID for diagnostics and log correlation.
- `RequestedAt`: timestamp.
- `SourceSurface`: diagnostic-only value identifying the originating Project
  Browser surface: `Home`, `Open`, or `New`.

Open-existing fields:

- `ProjectLocation`.
- Optional `RecentEntryId` from recent project state. This is a recents hint,
  not project identity.

Create-from-template fields:

- `TemplateId` or template location.
- `ProjectName`.
- `ParentLocation`.

### Project Activation Context

Shell-side wrapper created only after project services accept the request. It
references the project-services-owned `ProjectContext`; it does not copy or fork
project facts into a parallel shell model.

Required fields:

- project identity.
- project display name.
- project root path.
- project usage record identity when available.
- project-services-owned project context handle.
- workspace restoration request.

The shell may read identity and display fields for routing and diagnostics. It
must not copy authoring mounts or content-root policy out of the project
context.

### Workspace Restoration Request

Describes restore work after project context exists.

Required fields:

- project identity.
- last workspace route/layout, if any.
- last opened documents, if any.
- window placement key.
- content explorer state, if any.

### Workspace Restoration Result

Classifies restoration as:

- `None`: no previous state exists.
- `Complete`: all requested state restored.
- `Partial`: workspace opened, but one or more restore items failed.
- `Failed`: restoration failed before workspace could be shown.

Rules:

- `Failed` blocks workspace entry and closes any partially created workspace
  window.
- `Partial` allows workspace entry and aggregates per-item restore failures into
  the top-level project activation result.
- Each failed restore item also emits a diagnostic record so the output/log
  panel can show details.
- Dock-layout failure is `Partial` when the default workspace layout can be
  shown. If the workspace shell is already created and then found unusable, the
  result is `Failed` and the partially created workspace window is closed.

## 8. Commands, Services, Or Adapters

### Shell Activation Coordinator

Editor-scope service, `ProjectActivationCoordinator`, owned by
`Oxygen.Editor.Composition`. The coordinator survives the Project Explorer to
workspace window transition and is reused for each activation attempt.

Responsibilities:

- accept `ProjectActivationRequest`.
- validate request shape before touching project state.
- call project services to create/load project context.
- invoke Project Creation Service for create-from-template requests and then
  activate the created project in the same workflow.
- update recent project/template usage only after successful project context
  creation.
- navigate from Project Explorer to workspace.
- request workspace restoration.
- emit one operation result for the complete workflow.

The coordinator returns a typed operation result, not `bool`.

The coordinator owns recent-project updates. Project Explorer view models and
project services do not update recent usage during open/create activation.

### Threading And Cancellation

Activation is asynchronous and cancellable.

Rules:

- file I/O and project validation run asynchronously off the UI-critical path.
- UI dispatcher access is limited to Project Explorer state updates, window
  navigation, and result publication to UI-bound stores.
- each activation request carries a cancellation token.
- closing the Project Explorer during activation cancels the workflow before
  workspace navigation starts.
- cancellation before the project's session opens leaves the open session
  unchanged.
- cancellation after workspace window creation closes the partially created
  workspace window and returns a `Cancelled` result where the originating UI
  still exists.
- only one activation attempt can be in progress per host process unless a later
  multi-project design explicitly changes this.

### Project Explorer View Models

Project Explorer view models construct requests and present results. They do not
decide final workspace navigation once the coordinator exists.

Allowed state:

- currently selected template/recent project/folder.
- local loading state.
- latest operation result for inline presentation.

Disallowed state:

- current project object.
- workspace router details beyond invoking the shell activation coordinator.
- engine service state.
- direct calls to project open/create boolean APIs.

### Workspace Activation Adapter

Owned by shell/workspace boundary.

Responsibilities:

- create or reuse a workspace window.
- activate `/we` only after project services have committed the project context.
- open the project's session before navigation; `WorkspaceViewModel` reads the
  project only from that session, through its window's scope.
- let the workspace create its window scope under the session's and apply its
  initial dock route.
- keep Project Explorer open on activation failure.
- close a partially created workspace window if activation cannot produce a
  usable workspace shell.

### Workspace Restoration Adapter

Owned by workspace shell and document services.

Responsibilities:

- restore dock layout, content explorer state, document tabs, and last selected
  document where possible.
- report partial restore failures as diagnostics.
- never silently discard stored restore data when it fails to apply.

## 9. UI Surfaces

### Project Explorer

Project Explorer remains a real app surface, not a transient splash screen.

Required V0.1 states:

- empty or loading recent project list.
- recent project available.
- recent project missing/invalid.
- create project validation error.
- create/open in progress.
- create/open failed with visible reason.
- create/open succeeded and workspace transition in progress.

The failed state must keep the user on the Project Explorer and allow retry.

### Workspace Activation Failure

If activation fails before workspace navigation, the failure appears in Project
Browser near the attempted operation and in the output/log panel if available.

If activation fails after workspace window creation but before workspace is
usable, the partially created workspace window is closed. The result is
presented in Project Explorer. ED-M01 does not introduce a workspace failure
pane for this path.

### Partial Restoration Notice

Partial restore failures are non-blocking notifications. They should be visible
without modal interruption unless the user needs to choose between destructive
recovery paths.

Examples:

- last opened scene no longer exists.
- saved dock layout references a removed pane.
- content explorer folder selection points to a missing folder.

## 10. Persistence And Round Trip

Persistent state, all of it in the editor's database:

| State                                                                                  | Kept for                                                                                |
| -------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------- |
| Recent projects, how often each was opened, and the order of the list                  | The user                                                                                |
| Project Explorer settings, such as the last save location                              | The user                                                                                |
| The arrangement of the panels                                                          | The project and the kind of document ([layouts](editor-shell.md#54-layout-and-routing)) |
| The open documents, the order of their tabs, the active one, and which window has them | The project                                                                             |
| The position of the workspace window                                                   | The project                                                                             |
| The position of the Start window and of each kind of tool window                       | The user                                                                                |
| Content Explorer: the folder, and the folders that are open in its tree                | The project                                                                             |
| Content Explorer: view, order, tile size, details pane and widths                      | The user                                                                                |
| Scene Explorer: hidden and locked nodes, categories, open nodes, the selection         | The scene, in its project                                                               |
| Viewports and their cameras                                                            | The scene, in its project                                                               |
| Which sections are open in Properties, in the Material Editor and in the Model Editor  | The user, for each section                                                              |
| Output, Cooking, Problems and the engine variables: what they show, and their widths   | The user                                                                                |
| Tools, Play and preview settings, the lines of the command palette                     | As their designs say                                                                    |

The selection in the Scene Explorer is kept because it is exactly what the
author was working on. Every other selection, searches, scroll positions, the
clipboard and undo end with the session. A search that somebody forgot would
hide things at the next start.

A project opens the documents that were open. When none was, or the editor opens
it for the first time, it opens the project's default scene.

One mechanism keeps all of it, `KeptState` of `Oxygen.Editor.Data`: it reads a
record once, refuses one of another version or another project, writes after the
last of several changes, and writes what is left before the window, the session
or the editor closes. Its owner says what the record is, and how a failure is
told.

Round-trip rules:

1. Recent project entries are updated only after a project is successfully
   loaded or created.
2. Missing recent projects are shown as invalid/stale until the user retries,
   browses to a new location, or removes the entry explicitly.
3. Workspace restore data is versioned or guarded so stale layouts do not crash
   workspace activation.
4. Partial restoration does not overwrite the previous restore record until the
   workspace reaches a stable state.

## 11. Live Sync / Cook / Runtime Behavior

Project workspace shell does not cook assets and does not call native interop.

Runtime involvement in ED-M01 is limited to readiness policy:

- native runtime directory discovery remains process-bootstrap infrastructure.
- engine startup is not part of Project Explorer launch.
- runtime startup is triggered by `runtime-integration.md` through the managed
  runtime readiness service when the workspace first needs runtime behavior,
  such as surface/view creation or cooked-root mount. The workspace activation
  adapter may request that readiness step after project context exists; it does
  not call native interop or start the engine directly.
- runtime mount behavior belongs to `runtime-integration.md` and
  `content-pipeline.md`; shell only requests the workspace activation sequence
  that will later trigger those services.

ED-M01 should remove any hard dependency that makes Project Explorer launch fail
because the embedded engine cannot start. Runtime failures remain visible, but
they belong to workspace/runtime workflows, not no-project startup.

## 12. Operation Results And Diagnostics

Project activation emits one top-level operation result with child diagnostics
for each stage:

1. request validation.
2. project create/load.
3. recent usage update.
4. workspace navigation.
5. workspace restoration.

Required failure domains:

- `ProjectExplorer`.
- `ProjectValidation`.
- `ProjectPersistence`.
- `ProjectTemplate`.
- `ProjectUsage`.
- `ProjectContentRoots`.
- `WorkspaceActivation`.
- `WorkspaceRestoration`.

The top-level result must answer:

- Did the project become active?
- Did the workspace open?
- Was restoration complete, partial, or skipped?
- What can the user do next?

V0.1 primary actions for activation results:

- `Retry`: repeat the same request.
- `RemoveRecentProject`: remove an invalid or missing recent-project entry.
- `Browse`: choose a different project folder.
- `OpenDetails`: show diagnostics/log details.

## 13. Dependency Rules

Allowed dependency direction:

```mermaid
flowchart LR
    Editor[Oxygen.Editor]
    Comp[Oxygen.Editor.Composition<br/>activation coordinator, session host]
    PE[Oxygen.Editor.ProjectExplorer<br/>activation contract]
    Projects[Oxygen.Editor.Projects<br/>session contracts]
    Data[Oxygen.Editor.Data]
    Shell[Oxygen.Editor.Shell]
    Docs[Oxygen.Editor.Documents]
    Preview[Oxygen.Editor.LivePreview]
    Diag[Oxygen.Managed.Core<br/>diagnostics]

    Editor --> Comp
    Comp --> PE
    Comp --> Projects
    Comp --> Shell
    Comp --> Docs
    Comp --> Preview
    Comp --> Diag
    PE --> Projects
    PE --> Data
    PE --> Diag
    Projects --> Data
```

`Oxygen.Editor.ProjectExplorer` declares `IProjectActivationCoordinator` and its
request and result types; the composition root implements it.

Forbidden:

- `Oxygen.Editor.ProjectExplorer` references foundation modules only
  (`Projects`, `Data`, `Managed.Core`): never the Shell, a feature, the
  composition root, `Runtime` or native interop.
- `Oxygen.Editor.Projects` must not depend on Project Explorer UI, the Shell,
  features, Runtime UI/lifecycle, or native interop.
- Feature view models must not call native interop directly.
- Workspace activation must not rely on mutable global project state before
  project services have completed the project activation context.

## 14. Validation Gates

ED-M01 is complete when:

- normal launch opens Project Explorer first.
- recent project list loads without blocking the UI.
- missing/invalid recent project produces visible state.
- valid recent project opens the workspace.
- valid project selected from Open opens the workspace.
- valid project created from template opens the workspace.
- failed create/open stays in Project Explorer and shows a reason.
- Project Explorer launch does not initialize or start the embedded engine.
- Project Explorer launch path does not inject, reference, or transitively
  depend on `IEngineService`.
- workspace route and window placement restoration run after project activation.
- partial restoration failure is visible and non-fatal.
- no Project Explorer project reference depends on the Shell or a feature.
- project activation emits operation results with log correlation.
- cancellation before workspace navigation leaves the open session unchanged.
- half-created workspace failure closes the workspace window and reports the
  result in Project Explorer.

Straightforward tests should cover project activation coordinator behavior,
stage ordering, recent-update guarding, create-then-activate behavior, project
result mapping, invalid project classification, restoration result
classification, cancellation, and half-created workspace cleanup. UI automation
should be added where the existing WinUI test infrastructure makes startup-route
validation practical.

## 15. Closed V0.1 Decisions

Workspace layout uses the existing versioned/guarded persistence service;
invalid restoration is best effort with visible diagnostics. V0.1 has one
project session per editor process. To change projects, close the current
workspace through the normal Save/Discard/Cancel guards, return to Project
Explorer, then activate the new project. In-place hot project switching and
simultaneous independent project runtimes are excluded. Closing/cancelling
cannot leak a prior project's async results into the next activation: the
session's lifetime is cancelled before its services are disposed. Native
mismatch must not prevent Project Browser visibility or safe source
authoring/save.
