# Oxygen Editor Architecture

Status: `active architecture baseline`

Related:

- [README.md](./design/README.md)
- [PRD.md](./PRD.md)
- [DESIGN.md](./design/DESIGN.md)
- [PLAN.md](./plan/PLAN.md)
- [PROJECT_LAYOUT.md](./PROJECT_LAYOUT.md)
- [IMPLEMENTATION_STATUS.md](./plan/IMPLEMENTATION_STATUS.md)
- [Editor rules](AGENTS.md)
- [README.md](./design/README.md)

Reference:

- [projects/Oxygen.Engine/design/vortex/ARCHITECTURE.md](../Oxygen.Engine/design/vortex/ARCHITECTURE.md)

## Mandatory Editor Rule

Oxygen Editor V0.1 is the first production-quality vertical slice of the editor.
It is not a sample shell, a debug UI, or a temporary proof.

Every architecture, LLD, and implementation decision for V0.1 must preserve
these rules:

1. The editor owns authoring workflows and authoring state.
2. The engine owns runtime execution, rendering, asset loading, simulation, and
   GPU diagnostics.
3. Cooked products are derived runtime data. They are not edited as source
   authoring data.
4. The embedded live engine is a runtime projection of editor-authored data, not
   the source of truth.
5. Required V0.1 capabilities close end-to-end according to PRD section 8:
   authoring, commands, persistence, live projection, cooked runtime behavior,
   and operation results. A missing required engine API is unfinished work.
6. Runtime integration must use the managed runtime boundary. Manual file repair
   workflows and editor-owned copies of engine runtime systems are outside the
   target architecture.

## Table of Contents

- [1. Purpose and Scope](#1-purpose-and-scope)
- [2. System Context](#2-system-context)
- [3. Architecture Drivers](#3-architecture-drivers)
- [4. Architectural Principles](#4-architectural-principles)
- [5. Architectural Model](#5-architectural-model)
- [6. Module Ownership](#6-module-ownership)
- [7. Ownership Boundary Constraints](#7-ownership-boundary-constraints)
- [8. Workflow Architecture](#8-workflow-architecture)
- [9. Data and Persistence Architecture](#9-data-and-persistence-architecture)
- [10. Subsystem Contracts](#10-subsystem-contracts)
- [11. Runtime, Viewport, and Frame-Phase Architecture](#11-runtime-viewport-and-frame-phase-architecture)
- [12. Content Pipeline Architecture](#12-content-pipeline-architecture)
- [13. Diagnostics and Operation Results](#13-diagnostics-and-operation-results)
- [14. Dependency Architecture](#14-dependency-architecture)
- [15. Requirements Traceability](#15-requirements-traceability)
- [16. Extension Model](#16-extension-model)
- [17. Architectural Governance](#17-architectural-governance)
- [18. V0.1 Guarantees](#18-v01-revision-publication-and-compatibility-guarantees)

## 1. Purpose and Scope

This document is the architecture contract for Oxygen Editor V0.1. It translates
[PRD.md](./PRD.md) into stable ownership boundaries, dependency direction,
runtime integration contracts, data ownership, and workflow architecture.

[PROJECT_LAYOUT.md](./PROJECT_LAYOUT.md) is the repository placement authority
for editor source projects, folders, and MSBuild shape. It does not define the
filesystem layout of user-created Oxygen game projects.

This document is the architecture authority for ownership, boundaries, runtime
contracts, game-project management contracts, and architectural decisions. When
this document names repository modules, it must remain consistent with
`PROJECT_LAYOUT.md`.

This document defines:

- where Oxygen Editor sits inside the DroidNet/Oxygen codebase
- which modules own shell, project, workspace, scene, content, material,
  physics, runtime, viewport, interop, and diagnostics concerns
- how authoring data, generated descriptors, cooked output, and live engine
  state relate
- how created Oxygen game projects are managed, classified, and consumed by
  editor services
- which workflows must remain explicit: project open, scene mutation,
  save/reopen, live sync, descriptor generation, cook, mount, preview, and
  standalone load
- which ownership boundaries are mandatory for editor services and game project
  workflows

This document does not define:

- implementation sequencing
- task-level planning
- detailed UI layout
- concrete API signatures unless they are architecturally decisive
- low-level renderer, cooker, or storage internals

If an LLD or implementation conflicts with this architecture, the proposal must
be revised or this document must be updated explicitly first.

## 2. System Context

Oxygen Editor is a WinUI 3/.NET authoring application for Oxygen projects. It
uses DroidNet shell, routing, docking, hosting, settings, and persistence
infrastructure. It integrates with Oxygen Engine through a managed runtime
boundary, a C++/CLI interop boundary, the engine editor interface, and native
editor runtime modules.

At V0.1, the editor exists at the intersection of:

- WinUI shell and Project Explorer
- project and workspace services
- document and docking systems
- managed scene authoring domain
- property inspectors and viewport tools
- content explorer and asset identity
- descriptor/manifest generation and cooking
- embedded Oxygen Engine runtime
- Vortex-rendered editor viewports
- loose cooked root mounting
- standalone runtime validation

### 2.1 Context Diagram

```mermaid
flowchart TB
    User[User]
    subgraph Editor[Oxygen Editor process]
        Shell[Shell and bootstrap]
        PB[Project Explorer]
        WS[Workspace and documents]
        UI[Editor UI surfaces]
        World[Authoring domains]
        Commands[Commands, dirty state, undo]
        CB[Content Explorer]
        Pipeline[Content Pipeline]
        Runtime[Managed runtime boundary]
        Interop[C++/CLI interop boundary]
        Results[Operation results and diagnostics]
        Cooked[Cooked output]
    end
    subgraph Engine[Oxygen Engine]
        EngineInterface[Editor interface]
        Vortex[Vortex renderer]
        Content[Runtime content system]
    end
    Standalone[Standalone runtime consumer]

    User --> Shell
    Shell --> PB
    PB --> WS
    Shell --> WS
    WS --> UI
    UI --> Commands
    Commands --> World
    Commands --> Pipeline
    CB --> Pipeline
    Pipeline --> Cooked
    WS --> Runtime
    Runtime --> Interop
    Interop --> EngineInterface
    EngineInterface --> Vortex
    EngineInterface --> Content
    Cooked --> Runtime
    Cooked --> Standalone
    Commands --> Results
    Pipeline --> Results
    Runtime --> Results
```

Standalone runtime is outside the editor. It consumes cooked products and proves
that the editor produced real Oxygen runtime data. Play starts the SDK player as
a separate process on the project's cooked output and reads its event stream; it
never runs scripts inside the editor process
([script authoring](design/asset-editors/script-authoring.md#8-play)).

### 2.2 Editor and Oxygen Engine

Ownership:

- the editor owns project/workspace/document state, authoring data, editor UI,
  commands, validation presentation, and user-triggered operation results
- the engine owns frame execution, scene runtime state, asset loading, Vortex
  rendering, surfaces, GPU resources, and runtime diagnostics

Contract:

- editor code communicates with native engine capabilities through managed
  runtime and interop boundaries
- engine state is synchronized from authoring state
- engine failures may surface through logs, but user-triggered workflows must
  also produce visible operation results
- editor runtime integration must not mutate authoring data as a side effect of
  rendering

### 2.3 Editor and Vortex

Ownership:

- Vortex owns renderer architecture, scene textures, view rendering, and
  composition work
- the editor owns viewport intent, editor camera tools, layout, surface leases,
  and editor-only overlay intent

Contract:

- embedded preview renders authored scene content through Vortex
- editor overlays, gizmos, selection outlines, node icons, and diagnostics may
  differ from standalone runtime
- authored scene content, material values, camera, directional light,
  atmosphere, exposure, and tone mapping must match cooked standalone runtime
  within documented tolerance

### 2.4 Editor and Cooker/Content

Ownership:

- the editor owns source authoring workflow, asset identity selection, generated
  descriptors/manifests, project cook scope, and user-facing cook results
- the content pipeline owns editor import/cook/pak/inspect orchestration
- the cooker owns import/cook execution and cooked product generation
- the engine content system owns runtime loading and loose cooked root
  interpretation

Contract:

- procedural descriptors and scoped source import are first-class editor content
  concepts
- descriptor/manifest generation is explicit and diagnosable
- cooking includes the current scene and referenced V0.1 assets
- cooked roots are mounted only after output exists and indexes validate

## 3. Architecture Drivers

### 3.1 End-To-End V0.1 Authoring

The primary driver is the workflow in `GOAL-001`: author a supported scene,
preview it live, cook it, and load the cooked scene in standalone runtime
without manual file repair.

The architecture must therefore connect UI, commands, authoring data,
persistence, descriptor generation, cooking, runtime mounting, live preview, and
standalone validation. A feature that exists only in UI or only in engine
runtime is not complete editor architecture.

### 3.2 Authoring Source Of Truth

The editor must avoid letting runtime state, cooked state, or ad hoc UI state
become the source of truth. Authoring data must be durable, inspectable,
round-trippable, and able to regenerate runtime inputs.

This drives the separation between:

- authoring scene data
- source assets and generated descriptors
- cooked outputs
- live engine projection

### 3.3 Command-Based Mutability

`REQ-006` requires new V0.1 scene-authoring work to use command-based mutation
paths that update dirty state. This affects inspectors, scene hierarchy
operations, viewport tools, live sync, persistence, and undo/redo.

### 3.4 Live/Cooked Runtime Parity

The embedded preview is valuable only if it represents authored content the same
way standalone runtime does. Editor-only overlays may differ, but authored scene
content must be shared by both live and cooked paths.

This drives:

- component sync adapters
- material and environment sync
- descriptor/manifest generation
- cooked root mount refresh
- standalone load validation

### 3.5 Asset Identity And Content Workflow

The content explorer is not a file explorer skin. V0.1 requires source,
generated/descriptor, and cooked states to be understandable and actionable, and
asset picking must use identity instead of raw cooked path text.

This drives an editor-level asset identity model above filesystem paths and
below UI selection surfaces.

### 3.6 Honest Failure Surfaces

Failures in import, descriptor generation, cook, mount, save, sync, engine
runtime, and launch must become visible operation results. Logs are supporting
evidence, not the primary product surface for user-triggered failures.

## 4. Architectural Principles

### 4.1 Ground Truths

1. The Project Explorer is the startup experience when the editor launches.
2. `Oxygen.Editor.World` owns scene authoring data for V0.1.
3. Sibling authoring domains may exist for material, physics, and future editors
   when their dependency sets require separate ownership.
4. The embedded engine is a projection target, not an editor datastore.
5. Cooked data is derived and read-only from the authoring perspective.
6. Descriptor and manifest generation is a content-pipeline concern, not an
   inspector concern.
7. Viewports have two lifecycles: UI surfaces and engine views.
8. Surface identity and view identity are separate and must remain separate.
9. Editor camera/navigation tools are editor concerns even when native engine
   capabilities implement the final movement.
10. Namespace names and existing references do not define ownership; ownership
    follows the module responsibilities in this architecture.

### 4.2 Axioms

1. Authoring data flows downward to runtime integration; runtime integration
   must not flow upward into authoring policy.
2. UI surfaces issue commands or requests; they do not own domain mutations.
3. Commands own authoring mutation, dirty state, undo/redo participation, and
   live-sync intent.
4. Live sync is performed by component/domain adapters and runtime services, not
   by arbitrary view models calling native APIs directly.
5. `Oxygen.Editor.Runtime` is the intended managed boundary for engine
   lifecycle, surfaces, views, mounted cooked roots, input translation, and
   native runtime settings.
6. `Oxygen.Editor.Interop` is a native capability bridge. It must not own
   authoring defaults, project policy, UI behavior, or content workflow policy.
7. Asset references are editor/domain identities first and filesystem/cooked
   paths second.
8. Descriptor generation, cooking, index validation, mounting, and standalone
   load are distinct architectural phases.
9. Diagnostics must identify the failure domain: authoring data, missing
   content, descriptor generation, import tool, cook output, mount state, live
   sync, or engine runtime.
10. Concrete implementations must preserve the ownership boundaries in this
    architecture rather than moving policy into whichever module currently has
    convenient access.

## 5. Architectural Model

[PROJECT_LAYOUT.md](./PROJECT_LAYOUT.md) owns repository source placement and
MSBuild folder rules. Oxygen game projects are user-created authoring workspaces
with their own manifest, authored content roots, project-local configuration,
and derived output roots. They are not editor repository projects and must not
be described by repository placement rules.

The architectural layers are:

```mermaid
flowchart TB
    Shell[Shell and project explorer]
    Workspace[Workspace, documents, docking, routes]
    FeatureUI[Feature editor UI<br/>hierarchy, inspectors, viewports, content explorer]
    AppServices[Application services<br/>commands, documents, asset catalog, settings, operation results]
    Domains[Authoring domains<br/>scene, material, physics, project, asset identity]
    Pipeline[Pipeline services<br/>persistence, descriptors, import, cook, mount refresh]
    Runtime[Runtime integration<br/>engine lifecycle, surfaces, views, scene sync, input]
    Interop[Interop and native editor runtime]
    Engine[Oxygen Engine]

    Shell --> Workspace
    Workspace --> FeatureUI
    FeatureUI --> AppServices
    AppServices --> Domains
    AppServices --> Pipeline
    AppServices --> Runtime
    Pipeline --> Runtime
    Runtime --> Interop
    Interop --> Engine
```

The concrete dependency graph in section 14 is authoritative. Application
services orchestrate domain, pipeline, and runtime collaborators; domain models
do not depend on pipeline or UI implementations. Lower layers must not depend on
workspace, inspector, content-explorer, or shell implementation details.

## 6. Module Ownership

This table is the canonical ownership map for this architecture document.
Repository placement details and MSBuild rules remain owned by
`PROJECT_LAYOUT.md`. Game-project management contracts remain owned by this
architecture document; low-level schema fields, concrete folder names, and
template payload mechanics belong in LLDs that implement this contract.

| Module                          | Architectural Role                      | Owns                                                                                                                                                   | Must Not Own                                                                                                |
| ------------------------------- | --------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------- |
| `Oxygen.Editor`                 | application host                        | process entry, bootstrap, settings initialization, the WinUI application, process-local native runtime discovery                                       | service registrations, scene policy, asset workflow policy, cook policy, engine operations beyond bootstrap |
| `Oxygen.Editor.Composition`     | composition root                        | the composition of the subsystems' registration modules, top-level routes, windows, the scene workspace window and its scope                           | scene policy, asset workflow policy, cook policy, engine operations                                         |
| `Oxygen.Editor.UI`              | Oxygen-specific reusable editor UI kit  | reusable editor controls, fields, overlays, styles, UI helper VMs                                                                                      | feature policy, domain models, project/cook/runtime behavior                                                |
| `Oxygen.Editor.Shell`           | application frame                       | document service, document areas and tabs, close prompts, histories, command routing, placement, contributions, docking workspace, desktop integration | scene, asset or pipeline policy                                                                             |
| `Oxygen.Editor.Routing`         | editor-specific route glue              | route helpers and editor route integration contracts                                                                                                   | feature state or workflow policy                                                                            |
| `Oxygen.Editor.ProjectExplorer` | no-project/startup UX                   | recent projects, templates, create/open flow, invalid project states, transition to workspace                                                          | project persistence rules, scene editing, content browsing inside workspace                                 |
| `Oxygen.Editor.Documents`       | generic document abstractions           | shared document contracts, document identity, document lifecycle primitives                                                                            | world-specific document behavior                                                                            |
| `Oxygen.Editor.Schemas`         | shared property mechanics               | schema/overlay catalog, typed edits, mixed values, snapshots, reusable apply/session mechanics                                                         | feature policy, WinUI, runtime lifecycle, native calls, cooked binary offsets                               |
| `Oxygen.Managed.Core`           | shared non-UI contracts                 | operation-result and diagnostic primitives                                                                                                             | workflow orchestration, runtime execution, UI                                                               |
| `Oxygen.Editor.World`           | scene authoring domain                  | scenes, nodes, components, scene serialization, scene-owned settings, authoring references                                                             | WinUI, routing, docking, runtime handles, native interop, cook execution                                    |
| `Oxygen.Editor.Scenes`          | scene authoring domain services         | the scene document kind, scene authoring and its edits, selection, node lock and visibility                                                            | WinUI views, engine calls, histories                                                                        |
| `Oxygen.Editor.LivePreview`     | engine preview of authoring state       | scene engine sync, content demand, mount changes, runtime session start, Play, runtime problems                                                        | authoring state                                                                                             |
| `Oxygen.Editor.MaterialEditor`  | material editor feature                 | material documents, material inspector/tools, material preview UI, material validation presentation                                                    | reusable asset/cook primitives, native engine calls, project policy                                         |
| `Oxygen.Editor.SceneEditor`     | scene document editor                   | viewports, cameras, transform tools, Play bar, preview, viewport and transform tool settings                                                           | engine sync, Play sessions, native calls                                                                    |
| `Oxygen.Editor.SceneInspector`  | scene properties panel                  | properties of the selected nodes, the scene's environment and script slots over the scene authoring                                                    | scene edit rules, shared property controls, engine calls                                                    |
| `Oxygen.Editor.SceneExplorer`   | scene hierarchy panel                   | node and explorer folder tree of the active scene over the scene authoring and the shared selection                                                    | scene edit rules, selection ownership                                                                       |
| `Oxygen.Editor.CookedInspector` | inspector panel                         | cooked package inspection panel over the content pipeline's inspection                                                                                 | inspection logic                                                                                            |
| `Oxygen.Editor.Cooking`         | passive panel                           | cook run list over the cook run service, with the recovery navigation of its issues and outputs                                                        | cook orchestration                                                                                          |
| `Oxygen.Editor.Output`          | passive panel                           | log view over the editor's output buffer, the player's output in it                                                                                    | log production                                                                                              |
| `Oxygen.Editor.Problems`        | passive panel                           | problem list over every asset problem source and the running scene's problems                                                                          | problem production                                                                                          |
| `Oxygen.Editor.Physics`         | planned shared physics authoring domain | physics authoring data used by physics scenes and scene-attached physics components                                                                    | WinUI, editor documents, runtime handles, native interop                                                    |
| `Oxygen.Editor.PhysicsEditor`   | planned physics scene sidecar editor    | physics scene documents/tools, physics validation presentation                                                                                         | shared physics domain ownership, reusable cook primitives, native engine calls, project policy              |
| `Oxygen.Editor.ContentExplorer` | asset browsing and picking UX           | project asset navigation, catalog UI, source/descriptor/cooked views, asset picker UI, content diagnostics presentation                                | scene component mutation policy, project template management, engine mounting                               |
| `Oxygen.Editor.ContentPipeline` | editor asset tooling orchestration      | import, cook, pak, inspect, asset jobs, descriptor/manifest workflow, pipeline diagnostics, native cooker/content tool adapters                        | panels, feature-specific authoring policy, low-level cooked binary structures                               |
| `Oxygen.Editor.Projects`        | project metadata and project services   | project metadata, project settings, content root policy, project-level cook scope/policy                                                               | WinUI panels, scene inspector UI, native interop, cook execution internals                                  |
| `Oxygen.Editor.Runtime`         | managed engine runtime boundary         | engine lifecycle, effective runtime settings, surface leases, view service, cooked-root mount service, runtime diagnostics                             | authoring defaults, project policy, UI workflow, scene serialization                                        |
| `Oxygen.Editor.Interop`         | C++/CLI/native bridge                   | managed/native translation, bridge to stable Oxygen Engine APIs, native editor runtime adapter                                                         | authoring policy, UI behavior, project layout policy, cook policy, fallback behavior                        |
| `Oxygen.Editor.Data`            | durable editor state/settings substrate | persistent state database, settings infrastructure, settings descriptors/generators                                                                    | feature-specific settings meaning or UI                                                                     |
| `Oxygen.Managed.Assets`         | shared asset/cook data library          | asset identities, references, catalogs, import/cook primitives, loose cooked index utilities                                                           | editor UI, project workflow policy, live engine mounting                                                    |
| `DroidNet.Storage`              | storage abstraction                     | storage providers and filesystem access                                                                                                                | asset semantics, editor settings, project policy                                                            |

## 7. Ownership Boundary Constraints

These constraints are target architecture. They define where policy is allowed
to live and how editor services interact with game project files.

| Boundary                           | Rule                                                                                                                                                                                        |
| ---------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| UI to domain                       | UI view models issue commands or service requests. They do not mutate domain models directly when a command path exists.                                                                    |
| Feature UI to reusable UI          | Reusable controls and editor field components belong in `Oxygen.Editor.UI`; feature modules own only feature-specific composition and policy.                                               |
| Feature UI to native runtime       | Feature view models do not call native interop directly. Runtime work crosses `Oxygen.Editor.Runtime` or a documented managed runtime service.                                              |
| `Projects` to content pipeline     | `Projects` owns project identity, manifest validation, content-root policy, and cook-scope facts. It does not execute import, cook, pak, mount, or content-pipeline jobs.                   |
| `ContentPipeline` to projects      | `ContentPipeline` reads project facts through project-service contracts when it needs cook scope, authored roots, or project identity. It does not own project creation or manifest policy. |
| `Scenes` to project layout         | `Scenes` opens and saves scene documents through project and document services. It does not decide global project layout or write cooked output directly.                                   |
| `ContentExplorer` to scene editing | Content Explorer can return asset identity and diagnostics. It does not mutate scene components or surfaces directly.                                                                       |
| Native interop to authoring policy | Native code exposes capabilities. Managed editor modules own authoring defaults, game project policy, UI behavior, and workflow decisions.                                                  |

## 8. Workflow Architecture

### 8.1 Startup and Project Open

```mermaid
flowchart LR
    Start[Process start]
    Xaml[XAML requirements]
    Native[Process-local native runtime discovery]
    Root[Editor scope and settings]
    Browser[Project Explorer]
    Open[Open or create project]
    Session[Project session scope]
    Workspace[Workspace route]
    Window[Workspace window scope]
    Restore[Restore layout and documents]
    Mount[Start preview, mount cooked roots]

    Start --> Xaml --> Native --> Root --> Browser --> Open --> Session --> Workspace --> Window --> Restore --> Mount
```

Services live in a chain of scopes
([scope-topology.md](design/application/scope-topology.md)): the editor scope
for the process, one project session scope while a project is open, and a scope
per window under the session. Opening a project stages it, closes the open
session's documents (a cancelled close keeps that session), closes the previous
session, opens the new one and navigates the workspace window into it; the
window then creates its scope under the session's. A failed workspace navigation
closes the session it opened.

Architectural requirements:

- Project Explorer remains the startup route.
- Workspace restoration happens after a project is open.
- Partial restoration failures must be visible.
- Workspace activation is the first normal engine startup trigger. Process
  discovery/compatibility checks do not start the engine or prevent Project
  Browser visibility. Native work is disabled visibly until the matched build is
  available; safe authoring/save is independent of native availability.

### 8.2 Scene Load

```mermaid
flowchart LR
    Request[Scene document request]
    Resolve[Resolve scene source]
    Hydrate[Hydrate authoring scene]
    OpenDoc[Open document]
    Bind[Bind hierarchy, inspector, viewport context]
    Diagnostics[Initialize diagnostics]
    Sync[Create or replace live engine scene when available]

    Request --> Resolve --> Hydrate --> OpenDoc --> Bind --> Diagnostics --> Sync
```

The authoring scene is valid even when the embedded engine is not running.
Engine unavailability is a runtime state, not a reason to corrupt or skip
authoring data.

### 8.3 Scene Mutation

```mermaid
flowchart LR
    Intent[UI intent]
    Command[Command or command-equivalent service]
    Mutate[Authoring model mutation]
    Dirty[Dirty state]
    Undo[Undo/redo record]
    Diag[Diagnostics invalidation]
    Sync[Live-sync request]
    Result[Operation result on failure]

    Intent --> Command --> Mutate --> Dirty --> Undo --> Diag --> Sync --> Result
```

The command path is the architectural center for V0.1 mutation. Scene explorer
operations, inspector edits, material assignment, viewport tools, and add/remove
component actions must converge on commands or command-equivalent services.

### 8.4 Save, Descriptor Generation, Cook, Mount

```mermaid
flowchart LR
    Scene[Authoring scene]
    Save[Save authoring data]
    Desc[Generate or update descriptors]
    Manifest[Generate cook manifest]
    Cook[Invoke cook/import capability]
    Validate[Validate cooked output]
    Catalog[Refresh content catalog]
    Mount[Request runtime mount refresh]
    Result[Publish operation result]

    Scene --> Save --> Desc --> Manifest --> Cook --> Validate --> Catalog --> Mount --> Result
```

Save, descriptor generation, cook, and mount are separate phases. They may be
invoked together by a user workflow, but architecture and diagnostics must not
collapse them into one opaque side effect.

### 8.5 Live Preview

```mermaid
flowchart LR
    Viewport[Viewport UI]
    Surface[Surface lease]
    Register[Native surface registration]
    View[Engine view request]
    Render[Vortex renders authored scene]
    Compose[Compose view output to surface]
    Present[Present surface]

    Viewport --> Surface --> Register --> View --> Render --> Compose --> Present
```

Surface registration and view creation are related but independent lifecycles. A
surface is a presentation target leased by UI. A view is render intent realized
by the engine and targeting a surface.

### 8.6 Standalone Runtime Validation

```mermaid
flowchart LR
    Cooked[Cooked output]
    Runtime[Standalone runtime]
    Load[Load cooked scene/assets]
    Instantiate[Instantiate runtime scene]
    Compare[Compare expected V0.1 content]

    Cooked --> Runtime --> Load --> Instantiate --> Compare
```

Standalone qualification compares independently observed native and embedded
state/images with expectations from verified saved input. Its protocols,
fixtures, capture instrumentation, process coordination and comparisons reside
in opt-in development targets. Normal Debug/Release editor, RenderScene and SDK
packages contain no qualification workflow. Production data/loading/rendering
fixes stay in their owning modules; the private harness uses the same
algorithms. The
[ED-M08 plan](plan/ED-M08-runtime-parity-and-standalone-validation.md) maps the
canonical authoring, runtime and qualification contracts to implementation.

## 9. Data and Persistence Architecture

### 9.1 Game Project Filesystem Contract

An Oxygen game project is a user-authored workspace, not an editor source
project. Its filesystem layout is part of the editor architecture because every
major service reads or writes project files through this contract.

Architectural project classes:

- project manifest: stable project identity, display metadata, project category,
  declared authoring mounts, and local folder mounts
- authored content roots: project-owned or explicitly mounted folders where
  user-authored assets and editor-authored descriptors live
- project configuration: project-scoped settings that are not authored runtime
  assets
- source media: raw files imported into authored assets, kept distinct from
  cooked runtime output
- derived output: imported intermediates, build intermediates, cooked runtime
  products, cooked indexes, editor caches, and other reproducible artifacts

Architectural layout rules:

1. User-authored game assets live under authored content roots. The default
   authored content root is the project-local Content root.
2. Scenes are authored content. They must be addressed through asset identity
   under an authored content root, not through a separate top-level scene
   location.
3. Materials, geometry descriptors, texture descriptors, scripts, prefabs,
   animation descriptors, and other user-authored runtime assets follow the same
   authored-content-root rule.
4. Raw source media can be stored inside the authored content root when it is
   part of the project, but it remains source media until an import or
   descriptor workflow promotes it into an authored asset.
5. Project configuration is not authored content. It is project-local editor or
   game configuration and must not be returned by asset pickers as runtime
   assets.
6. Derived output is never an authoring source. Editor services may browse,
   validate, mount, copy paths from, or diagnose derived output, but user
   authoring commands must not write source changes into derived roots.
7. Extra project-relative authoring mounts extend the authored content space.
   They are first-class asset roots and use the same identity rules as the
   default Content root.
8. Absolute local folder mounts are explicit user-selected authoring roots. They
   are useful for shared studio libraries and external working folders, but they
   are not silently chosen as default creation targets.
9. Mount names are part of asset identity. They must be stable, unique within
   the active project, and independent of local absolute paths.
10. Asset identity is rooted in the declared authoring mount, not in cooked
    filesystem paths.

Project creation contract:

- creating a project from a predefined template creates a complete, valid
  project workspace
- every created project receives a new project identity
- created projects include a valid manifest, the required authored content root,
  project configuration location, starter content declared by the template, and
  enough metadata for the Project Explorer to show the project
- templates define startup intent, such as the starter scene or empty workspace
  state, without requiring the shell to inspect arbitrary files
- project creation validates the created project before workspace activation

Editor-service contract:

| Service                         | May Read                                                                                           | May Write                                                                          | Must Not Do                                                                       |
| ------------------------------- | -------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------- | --------------------------------------------------------------------------------- |
| `Oxygen.Editor.Projects`        | manifest, declared mounts, project metadata, project configuration, project cook scope             | manifest and project-level configuration through project services                  | import, cook, mount runtime roots, mutate scene/material assets directly          |
| `Oxygen.Editor.ProjectExplorer` | template metadata, project manifest summary, recent project state, validation result               | new project payload through project creation services, recent project state        | define asset layout policy, edit authored assets                                  |
| `Oxygen.Editor.ContentExplorer` | authored roots, local mounts, source media, descriptors, cooked indexes, derived-state diagnostics | user-requested asset files through feature commands or delegated creation services | treat cooked paths as authored identity, invoke cook/mount as browse side effects |
| `Oxygen.Editor.Scenes`          | scene documents and asset references through document/project services                             | scene documents through edit/document save paths                                   | choose project layout policy, write cooked output directly                        |
| `Oxygen.Editor.MaterialEditor`  | material descriptors and material asset identity through document/content services                 | material descriptors through material document save paths                          | write scene assignments directly, write cooked output directly                    |
| `Oxygen.Editor.ContentPipeline` | authored content roots, source media, descriptors, project cook scope                              | generated descriptors, import intermediates, cooked output, cooked indexes         | own UI browsing policy or project-template policy                                 |
| `Oxygen.Editor.Runtime`         | cooked-root mount requests and runtime settings                                                    | runtime state only                                                                 | read authored files as runtime assets, mutate project files                       |

The low-level design for project layout and templates must choose concrete
folder names, manifest field shapes, template descriptor fields, and validation
rules that satisfy this architectural contract. It must not redefine ownership
or allow a second asset-identity model.

### 9.2 Authoring Scene Data

The authoring scene owns:

- scene identity and name
- node hierarchy
- node names and stable IDs
- Transform
- Geometry
- PerspectiveCamera
- DirectionalLight
- Environment
- Material assignment/override
- asset references and override slots required for V0.1

The authoring scene must save and reopen without manual repair.

### 9.3 Component Data

A component is architecturally complete only when the full chain closes:

```text
domain
  -> persistence
  -> command mutation
  -> editor UI
  -> live projection per the PRD capability matrix
  -> cook/runtime behavior where applicable
  -> operation results/diagnostics
```

The owning LLD enumerates the precise phases and verification method.

Transform, Geometry, PerspectiveCamera, DirectionalLight, Environment, and
Material assignment/override are the V0.1 component set.

### 9.4 Material Data

V0.1 material authoring is scalar-material authoring. The architecture must
support:

- material asset creation/open
- scalar property inspection and edit
- content explorer selection with thumbnail or clear visual identity
- assignment to geometry
- save/reopen
- cook
- embedded preview after explicit Save/Cook publication
- standalone runtime load

Texture authoring, material graphs, and complex texture workflows are outside
V0.1.

### 9.5 Descriptor and Manifest Data

Descriptors and manifests are cooker inputs. They may be:

- authored directly when engine schemas fit the editor model
- generated from editor authoring data
- produced as a hybrid of authored and generated data
- used to motivate engine schema augmentation when small schema changes are
  enough

The PRD does not require one universal persistence schema. It requires that
supported V0.1 data round-trips and cooks without manual repair.

### 9.6 Cooked Data

Cooked output includes runtime-loadable assets, descriptors, binary data, and
loose cooked indexes. The editor may:

- display cooked state
- validate cooked indexes
- mount cooked roots
- inspect cooked metadata
- use cooked output for runtime validation

The editor must not edit cooked data as source authoring data.

## 10. Subsystem Contracts

This section describes subsystem behavior and contracts. Ownership remains
defined only in [6. Module Ownership](#6-module-ownership).

### 10.1 Project and Workspace

The project/workspace contract:

- open/create project opens the project's session; every project-bound service
  is created for that session and disposed when it closes
- workspace activation follows successful project selection, and closing the
  session's last workspace window returns to the Project Explorer
- workspace layout and recent documents are restored where possible
- project-level cook scope and content root policy come from project services
- partial restoration and project-policy failures produce visible results

### 10.2 Documents

The document contract:

- documents expose identity, dirty state, save/reopen behavior, and owning
  authoring model
- feature editors attach document-specific UI, commands, and validation
- documents do not own native runtime state
- the Shell's document service opens, places, saves, reloads and closes every
  document kind the same way; features reach their window's documents through
  the document area and never see tabs or windows

### 10.3 Scene Authoring

The scene authoring contract:

- scene graph and component mutations use commands or command-equivalent
  services
- commands update dirty state and undo/redo participation
- diagnostics are invalidated after relevant mutations
- live sync is requested when runtime is available
- unsupported live sync is surfaced as a user-visible result when triggered by
  user workflow

### 10.4 Property Inspectors

The inspector contract:

- inspector fields edit authoring data through commands
- component editors present supported V0.1 component state
- validation is visible near the edited data where practical
- inspectors do not call native interop directly

### 10.5 Material Editor

The material editor contract:

- material documents are first-class editor documents
- scalar material properties can be inspected, edited, saved, reopened, cooked,
  and previewed
- assignment to geometry uses asset identity, not raw cooked path entry
- material preview/runtime operations pass through runtime/content-pipeline
  boundaries

### 10.6 Content Explorer and Asset Identity

The content explorer contract:

- source, descriptor/generated, cooked, mounted, missing, and broken states are
  distinguishable
- asset picking returns asset identity
- selection UI does not own scene mutation
- content diagnostics are presented with enough context to act

### 10.7 Embedded Runtime

The embedded runtime contract:

- runtime availability is explicit
- surface and view lifecycles are distinct
- runtime settings are applied at the runtime boundary
- cooked roots are mounted through runtime services
- native failures are translated into operation results and logs

## 11. Runtime, Viewport, and Frame-Phase Architecture

### 11.1 Native Runtime Bootstrap

The shell performs process-local native runtime discovery before the C++/CLI
bridge is loaded. This is an application bootstrap concern.

It is not:

- a project setting
- a workspace setting
- a per-scene setting
- a reason to copy native engine DLLs into editor output by hand

### 11.2 Surface and View Roles

Surface role:

- presentation target leased by UI
- owns native presentation resources for a viewport panel
- resizes independently of scene data
- is released when the UI lease ends

View role:

- render intent created by the editor/runtime boundary
- targets a surface through composition
- owns editor camera/view state
- receives rendered authored scene output from Vortex

Rules:

1. Surface identity and view identity are separate.
2. A visible viewport requires both a valid surface lease and a realized view.
3. Multi-viewport layouts are multiple surface/view pairs.
4. Each visible viewport must present to the correct surface.
5. View creation and surface registration may complete on different engine frame
   phases; APIs must not imply stronger completion than they guarantee.

### 11.3 Threading and Frame Phases

The editor crosses three execution domains:

- WinUI UI thread
- managed runtime services and async workflows
- native engine frame loop

Threading rules:

1. UI thread code may originate user intents, viewport surface handles, and
   layout changes.
2. UI view models must not block synchronously waiting for a native frame.
3. Managed runtime services are the marshal point for engine lifecycle, surface,
   view, input, and mount requests.
4. Native editor modules own mutations that must occur during engine frame
   phases.
5. Completion of an async editor operation must state whether the request was
   accepted, committed on an engine frame, or presented.
6. Surface attach/resize originates from UI state, but native commitment occurs
   in the engine frame domain.
7. Scene live sync requests are serialized through the runtime boundary so
   authoring mutation ordering is preserved.

### 11.4 Scene Sync Coverage

V0.1 live sync must cover the supported authoring surface:

- scene create/destroy
- node create/remove/reparent
- local transforms
- geometry attachment/detachment
- perspective camera attachment and camera parameters
- directional light attachment and parameters
- material assignment/override against validated published assets
- environment settings required by V0.1

Unsupported sync must surface visibly and blocks release of a required field.
The property-pipeline LLD owns revision-aware offline synchronization and
reconnect; queued work is scoped to a document lifetime and scene identity.

### 11.5 Viewport UX Boundary

Correct rendering, stable surface/view lifecycles, camera navigation, and frame
all/selected are architecture-critical for V0.1 preview parity.

Selection highlight, transform gizmos, non-geometry node icons, overlays, and
debug affordances are editor presentation layers over authored scene/runtime
state. Their sequencing belongs in [PLAN.md](./plan/PLAN.md), but the
architecture requires they do not become alternate sources of scene truth.

## 12. Content Pipeline Architecture

`Oxygen.Editor.ContentPipeline` is the named owner of editor import, descriptor,
manifest, cook, pak, inspect, and pipeline diagnostics orchestration.

`Oxygen.Editor.Projects` owns project metadata, content roots, and project cook
scope/policy. It does not own cook execution internals.

`Oxygen.Managed.Assets` owns reusable asset identity, catalog, import/cook
primitives, and loose cooked index utilities.

Native engine tooling is accessed through adapter boundaries, not from editor
panels.

### 12.1 Content State Model

The editor content model distinguishes:

- source files
- authored descriptors
- generated descriptors
- generated manifests
- cooked assets
- mounted cooked roots
- missing/broken references

The content explorer must make these states understandable without exposing raw
cooked paths as the primary user-facing identity.

### 12.2 Import and Descriptor Generation

V0.1 supports:

- engine-supported procedural mesh descriptors
- scoped source import for geometry assets
- scalar material assets
- scene descriptors/manifests for supported scenes and referenced assets

Descriptor generation must be deterministic, inspectable, and tied to operation
results.

### 12.3 Cooking

Cooking is a content-pipeline operation:

```mermaid
flowchart LR
    Policy[Project cook scope and policy]
    Collect[Collect scene and referenced assets]
    Generate[Generate descriptors and manifests]
    Execute[Invoke cooker/import capability]
    Validate[Validate output]
    Refresh[Refresh asset catalog]
    Mount[Request runtime mount refresh]
    Result[Publish operation result]

    Policy --> Collect --> Generate --> Execute --> Validate --> Refresh --> Mount --> Result
```

Cooking must not be hidden inside scene save without an explicit operation
result. A save-and-cook command may exist, but its phases must remain
diagnosable.

### 12.4 Mounting

Mounting is runtime integration:

- project/content workflow requests mount refresh after validated cooked output
- runtime service performs mount/unmount against the embedded engine
- native runtime updates engine content lookup state
- failures identify whether the problem is missing directory, invalid index,
  incompatible loose cooked layout, mount registration, or engine loader state

## 13. Diagnostics and Operation Results

User-triggered workflows must return visible operation results. The diagnostics
LLD specifies the exact result shape.

Required result-producing workflows:

- project open/create
- scene save/reopen
- import
- descriptor generation
- cook
- cooked root mount
- live sync
- standalone launch/load

Logs remain required for engine/runtime/pipeline diagnostics. They must not be
the only way to know a user action failed.

Diagnostics must classify failures into at least:

- authoring data
- missing content
- asset identity/reference
- descriptor generation
- import tool/cooker
- cooked output/index
- mount state
- live sync
- engine runtime
- UI/window/surface lifecycle

## 14. Dependency Architecture

### 14.1 Target Dependency Graph

This graph is the target architectural dependency/control direction. Concrete
compile-time references must preserve this dependency architecture and the
repository placement rules in `PROJECT_LAYOUT.md`.

```mermaid
flowchart TB
    App[Oxygen.Editor]
    Root[Oxygen.Editor.Composition]
    UI[Oxygen.Editor.UI]
    Routing[Oxygen.Editor.Routing]
    PB[Oxygen.Editor.ProjectExplorer]
    Docs[Oxygen.Editor.Documents]
    Schemas[Oxygen.Editor.Schemas]
    SceneFeatures[SceneEditor, SceneExplorer, SceneInspector]
    Scenes[Oxygen.Editor.Scenes]
    LivePreview[Oxygen.Editor.LivePreview]
    MaterialEditor[Oxygen.Editor.MaterialEditor]
    PhysicsEditor[Oxygen.Editor.PhysicsEditor]
    ContentExplorer[Oxygen.Editor.ContentExplorer]
    Projects[Oxygen.Editor.Projects]
    Pipeline[Oxygen.Editor.ContentPipeline]
    Runtime[Oxygen.Editor.Runtime]
    Interop[Oxygen.Editor.Interop]
    World[Oxygen.Editor.World]
    Physics[Oxygen.Editor.Physics]
    Data[Oxygen.Editor.Data]
    Assets[Oxygen.Managed.Assets]
    Storage[DroidNet.Storage]
    Engine[Oxygen Engine editor interface]

    App --> Root
    Root --> PB
    Root --> SceneFeatures
    Root --> LivePreview
    Root --> Projects
    Root --> Runtime
    Root --> Data
    Root --> Routing
    SceneFeatures --> UI
    SceneFeatures --> Routing
    SceneFeatures --> Schemas
    SceneFeatures --> Scenes
    SceneFeatures --> LivePreview
    Scenes --> Docs
    Scenes --> World
    Scenes --> Projects
    Scenes --> Pipeline
    LivePreview --> Scenes
    LivePreview --> Runtime
    MaterialEditor --> UI
    MaterialEditor --> Docs
    MaterialEditor --> Schemas
    MaterialEditor --> Assets
    MaterialEditor --> Pipeline
    MaterialEditor --> Runtime
    PhysicsEditor --> UI
    PhysicsEditor --> Docs
    PhysicsEditor --> Physics
    PhysicsEditor --> Pipeline
    PhysicsEditor --> Runtime
    ContentExplorer --> UI
    ContentExplorer --> Assets
    ContentExplorer --> Projects
    ContentExplorer --> Pipeline
    Pipeline --> Assets
    Pipeline --> Projects
    Pipeline --> Interop
    Runtime --> Interop
    Runtime --> Projects
    Interop --> Engine
    World --> Assets
    Physics --> Assets
    Assets --> Storage
    Projects --> Data
```

Cook, import, and package workflows are requested by feature commands or
application orchestration services. `ContentPipeline` reads project facts from
`Projects` through project-service contracts; `Projects` must not depend on
`ContentPipeline` or call pipeline execution internals. If a concrete
implementation needs contracts in both directions, it must introduce a shared
contract package or inversion point rather than creating a compile-time cycle.

### 14.2 Required Edges

| From                          | To                             | Reason                                                        |
| ----------------------------- | ------------------------------ | ------------------------------------------------------------- |
| `Oxygen.Editor`               | shell-facing feature modules   | application composition                                       |
| `Scenes`                      | `World`                        | scene authoring domain                                        |
| `LivePreview`                 | `Runtime`                      | live preview and scene sync boundary                          |
| `Scenes`                      | `ContentPipeline`              | scene relocation rules and new scenes                         |
| `ContentExplorer`             | `Assets`                       | asset identity and catalog data                               |
| `ContentExplorer`             | `ContentPipeline`              | source/generated/cooked state and pipeline actions            |
| `ContentPipeline`             | `Projects`                     | project identity, authored roots, and cook-scope facts        |
| `ContentPipeline`             | `Assets`                       | reusable asset/cook primitives                                |
| `ContentPipeline`             | `Interop`                      | native cooker/content tool adapters                           |
| scene/material command owners | `Schemas`                      | shared property identity, validation, snapshots, and sessions |
| `Runtime`                     | `Interop`                      | embedded engine lifecycle, surfaces, views, mounts            |
| `Interop`                     | Oxygen Engine editor interface | native engine capabilities                                    |

### 14.3 Forbidden Edges

| Forbidden Edge                                                       | Reason                                                            |
| -------------------------------------------------------------------- | ----------------------------------------------------------------- |
| `World` -> WinUI, `Scenes`, `Runtime`, or `Interop`                  | scene domain must remain pure authoring data                      |
| `Physics` -> WinUI, `PhysicsEditor`, `Runtime`, or `Interop`         | shared physics domain must remain reusable                        |
| `ContentExplorer` -> the scene features                              | content browsing must not depend on scene editor internals        |
| `ProjectExplorer` -> the scene features                              | project startup must not depend on workspace internals            |
| `Documents` -> the scene features                                    | generic document contracts must not depend on scene UI            |
| `Projects` -> runtime UI/lifecycle behavior                          | project policy must not require a live engine                     |
| feature UI VMs -> `Interop`                                          | native access goes through runtime/content-pipeline services      |
| `Runtime` -> feature UI modules                                      | runtime must not know workspace or inspector implementation       |
| `Interop` -> editor policy modules                                   | native bridge exposes capabilities, not policy                    |
| `Assets` -> editor UI or runtime modules                             | asset primitives must remain reusable                             |
| `Storage` -> asset/editor/project modules                            | storage remains a primitive layer                                 |
| `Schemas` -> feature UI, `Runtime`, `Interop`, cooked binary layouts | property mechanics cannot own workflow policy or native encodings |

## 15. Requirements Traceability

| Architecture Decision                                                                                      | Traced Requirements                                                         |
| ---------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------- |
| Project Explorer remains startup and workspace opens only after project context exists.                    | `REQ-001`, `REQ-002`, `REQ-003`                                             |
| Scene mutation converges on commands or command-equivalent services.                                       | `REQ-004`, `REQ-005`, `REQ-006`, `REQ-008`                                  |
| Supported component chain closes from domain to persistence, UI, live sync, cook/runtime, and diagnostics. | `REQ-007`, `REQ-009`, `REQ-026`, `REQ-037`                                  |
| Material editor is a first-class planned module with scalar material scope.                                | `REQ-010`, `REQ-011`, `REQ-012`, `REQ-013`, `REQ-014`                       |
| Content pipeline owns descriptor, manifest, cook, pak, inspect, and pipeline diagnostics orchestration.    | `REQ-015`, `REQ-016`, `REQ-017`, `REQ-018`, `REQ-019`, `REQ-020`            |
| Asset picking uses editor asset identity rather than raw cooked paths.                                     | `REQ-013`, `REQ-021`                                                        |
| Operation results are required for user-triggered workflow failures.                                       | `REQ-022`, `REQ-023`, `REQ-024`                                             |
| Surface and view lifecycles remain distinct and support multi-viewport layouts.                            | `REQ-025`, `REQ-027`, `REQ-028`                                             |
| Viewport UX is a presentation layer over authored/runtime state.                                           | `REQ-029`, `REQ-030`, `REQ-031`, `REQ-032`, `REQ-033`, `REQ-034`, `REQ-035` |
| Persistence architecture permits descriptor-native, generated, or hybrid models per subsystem LLD.         | `REQ-036`, `REQ-037`                                                        |

## 16. Extension Model

Editor extensibility is domain-driven. A new supported editor capability grows
through this chain:

```text
domain model
  -> persistence/round-trip contract
  -> command mutations
  -> editor UI and property fields
  -> validation/operation results
  -> live sync adapter for runtime-facing authoring
  -> descriptor/manifest contribution where applicable
  -> cook/runtime validation where applicable
```

This applies to:

- new components
- new material capabilities
- new asset types
- viewport tools
- environment services
- future physics scene sidecars
- future full material graph editing

Complex editors that own a domain, such as material editor or future physics
scene editor, must have their own module/project ownership when dependency
management requires it. Shared Oxygen-editor widgets belong in
`Oxygen.Editor.UI`, not DroidNet controls, unless they are broadly reusable
outside Oxygen Editor.

## 17. Architectural Governance

Architecture compliance is evaluated through three evidence classes:

1. design evidence: PRD traceability, architecture consistency, LLD ownership,
   and project-layout compliance
2. implementation evidence: dependency direction, command paths, persistence
   behavior, runtime integration, and operation result flow
3. validation evidence: automated tests where useful, manual workflow validation
   where appropriate, embedded preview, cooked output, standalone runtime load,
   and milestone ledger summary

LLDs and milestone plans must reference the relevant `GOAL-XXX`, `REQ-XXX`, and
`SUCCESS-XXX` IDs. Milestones close only when
[IMPLEMENTATION_STATUS.md](./plan/IMPLEMENTATION_STATUS.md) records the concise
validation summary for the milestone.

Architectural drift must not be hidden behind working demos. If a path works
only because of manual file repair, raw cooked path entry, direct native calls
from UI, log-only error discovery, or editor-only runtime copies, it is not the
target architecture.

## 18. V0.1 Revision, Publication, And Compatibility Guarantees

PRD sections 8-10 define capability and qualification scope. The property,
document, content-pipeline, runtime, and standalone LLDs implement these rules:

1. Authoring commit/revision is synchronous with model changes. Save
   acknowledges its coherent captured revision; newer edits remain dirty. Atomic
   replacement preserves the last valid save. External modification is a
   conflict. Crash recovery is limited to explicit Save; V0.1 has no autosave
   promise.
2. One cook writer per project snapshots saved inputs and hashes, writes private
   staging output, and validates before publication. Authoring may continue;
   later edits mark the successful captured cook stale.
3. Publication briefly pauses preview, admits the complete immutable root set,
   atomically selects its publication document, then resumes. Existing readers
   retain their generations until they finish. Failure restores the prior
   validated output or leaves preview explicitly unavailable with recoverable
   output retained. Partial publication is never reported current. See
   content-pipeline section 16 for the transaction.
4. Async results carry project/document lifetime and operation identity. Stale
   completion cannot replace a later scene, project, or cook publication.
5. One scene is live at a time. Activation synchronizes its current snapshot;
   old queues/handles cannot cross scene or document lifetimes.
6. Each capability verifies its actual dependencies before native use: runtime
   checks the SDK inputs recorded by Interop, while cooking records/verifies its
   own producer/schema inventory per product. Safe source authoring remains
   accessible when a native capability is unavailable. Qualification uses a
   separately matched private runtime/Interop/capture bundle and preserves
   production producer proofs; it does not require every editor assembly or past
   cook to come from one build/revision. There is no whole-editor qualification
   gate in normal startup. Standalone proof identifies exact published output
   and never relies on developer-local examples or hidden restored settings.

These are design guarantees, not claims of implementation. Their evidence and
remaining work are recorded in IMPLEMENTATION_STATUS and owning milestone plans.

## 19. Runtime Capability And Procedural Authority Decisions

ED-M07A.0 (#10) confines concrete C++/CLI world/input facades and transport
conversion to internal Runtime adapters. Feature live-sync/input uses injectable
managed capability contracts with explicit run/target lifetimes and acceptance
semantics. No second authoring model or feature policy is moved into Runtime.
ED-M07A.7 (#6) actively supervises each runtime run and publishes
unexpected-exit state/diagnostics while preserving the completed #3 shutdown
safeguards.

ED-M07B.7 (#11) gives engine/content one authority for procedural recipe
parameters, bounds, default materials, caching and identity mapping, used by
immediate live preview and cook generation. Interop does not select generators
or construct pak format records; editor tooling does not maintain a second set
of generator constants. Existing authored procedural URIs and #5 native
request-generation acceptance are preserved. Actual visual parity remains ED-M08
evidence.
