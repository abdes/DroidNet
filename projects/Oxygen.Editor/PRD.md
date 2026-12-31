# Oxygen Editor requirements

Status: `active product requirements`

Last Updated: 2026-10-20 01:32

This document defines traceable product requirements for Oxygen Editor V0.1.
Architecture, ownership, and implementation contracts live in
[ARCHITECTURE.md](./ARCHITECTURE.md),
[editor-workflows.md](./design/editor-workflows.md), and
[the designs](./design/README.md).

LLDs, milestone plans, and validation summaries must reference `GOAL-XXX`,
`REQ-XXX`, or `SUCCESS-XXX` IDs from this document. Requirement IDs are
intentionally coarse so implementation can evolve without breaking traceability
on every small workflow step.

## 1. Product Position

The editor is not a sample UI for the engine. It is the production authoring
environment for Oxygen projects. Its design must keep authoring data, cooked
data, live engine state, project settings, content import, scene editing, and
engine integration as one coherent product.

Oxygen Editor V0.1 is the first production-quality vertical slice of the editor.
It is not a demo shell and not a temporary proof. Its primary user is the engine
developer who needs to validate that Oxygen scenes can be authored, previewed
through the embedded engine, cooked, and loaded by standalone runtime code
without manual file repair.

Technical artists and tools developers are secondary V0.1 users. Their needs
matter because V0.1 must establish real editor workflows, but breadth is
deliberately constrained to static scene authoring, material authoring, scoped
source import, and live/cooked runtime parity.

## 2. Problem Statement

The editor already has important foundations:

- WinUI shell, routing, docking, tabs, and project/workspace concepts
- Project Explorer and project-opening flow
- embedded Oxygen Engine loop and Vortex-rendered viewport
- scene documents, hierarchy editing, and managed scene/domain model
- transform, geometry, camera, and light components
- save, cook, cooked-root mount, and live-engine sync paths

The editor is not yet a dependable authoring product because:

- component and material editors are incomplete or inconsistent
- scene mutations are not uniformly command-based, undoable, or validated
- live sync is direct and imperative rather than a complete component adapter
  model
- content browsing, source import, descriptor generation, cooking, and cooked
  inspection are not one coherent asset workflow
- camera, lighting, environment, exposure, and tone mapping are not presented as
  coherent authoring surfaces
- failures are too often discovered through logs after the fact rather than as
  visible editor operation results

## 3. Goals

| ID         | Goal                                                                                                                                                                                    |
| ---------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `GOAL-001` | Enable an engine-developer validation workflow: author a supported scene, preview it live, cook it, and load the cooked scene in standalone runtime.                                    |
| `GOAL-002` | Deliver usable static scene authoring for procedural meshes, scoped source-imported geometry/material assets, scalar materials, camera, sun, atmosphere, exposure, and tone mapping.    |
| `GOAL-003` | Establish embedded live preview parity for authored scene content while allowing editor-only overlays, icons, gizmos, debug visuals, and diagnostics to differ from standalone runtime. |
| `GOAL-004` | Deliver a real material editor: materials built from nodes, with a live preview and their properties.                                                                                   |
| `GOAL-005` | Make procedural descriptors, scoped source import, generated descriptors/manifests, cooked output, mount state, and content explorer selection understandable and actionable.           |
| `GOAL-006` | Make failures honest: user actions that fail surface visible operation results and useful logs.                                                                                         |

## 4. Non-Goals

Out of V0.1 scope:

- replacing engine runtime systems with editor-only copies
- editing cooked binary data as source authoring data
- building compatibility bridges to hide bad engine APIs
- texture authoring and texture graphs
- physics authoring, which comes [after V0.1](ROADMAP.md#ed-physics-01)
- animation, terrain, gameplay, and particle editors
- a prefab as an asset of its own kind: any scene can be placed in another one,
  and made out of nodes of another one (REQ-050)
- an embedded script code editor or debugger, and running scripts inside editor
  viewports (simulation); scripts are edited in the user's code editor and run
  by Play
- a full validation dashboard with filters and fix actions
- a generic project settings editor, user-selectable project renderer presets, a
  dedicated batch-recook-stale command, or dedicated descriptor/manifest
  editor/launcher actions; section 8 defines the supported replacement workflows
- autosave or crash recovery of changes after the last explicit successful Save
- treating logs as a substitute for operation results where the user initiated
  an editor action

## 5. Requirements

Requirements describe product behavior that must work as specified. The
verification method for that behavior is decided during implementation and
recorded by the owning LLD/milestone plan.

| ID        | Requirement                                                                                                                                                                                                                                                                                                                                                                                                                                             |
| --------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `REQ-001` | The editor starts at the Project Explorer, even when recent project state exists.                                                                                                                                                                                                                                                                                                                                                                       |
| `REQ-002` | The Project Explorer supports recent projects, create/open project, invalid project failure state, and transition into the editor workspace.                                                                                                                                                                                                                                                                                                            |
| `REQ-003` | After a project is opened, the editor restores project workspace and recent document/layout state where possible, and makes partial restoration failure visible.                                                                                                                                                                                                                                                                                        |
| `REQ-004` | Scene authoring supports node create, delete, rename, and reparent operations.                                                                                                                                                                                                                                                                                                                                                                          |
| `REQ-005` | Scene authoring supports add, remove, and edit operations for V0.1 scene components.                                                                                                                                                                                                                                                                                                                                                                    |
| `REQ-006` | New V0.1 scene-authoring work uses command-based mutation paths that update dirty state.                                                                                                                                                                                                                                                                                                                                                                |
| `REQ-007` | Scene data save/reopen round trips supported V0.1 component and environment values.                                                                                                                                                                                                                                                                                                                                                                     |
| `REQ-008` | Supported scene mutations request live sync when the embedded engine is available.                                                                                                                                                                                                                                                                                                                                                                      |
| `REQ-009` | V0.1 scene authoring comprises Transform, Geometry, PerspectiveCamera, DirectionalLight, Environment, and Material assignment/override as bounded by section 8. Orthographic cameras, point lights, and spot lights are outside the supported V0.1 authoring/import qualification set. Encountering them produces an explicit unsupported-content result without discarding source data.                                                                |
| `REQ-010` | Users can create and open scalar material assets through a real material editor.                                                                                                                                                                                                                                                                                                                                                                        |
| `REQ-011` | Users can inspect and edit scalar material properties through material editor/property UI.                                                                                                                                                                                                                                                                                                                                                              |
| `REQ-012` | Users can assign material assets to geometry.                                                                                                                                                                                                                                                                                                                                                                                                           |
| `REQ-013` | Users can select material assets from the content explorer, with thumbnails or clear visual identity.                                                                                                                                                                                                                                                                                                                                                   |
| `REQ-014` | Editable V0.1 material values save, reopen, cook, and appear in embedded preview after successful publication. Explicit Save schedules incremental cooking under the content workflow policy; source-save success is independent of cook success. A CPU swatch is an approximation, not runtime parity evidence.                                                                                                                                        |
| `REQ-015` | Content workflow supports procedural geometry descriptors.                                                                                                                                                                                                                                                                                                                                                                                              |
| `REQ-016` | Content workflow supports scoped source import for geometry and scalar material assets.                                                                                                                                                                                                                                                                                                                                                                 |
| `REQ-017` | The editor generates descriptors/manifests for supported V0.1 scenes and referenced assets.                                                                                                                                                                                                                                                                                                                                                             |
| `REQ-018` | The editor cooks the current scene and referenced V0.1 assets into the project cooked output.                                                                                                                                                                                                                                                                                                                                                           |
| `REQ-019` | The editor refreshes and mounts cooked output after cooking.                                                                                                                                                                                                                                                                                                                                                                                            |
| `REQ-020` | The content explorer shows source, descriptor/generated, and cooked states.                                                                                                                                                                                                                                                                                                                                                                             |
| `REQ-021` | Asset picking uses asset identity, not raw cooked path text.                                                                                                                                                                                                                                                                                                                                                                                            |
| `REQ-022` | User-triggered import, cook, mount, save, sync, and launch failures produce visible operation results.                                                                                                                                                                                                                                                                                                                                                  |
| `REQ-023` | Engine/runtime and pipeline failures produce useful logs.                                                                                                                                                                                                                                                                                                                                                                                               |
| `REQ-024` | Diagnostics identify whether failure is caused by authoring data, missing content, cook output, mount state, sync, or engine runtime state.                                                                                                                                                                                                                                                                                                             |
| `REQ-025` | Embedded preview renders visible scene content through Vortex.                                                                                                                                                                                                                                                                                                                                                                                          |
| `REQ-026` | Embedded preview applies every required editable V0.1 scene/environment field. Material source changes appear after successful publication under the Save/import/demand cooking policy. Unavailable runtime retains authoring state and visibly pending sync; reconnect converges to the current document revision. Unsupported required fields block release.                                                                                          |
| `REQ-027` | Every V0.1 scene layout (one to four live viewports, plus the camera preview inset) remains stable and does not abort.                                                                                                                                                                                                                                                                                                                                  |
| `REQ-028` | Each visible viewport presents to the correct surface/view, and a scene reopens with its layout and per-viewport camera state.                                                                                                                                                                                                                                                                                                                          |
| `REQ-029` | Users can navigate the editor camera and frame all/selected.                                                                                                                                                                                                                                                                                                                                                                                            |
| `REQ-030` | Preview parity means the same authored scene content is rendered. Editor overlays, gizmos, selection outlines, node icons, and diagnostics may differ from standalone runtime.                                                                                                                                                                                                                                                                          |
| `REQ-031` | Late V0.1 viewport UX includes selection highlight.                                                                                                                                                                                                                                                                                                                                                                                                     |
| `REQ-032` | Late V0.1 viewport UX includes transform gizmo UX.                                                                                                                                                                                                                                                                                                                                                                                                      |
| `REQ-033` | Late V0.1 viewport UX includes icons for non-geometry nodes such as cameras/lights.                                                                                                                                                                                                                                                                                                                                                                     |
| `REQ-034` | Late V0.1 viewport UX includes useful overlays and debug visual affordances.                                                                                                                                                                                                                                                                                                                                                                            |
| `REQ-035` | Late V0.1 viewport UX must not block earlier authoring, sync, cook, and runtime parity work.                                                                                                                                                                                                                                                                                                                                                            |
| `REQ-036` | The PRD requires round-trip behavior, not one universal persistence schema. Each subsystem LLD decides whether to use engine descriptors directly, augment engine schemas, generate engine descriptors from editor data, or use a hybrid model.                                                                                                                                                                                                         |
| `REQ-037` | Supported V0.1 data saves, reopens, cooks, and loads without manual repair.                                                                                                                                                                                                                                                                                                                                                                             |
| `REQ-038` | Scene/material saves preserve the last valid saved file, acknowledge only their captured revision, retain newer edits, serialize writes, and reject external-write conflicts. Crash recovery is limited to the last explicit successful Save.                                                                                                                                                                                                           |
| `REQ-039` | Cook consumes a coherent saved dependency snapshot, validates staged output, and publishes it with a brief preview suspension and rollback protection. Failed/cancelled work cannot corrupt the previously published cook or falsely report it current.                                                                                                                                                                                                 |
| `REQ-040` | The qualified static scene import subset, including supported textured materials, is reproducible from retained sources and configuration on a clean project copy. Unsupported authored/imported content fails visibly before publication; source data is never silently discarded or overwritten.                                                                                                                                                      |
| `REQ-041` | V0.1 qualifies 100 scene nodes and 1,000 logical catalog entries on the Windows x64 platform, verified capability dependencies in section 9. Editor performance is not benchmarked in V0.1. Larger projects are unqualified, not subject to an artificial hard cap.                                                                                                                                                                                     |
| `REQ-042` | Post-V0.1 (deferred 2026-10-08). Development-only standalone qualification loads the selected published project output through an exact request, verifies content and controlled visual parity, and emits a machine-readable result tied to the source/cook/build identity. Its workflow and tooling are excluded from normal editor Debug/Release builds.                                                                                              |
| `REQ-043` | Node scripts: users create Luau scripts, attach them to scene nodes as ordered slots and set their declared parameters, including asset, input action and node references, with undo, save/reopen, cook and rename retargeting. Hand-written input files under authoring mounts are cooked so scripts can use input actions. Script errors are reported with source locations on save, at cook and at run time. Scripts do not run in editor viewports. |
| `REQ-044` | Play runs the saved, cooked active scene in the SDK player with scripts, its starting camera and input contexts, and per-user window settings, streams its logs and script diagnostics into the editor, reloads edited scripts while running and stops on request. Play is a user workflow, distinct from the development-only qualification of REQ-042.                                                                                                |
| `REQ-045` | Users create and edit input actions and mapping contexts in the editor and cook them with the project.                                                                                                                                                                                                                                                                                                                                                  |
| `REQ-046` | Users choose Comfortable or Compact density from the shell Settings menu. The choice persists per user, defaults to Compact, and applies at once, without a restart, to every window, pane, menu, flyout, tooltip and dialog, including stock WinUI controls; window chrome keeps its explicit size.                                                                                                                                                    |
| `REQ-047` | Every workspace panel can be shown again from the View menu after the user closes it.                                                                                                                                                                                                                                                                                                                                                                   |
| `REQ-048` | Every command a feature contributes can be found in the workspace menu bar, with its shortcut, and is disabled there when it cannot run.                                                                                                                                                                                                                                                                                                                |
| `REQ-049` | Users import an image as a texture with detected settings, edit every texture setting the cooker supports, and inspect the cooked texels mip by mip, layer by layer and face by face.                                                                                                                                                                                                                                                                   |
| `REQ-050` | Users build a game out of scenes. They make a scene out of nodes of another one, which then places it. They set up the game of a project: its first scene, the levels that follow, their loading screens, and whether sessions are recorded. They play it from its first scene or from any level, and watch a recorded session again. No launch file is written by hand.                                                                                |
| `REQ-051` | Users see all that a script declares: its parameters, its state, and the messages that it hears and says. A name that no script declares is a problem, with the correction when the engine knows it. Their own code editor completes and checks the `oxygen` API in every project.                                                                                                                                                                      |
| `REQ-052` | Users build a material from nodes in a graph, see the result and that of each node in a live preview, and get the same material in the scene and in the cooked game.                                                                                                                                                                                                                                                                                    |
| `REQ-053` | A document that is torn out into its own window has the panels it needs there, laid out for its kind. Panels of the project can be moved to that window.                                                                                                                                                                                                                                                                                                |

## 6. Success Metrics

| ID            | Success Metric                                                                                                                                  |
| ------------- | ----------------------------------------------------------------------------------------------------------------------------------------------- |
| `SUCCESS-001` | The V0.1 workflow completes without manual file edits.                                                                                          |
| `SUCCESS-002` | Supported scene and material edits survive save/reopen.                                                                                         |
| `SUCCESS-003` | Live editor preview shows authored scene content.                                                                                               |
| `SUCCESS-004` | Cooked output loads in standalone runtime with expected geometry, materials, camera, directional light, atmosphere, exposure, and tone mapping. |
| `SUCCESS-005` | Every V0.1 scene layout does not abort and presents each viewport to the correct surface.                                                       |
| `SUCCESS-006` | Source import, descriptor generation, cook, mount, and standalone load have visible success/failure states.                                     |
| `SUCCESS-007` | Material assets can be created, edited, assigned, cooked, and previewed through real editor UI.                                                 |
| `SUCCESS-008` | Viewport selection, node icons, and transform gizmo UX are delivered late in V0.1 rather than blocking early engine/editor plumbing.            |
| `SUCCESS-009` | The [roadmap](ROADMAP.md) has the state of every milestone, and its plan has the proof until it is finished.                                    |

## 7. Validation Policy

Validation proves that the requirements work; it is not itself the product
requirement. Each LLD/milestone plan decides the right verification method for
its scope.

The post-V0.1 standalone qualification workflow is entirely development-only.
Normal editor Debug and Release builds, packages and the normal SDK must contain
no qualification command, request protocol, fixture, comparison harness or
qualification runner. Opt-in test/tool targets own that work and write to
isolated development output directories. Production renderer, loading and
authoring fixes remain in their owning modules. Ordinary field/input validation
and cook/runtime compatibility checks remain production responsibilities.

Pre-V0.1 formats migrate to the canonical model; no legacy runtime reader, alias
or parallel behavior path is maintained. Useful existing content migrates using
development tooling and normal recooking; the shipping product has one current
contract. Migration recovery protects source work without keeping a legacy
execution path. The
[V0.1 authoring contract](design/scenes/scene-authoring-model.md#12-v01-capability-boundary)
defines the final capability boundary and eliminated alternatives.

Cheap, meaningful automated tests should be added when they give useful signal,
especially for domain logic, serialization round trips, descriptor generation,
asset identity, component defaults, settings behavior, and testable view-models.
Manual workflow validation is acceptable when automation is disproportionately
expensive, especially for WinUI and embedded-engine integration flows. Milestone
validation must reference the relevant `REQ-XXX` and `SUCCESS-XXX` IDs, in the
plan of the milestone.

## 8. Closed V0.1 Capability And UI Scope

This matrix is the release boundary. An exclusion named here or in a design is
not permission to leave out a required field. The linked field tables define the
exact editable fields within each row; engine/schema additions do not silently
expand V0.1. Read-only identity, diagnostics, and editor metadata do not require
runtime projection. All editable authored fields below require commands,
validation, undo/redo, save/reopen, cook/load preservation, and the stated
preview behavior.

| Capability                                    | Authoritative field/interaction contract                                                                            | Preview and release condition                                                                                                                                                                                                                                                                                                                                                                            |
| --------------------------------------------- | ------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Scene hierarchy and Transform                 | `scene-authoring-model.md`; `property-inspector.md` Transform table; `property-pipeline.md`                         | Create/delete/rename/reparent and transforms synchronize; hierarchy/IDs survive cook/load.                                                                                                                                                                                                                                                                                                               |
| Visibility and shadow participation           | `scene-authoring-model.md` section 4; `property-inspector.md`                                                       | Local editor Hide is separate from authored Inherit/Shown/Hidden. Geometry and light eligibility honor resolved visibility; Affects World remains independent. Object casting, light shadowing and functional receiver controls remain separate. Hidden cameras remain usable. Generic node activation, authored shadow-only mode and blended shadow casting are excluded.                               |
| Geometry and all existing surfaces            | `property-inspector.md`; `content-pipeline.md` procedural and surface contracts                                     | Every mesh surface supports independent per-instance assignment/clearing by stable SurfaceId; clearing restores its mesh material. Creation/topology editing is excluded. Palette: Cube, Sphere, Capsule, Cylinder, Cone, Plane, Quad, IcoSphere, Torus and advanced SubdividedCube, using the metric centred Z-up defaults. ArrowGizmo is internal; IcoSphere has one canonical identity.               |
| Basic perspective camera                      | `property-inspector.md` PerspectiveCamera table                                                                     | Pose, vertical FOV in degrees, Auto/Fixed aspect policy and near/far in metres synchronize and cook; runtime loads the explicitly selected authored camera independently of editor navigation. Auto is the new-camera default and derives per-view aspect without editing saved data. Fixed preserves its ratio/composition with bars and no cropping/stretching. Physical-camera authoring is deferred. |
| Directional lights and atmospheric assignment | `property-inspector.md` DirectionalLight table; `environment-authoring.md` section 7                                | Realtime lighting; no Mixed/Baked authoring workflow. Per-light None/Primary/Secondary uses existing native names. Both atmospheric sources illuminate and shadow, including Secondary alone. Role None retains ordinary directional illumination. Assignments are unique, explicit and stable without promotion or a competing Sun pointer.                                                             |
| Scene environment and post-processing         | `environment-authoring.md` field tables                                                                             | Atmosphere, captured-sky diffuse/specular lighting, Manual/Auto exposure, tone mapping, bloom, grading and display-only background have complete live/cooked effects. Atmospheric assignments are owned by lights; scene summary is read-only. Physical-camera authoring is excluded.                                                                                                                    |
| Scalar material                               | `material-editor.md` field table                                                                                    | Scalar PBR, sidedness, opacity and linear emission colour/HDR intensity use canonical engine-schema data and float32 compiled emission. Swatch responds while editing; the scene displays published material until saved content is cooked/published. Save schedules incremental cooking. Emissive GI and texture authoring are excluded.                                                                |
| Material graph                                | The nodes, their connectors and what may be connected                                                               | The preview, the scene and the cooked game show the same material. A graph saves, reopens, cooks and is undone step by step; a fault names its node.                                                                                                                                                                                                                                                     |
| Viewport authoring                            | `viewport-and-tools.md` V0.1 interaction contract                                                                   | One to four live viewports and a camera preview inset, navigation, frame selected/all, picking, selection feedback, transform gestures, icons, and bounded overlays; layout and per-viewport camera state survive reopening.                                                                                                                                                                             |
| Content import and browsing                   | `content-pipeline.md` qualified import policy; `content-explorer-asset-identity.md`; `content-cooking-workflows.md` | Identity-based browsing/picking, explicit scoped import/reimport and Cook actions, plus incremental cooking after Save/import and on active-scene/asset demand. Browsing and transient edits do not cook. Rename, move, cut/copy/paste and delete of authoring assets update every authored reference in one transaction; read-only mounts and import-owned outputs disable these actions with a reason. |
| Node scripts and Play                         | `script-authoring.md`; engine `scripting/README.md`                                                                 | Slots, declared parameters and references round-trip through save, cook and the player; errors carry source locations; Play runs the cooked scene with live script reload. Scripts do not run in editor viewports; physics bindings are excluded.                                                                                                                                                        |
| Application density                           | `application-density.md`                                                                                            | Comfortable or Compact from the shell Settings menu applies immediately to every open and later window, pane, menu, flyout, tooltip and dialog, in both directions, without a restart; Compact is the default and the title bar keeps its explicit height.                                                                                                                                               |

Unsupported required capabilities may produce safe diagnostics during
development; they cannot satisfy release completion. No feature inside the
supported matrix is deferred. PRD non-goals and the explicit unsupported
component/import set are exclusions, not incomplete implementations that can be
advertised as supported.

### Content workflow

The [content workflow contract](design/assets/content-cooking-workflows.md)
defines browsing, picking, incremental execution and recovery:

1. No generic project-settings panel or default renderer-preset selector in
   V0.1. Project manifests/mounts supply cook scope; `Projects` owns those
   facts. Supported creation uses existing templates and target selectors. Scene
   render intent uses the scene inspector; FPS/logging remain runtime-session
   controls; startup preferences stay editor-local. Cook and validation use the
   matched runtime profile, not an undeclared project renderer policy.
2. Import and successful Save schedule incremental cooking of their saved scope;
   assignment and active-scene preview request required missing/stale assets.
   Existing Cook Selected Asset, Cook Folder, Cook Current Scene, and Cook
   Project remain explicit incremental actions. The existing Cook menu provides
   session Pause automatic cooking / Resume. Browsing and unsaved edits never
   cook; external-source reimport remains explicit. One project coordinator
   coalesces requests; no separate stale-only batch scheduler is introduced.
3. Descriptor/manifest inspection uses the existing content details/path-copy
   and cook result diagnostics, plus Inspect Cooked Output for runtime products.
   Dedicated Open Descriptor/Open Manifest commands and an embedded raw editor
   are excluded. Generated file paths needed for diagnostics remain discoverable
   and copyable; users never have to edit them to complete supported workflows.
4. Cooking does not silently save documents. Dirty participating scene/material
   documents must be saved explicitly before snapshot capture; a later edit
   remains dirty and makes the resulting cook stale, without invalidating a
   successful cook of the captured saved revision.
5. Cook runs against staging while authoring continues. Preview briefly pauses
   for validated publication and resumes from the current authoring scene. The
   pause and any failure are visible. One atomic publication selects complete
   cooked generations; existing readers keep their previous content until
   replacement.

## 9. Compatibility And Validation Envelope

V0.1 supports Windows 11 x64 with the repository's .NET/WinUI runtime and an
Oxygen-supported D3D12 adapter. The ordinary Interop build records its installed
native SDK inputs in assembly metadata. Startup reads that metadata without
loading Interop and checks the installed native binaries. An SDK mismatch
reports which dependency changed and requests an Interop rebuild before native
calls. Managed/UI edits require no qualification manifest or separate probe
build. Debug and Release use the same automatic build-compatibility workflow.

Cooking checks its tools and matching editor/native schemas when requested and
captures producer hashes for incremental invalidation. These checks do not block
viewport startup. Regression tests run in existing test projects; no
qualification promotion command or dedicated probe project is required. Project
Browser and safe authoring/save remain available when native compatibility
fails. Project manifest schema version 1 is supported; unsupported versions are
rejected without rewriting.

Release validation records CPU, RAM, GPU/VRAM, driver, OS/runtime versions,
build configuration, and exact fixture hashes. This establishes support on the
recorded configuration, not a claim about all hardware satisfying a GPU name.

Qualified scale: 100 scene nodes and 1,000 logical authored catalog entries.
Derived companions must not inflate logical row counts. The fixture includes
hierarchy, 98 geometry nodes, one perspective camera, one directional sun,
environment settings, every exposed built-in shape and small imported meshes,
shared and distinct scalar materials. Pad the catalog with valid scalar
descriptors to exactly 1,000 entries. Keep visible geometry at or below 250,000
triangles.

V0.1 does not benchmark editor performance; no timing budget gates the release.
Larger projects remain unqualified; they may open if resources permit and must
fail visibly without corrupting saved data. No autosave/recovery of unsaved
edits is promised; the last successful explicit Save must remain valid after a
crash or interrupted later write.

## 10. Release Acceptance

ED-M11 closes only after all non-deferred capability gates have fresh evidence
for the qualified build. ED-M08 proves the saved/published authoring slice and
the viewport-tool gates; ED-M09 closes the LLD gaps and blocking issues; ED-M10
adds input authoring; none depends on completion of a later milestone. The
detailed ED-M08 to ED-M11 plans own execution and evidence collection. No
prototype warning, prior milestone row, issue fix, or newly written document
substitutes for proof of a changed contract. Earlier evidence remains historical
evidence at its original scope; newly required guarantees are owned by explicit
gap-closing milestones. Previously closed milestone statuses and their original
evidence remain intact.
