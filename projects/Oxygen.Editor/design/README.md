# The editor's designs

Start with the question you have. The rules for writing a design are in
[designs](../../../rules/designs.md).

[Before any subsystem](#before-any-subsystem) ·
[How is the application built, and how does a project open?](#how-is-the-application-built-and-how-does-a-project-open)
·
[How do documents open, change, undo and save?](#how-do-documents-open-change-undo-and-save)
· [How is a scene edited?](#how-is-a-scene-edited) ·
[How are assets found, named and cooked?](#how-are-assets-found-named-and-cooked)
· [How is each kind of asset edited?](#how-is-each-kind-of-asset-edited) ·
[How does the engine run inside the editor?](#how-does-the-engine-run-inside-the-editor)
· [What are we thinking about?](#what-are-we-thinking-about)

## Before any subsystem

| Question                                           | Document                               |
| -------------------------------------------------- | -------------------------------------- |
| What must the editor do, and what is out of scope? | [Requirements](../PRD.md)              |
| What are its parts, and who owns what?             | [Architecture](../ARCHITECTURE.md)     |
| Which contracts do all subsystems share?           | [Cross-cutting design](DESIGN.md)      |
| Where does a new file go?                          | [Project layout](../PROJECT_LAYOUT.md) |
| Which rules must I follow?                         | [Editor rules](../AGENTS.md)           |
| What comes next, and what was delivered?           | [Roadmap](../ROADMAP.md)               |

## How is the application built, and how does a project open?

| Design                                                                        | What it answers                                                                                                             |
| ----------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------- |
| [Project workspace shell](application/project-workspace-shell.md)             | Project Explorer startup, project open/create, workspace activation, restoration, shell/project boundaries.                 |
| [Project layout and templates](application/project-layout-and-templates.md)   | Standard project filesystem layout, authoring mounts, derived roots, and predefined template output rules.                  |
| [Project services](application/project-services.md)                           | Project metadata, project settings, content roots, project cook scope and policy.                                           |
| [Editor module architecture](application/editor-module-architecture.md)       | The editor's modules, layers, naming, ownership and dependency rules.                                                       |
| [Scope topology](application/scope-topology.md)                               | The scope chain (editor, project session, window, panel), its modules, the session lifecycle, windows, panels and disposal. |
| [Editor shell](application/editor-shell.md)                                   | The frame every window shares: areas, panels, commands, documents and dialogs.                                              |
| [Settings architecture](application/settings-architecture.md)                 | Editor, project, workspace, runtime, scene, and diagnostic settings ownership.                                              |
| [Diagnostics operation results](application/diagnostics-operation-results.md) | Operation results, diagnostics, failure domains, presentation rules.                                                        |

## How do documents open, change, undo and save?

| Design                                                        | What it answers                                                                                                                 |
| ------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| [Editor documents](documents/editor-documents.md)             | Open documents, their histories, saving, and how the cook meets saved and unsaved edits.                                        |
| [Document kinds](documents/document-kinds.md)                 | What every document has in common, the document kinds and how a kind decodes, captures and relocates its content.               |
| [Document identity](documents/document-identity.md)           | Document identity, open-once per file, tabs and editor descriptors, document windows and the cooked inspector panel.            |
| [Documents and commands](documents/documents-and-commands.md) | Generic document abstractions, document lifecycle, command model, undo/redo, dirty state, selection state, command result flow. |

## How is a scene edited?

| Design                                                                 | What it answers                                                                                                                                   |
| ---------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------- |
| [Scenes module](scenes/scenes-module.md)                               | `Oxygen.Editor.Scenes`: the scene document kind, scene authoring, selection, layout, node lock and visibility.                                    |
| [Scene edits](scenes/scene-edits.md)                                   | Scene edit records, batches, gestures, history entries, results and the edit catalogue.                                                           |
| [Scene model](scenes/scene-authoring-model.md)                         | Authoring scene, component completion, commands, dirty state, persistence.                                                                        |
| [Scene instances](scenes/scene-instances.md)                           | Instancing models and authored scenes: template nodes, changes, reimport, swap, nesting, Apply to source, Unpack; engine and editor capabilities. |
| [Scene explorer](scenes/scene-explorer.md)                             | Hierarchy UI, selection presentation, rename/create/delete/reparent UX, drag/drop semantics.                                                      |
| [Property inspector](scenes/property-inspector.md)                     | Inspector architecture, component editors, field controls, multi-selection behavior.                                                              |
| [Property pipeline](scenes/property-pipeline.md)                       | Canonical schema-property contract, validation, revision/history, mixed values, sessions, and runtime convergence.                                |
| [Environment authoring](scenes/environment-authoring.md)               | Atmosphere, lights, exposure, tone mapping, renderer settings.                                                                                    |
| [Viewport and tools](scenes/viewport-and-tools.md)                     | Viewports, camera navigation, tools, overlays, multi-view.                                                                                        |
| [Property editing](scenes/property-editing.md)                         | How numbers are typed, dragged and committed in the inspector.                                                                                    |
| [Instance overrides inspector](scenes/instance-overrides-inspector.md) | How the inspector shows and edits the changes of a scene instance.                                                                                |

## How are assets found, named and cooked?

| Design                                                                       | What it answers                                                                                                                             |
| ---------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| [Assets module](assets/assets-module.md)                                     | `Oxygen.Editor.Assets`: the asset catalog and feed, identity rules, asset rules, the preview port and the publication seam.                 |
| [Content explorer asset identity](assets/content-explorer-asset-identity.md) | Content explorer states, asset identity, asset picker, missing/broken references.                                                           |
| [Asset family modules](assets/asset-family-modules.md)                       | The domain module of each authored asset family (scripts, input, textures, materials): models, rules, problems, facts, ports and templates. |
| [Asset identity](assets/asset-identity.md)                                   | Asset identity, containers and their products, references, producing sources, collisions, and the name and virtual path rules.              |
| [Asset primitives](assets/asset-primitives.md)                               | `Oxygen.Managed.Assets` reusable asset identity, catalog, import/cook primitives, loose index utilities.                                    |
| [Content pipeline](assets/content-pipeline.md)                               | Import, descriptors, manifests, cooking, pak, inspect, mount refresh requests.                                                              |
| [Content cooking workflows](assets/content-cooking-workflows.md)             | Before/after-cook browsing and picking, shared status, incremental requests, automatic/explicit triggers, progress and recovery.            |
| [Cooking panel](assets/cooking-panel.md)                                     | Dockable cooking progress, session runs, asset-grouped issues, cancellation, save/retry recovery, and property navigation.                  |

## How is each kind of asset edited?

| Design                                                | What it answers                                                                                                          |
| ----------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| [Model editor](asset-editors/model-editor.md)         | The Model Editor: opening an imported model to see it, check its import problems, tune its import settings and place it. |
| [Material editor](asset-editors/material-editor.md)   | Scalar material documents, property editing, assignment, save/cook/preview baseline.                                     |
| [Script authoring](asset-editors/script-authoring.md) | Script assets and analysis, node Scripting component and parameters, script cooking, Play and Problems.                  |
| [Input authoring](asset-editors/input-authoring.md)   | Input action and mapping context assets, their editors, key capture, triggers, retargeting and cooking.                  |

## How does the engine run inside the editor?

| Design                                                | What it answers                                                                                                               |
| ----------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| [Live preview](preview/live-preview.md)               | `Oxygen.Editor.LivePreview`: the preview and play sessions, scene preview, content demand and the engine adapters.            |
| [Live engine sync](preview/live-engine-sync.md)       | Managed-to-native live scene synchronization.                                                                                 |
| [Runtime integration](preview/runtime-integration.md) | Embedded engine lifecycle, runtime settings, surface leases, views, cooked-root mounts, input bridge, threading/frame phases. |

## What are we thinking about?

Nothing here is built yet.

| Proposal                                                                           | What it answers                                                                                                                  |
| ---------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------- |
| [Crash recovery](proposals/crash-recovery/README.md)                               | How to get unsaved work back after the editor ends suddenly.                                                                     |
| [Asset thumbnails](proposals/asset-thumbnails/README.md)                           | What an asset looks like, wherever the editor lists it.                                                                          |
| [Drag-and-drop assembly](proposals/drag-and-drop-assembly/README.md)               | Geometry, materials and models dragged into a scene.                                                                             |
| [Workspace title bar](proposals/workspace-title-bar/README.md)                     | Workspace title bar: logo, collapsible menu bar of contributed commands, panel reopen, project switcher and Project information. |
| [Application density](proposals/application-density/README.md)                     | Application-wide Comfortable/Compact density, the `DroidNet.Density` package, runtime switching and the shared-control contract. |
| [History panel](proposals/history-panel/README.md)                                 | History panel over the active document's and the project's histories: replay to a step, saved state.                             |
| [Texture editor](proposals/texture-editor/README.md)                               | Texture Editor: import with detected settings, every cooker setting with its effective value, cooked texels view, cube faces.    |
| [Standalone runtime validation](proposals/standalone-runtime-validation/README.md) | Development-only targets, saved-input preparation, native/embedded capture, private protocol/ABI, comparison and cleanup.        |

## The capabilities of V0.1

The [ED-M08 plan](../plan/ED-M08-runtime-parity-and-standalone-validation.md)
provides the implementation document map and execution gates. The
[V0.1 capability boundary](scenes/scene-authoring-model.md#12-v01-capability-boundary),
[visibility and light participation](scenes/scene-authoring-model.md#visibility-participation-and-shadow-source-state)
and
[per-light atmosphere assignment](scenes/environment-authoring.md#7-per-light-atmosphere-assignment)
hold the cross-domain decisions and eliminated alternatives. The designs above
own exact fields, persistence, lifecycle and development qualification details.

## What the editor is

The editor is not a sample UI for the engine. It is the production authoring
environment for Oxygen projects. Its design must keep authoring data, cooked
data, live engine state, project settings, content import, scene editing, and
engine integration as one coherent product.

## What V0.1 must establish

The immediate program goal is **Oxygen Editor V0.1**. This is not a prototype or
a temporary proof. It is the first production-quality vertical slice of the
editor and the foundation for later incremental versions.

V0.1 must establish:

1. The editor UI architecture for workspace, docking, scene hierarchy,
   inspector, viewport, content explorer, validation, and command surfaces.
2. A complete scene-authoring workflow for the scoped component set: transform,
   geometry, camera, directional light, material assignment, and scene
   environment.
3. Production-ready implementations for the panels and editors in scope. If a
   panel or editor is marked complete, it must have UI, view model, authoring
   model, validation, undo/redo, persistence, live sync, and cook/runtime
   behavior wired end-to-end.
4. A reliable embedded-engine preview path using the Oxygen runtime and Vortex
   renderer through stable runtime/interop contracts.
5. A content and cooking workflow that uses descriptors/manifests and produces
   cooked output usable by standalone engine runtimes.

The V0.1 scene workflow is deliberately scoped, but it must be real:

1. Create a new scene with any number of engine-supported procedurally generated
   meshes, procedural materials without textures, camera, directional sun,
   atmosphere, exposure, and tone mapping.
2. Inspect and edit all V0.1-supported scene data through production editor UI.
3. Preview authored changes live in the embedded engine without restarting.
4. Save, reopen, cook, validate, and mount the scene without manual file repair.
5. Load the cooked scene in a standalone engine runtime and match the live
   editor preview within documented tolerance.

Every milestone and design is evaluated against Editor V0.1. Work outside the
V0.1 scope may be deferred, but work inside the scope must be finished
end-to-end.
