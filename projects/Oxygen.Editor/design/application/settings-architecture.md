# Settings Architecture LLD

Status: `final V0.1 settings contract`

Last Updated: 2026-10-20 01:32

## 1. Purpose

Define where V0.1 scene, workspace, preview and startup settings live, how they
change, and which changes affect saved authoring data. Project content policy
remains in the project and content-pipeline contracts.

## 2. PRD Traceability

| ID                                          | Coverage                                                |
| ------------------------------------------- | ------------------------------------------------------- |
| `GOAL-002`, `REQ-007`, `REQ-009`, `REQ-037` | Scene/environment values are real scene authoring data. |
| `GOAL-003`, `REQ-008`, `REQ-026`            | Runtime-facing settings apply through runtime services. |
| `GOAL-006`, `REQ-022`, `REQ-024`            | Rejected/invalid settings produce `OperationResult`.    |
| `REQ-046`                                   | Appearance preferences apply to every window at once.   |

## 3. Architecture Links

- [property-inspector.md](../scenes/property-inspector.md): component edits use
  scene commands.
- [environment-authoring.md](../scenes/environment-authoring.md): scene
  environment storage decision.
- [runtime-integration.md](../preview/runtime-integration.md): runtime
  FPS/logging.

## 4. Service ownership

- `Oxygen.Editor.Runtime/src/Engine/IEngineStartupSettings.cs` — startup engine
  config; consumed by `EngineService.InitializeAsync`. Persisted via
  `ISettingsService<IEngineStartupSettings>` from DroidNet hosting.
- `IEngineService` exposes `TargetFps : uint` (0 = no cap),
  `MaxTargetFps : uint`, `EngineLoggingVerbosity : int`, `SetVSyncEnabled(bool)`
  and `SetAlwaysRenderPanes(bool)` (valid in `Ready`/`Running`).
- `Scene` / `SceneNode` / components and `Scene.Environment` store authored
  values.
- Workspace / docking layout is persisted by existing editor data services and
  the typed settings manager.

## 5. Setting placement

For every listed setting, this matrix is normative. Implementation must reject
storing a setting outside its row.

| Setting                                                       | Scope                           | Owning service                                          | Storage                                          | Mutation API                             | Dirties scene?   | Live-applied?                                                    |
| ------------------------------------------------------------- | ------------------------------- | ------------------------------------------------------- | ------------------------------------------------ | ---------------------------------------- | ---------------- | ---------------------------------------------------------------- |
| `TransformComponent.LocalPosition/Rotation/Scale`             | Scene component                 | `ISceneDocumentCommandService.EditTransformAsync`       | scene file (`TransformData`)                     | command                                  | yes              | yes (sync)                                                       |
| `GeometryComponent.Geometry` (URI)                            | Scene component                 | `EditGeometryAsync`                                     | `GeometryComponentData.GeometryUri`              | command                                  | yes              | yes                                                              |
| Material overrides by geometry identity/SurfaceId             | Scene component                 | Surface material command                                | Canonical scene override records                 | command                                  | yes              | yes; observed effect qualified in M08                            |
| `PerspectiveCamera.{FOV, Near, Far, AspectMode, FixedAspect}` | Scene component                 | Camera command                                          | Canonical perspective-camera data                | command                                  | yes              | yes; target resize changes only effective view state             |
| Node visibility / geometry cast-receive source modes          | Scene node                      | Property command                                        | Local/Inherit source modes in scene data         | command                                  | yes              | yes                                                              |
| Directional atmosphere assignment                             | Light component                 | Light command                                           | None/Primary/Secondary in light data             | command                                  | yes              | yes; scene summary is read-only                                  |
| `DirectionalLightComponent.*`                                 | Scene component                 | `EditDirectionalLightAsync`                             | `DirectionalLightData`                           | command                                  | yes              | yes                                                              |
| `Scene.Environment.*`                                         | Scene                           | `EditSceneEnvironmentAsync`                             | `SceneData.Environment`                          | command                                  | yes              | per-field, see env LLD                                           |
| Preview FPS                                                   | User/project                    | LivePreview `PreviewSettingsService` → `IEngineService` | project-scoped SQLite setting                    | preview preference                       | no               | yes (immediate)                                                  |
| Native log verbosity                                          | User/project                    | LivePreview `PreviewSettingsService` → `IEngineService` | project-scoped SQLite setting                    | preview preference                       | no               | yes (immediate)                                                  |
| `IEngineStartupSettings` (startup)                            | Editor preference               | `ISettingsService<IEngineStartupSettings>`              | DroidNet user-local settings                     | `ISettingsService.Save`                  | no               | only on next engine init                                         |
| Appearance (theme, density)                                   | Editor preference               | `ISettingsService<IAppearanceSettings>`                 | DroidNet user-local settings                     | `ISettingsService`                       | no               | yes (immediate, every open window)                               |
| Workspace docking, recent docs                                | Workspace                       | existing editor data services                           | user-local                                       | workspace services                       | no               | n/a                                                              |
| Viewport layout and per-pane camera state                     | Workspace per project and scene | Viewports `ViewportStateService`                        | `IEditorSettingsManager`, project-scoped setting | viewport UI, not authoring command       | no               | restored when the scene's panes are created                      |
| Editor Hide / Show All                                        | Workspace per project and scene | WorldEditor workspace-visibility service                | `IEditorSettingsManager`, project-scoped setting | workspace command, not authoring command | no               | all editing viewports of the active scene; drops draw and shadow |
| Transform tool space and snapping                             | Editor preference               | Viewports `TransformToolSettingsService`                | `IEditorSettingsManager`, application setting    | viewport tools, not authoring command    | no               | next gizmo update in every open scene                            |
| Project content roots, cook scope                             | Project                         | `Oxygen.Editor.Projects`                                | project metadata                                 | project/content commands                 | no scene changes | ordered mount/publication workflow                               |

The owning service enforces each mutation boundary.

### 5.1 Workspace visibility storage and lifetime

WorldEditor owns the typed `WorldEditor/SceneInteraction` setting through
`WorkspaceInteractionService` and the existing `IEditorSettingsManager`. Use
`SettingContext.Project` with the canonical project root. The versioned payload
contains the project ID and a map of scene IDs to explicit hidden-node IDs and
locked-node IDs. Identity is the stable authored node ID, not its name or row;
an instanced node, which has no node ID of the scene, is identified by its
instance root's ID and its node path
([scene instances](../scenes/scene-instances.md) section 6.2). One coordinated
service serializes writes and suppresses stale project/scene restoration. The
data store is user-local; no interaction state is written to scene documents,
authoring mounts, cooked output or validation requests.

Lock is editor editability state, independent of Hide and authored visibility;
it is not undoable. Viewport picking has no category filter; the Explorer's
Mesh, Light and Camera buttons filter the tree only. Explorer status indicators
use two fixed-width slots, Eye then Lock. The chevron/icon/label area fills the
remaining width. There is no configurable column ordering, resizing or placement
state.

Hiding a node drops it and its actual scene descendants from every editing
viewport of the active scene: no geometry, no depth and no cast shadow, so the
node behaves as absent for that viewport. It does not mutate native Scene
Visibility or light properties, leaves in-game rendering, game viewports,
serialized content and cooked output untouched, and does not affect
capture/validation views. A transform gizmo is an editing overlay and is still
drawn when the hidden node is selected (individually or in a multi-selection) in
the Scene Explorer; the node stays in the scene graph and transforms normally.
Showing a parent removes only that parent's local Hide entry, leaving child
entries intact; Show All clears the current scene's set. These commands persist
workspace state, record an undo step, and never dirty the scene document or
request cooking.

Apply the mask through the current runtime view generation and
authored-to-native node map. A callback for another project, scene activation or
view generation is discarded. Unknown node IDs have no rendering effect. Retain
local entries during an open document's undo lifetime; prune unresolved IDs when
loading a saved scene into a fresh document lifetime. Reject a stored project-ID
mismatch even if its path-based settings scope is reused by a different project.

A node is editor-hidden when it, or any actual scene ancestor, is in the scene's
hidden set; logical Explorer folders never contribute. One mask applies to every
editing viewport of the active scene and takes effect no later than the next
presented frame, ordered after the world commands that precede it. Capture,
thumbnail and standalone validation views are never masked. Viewport picking
skips editor-hidden nodes; Scene Explorer selection of them works, and a
selected hidden node shows its transform gizmo at its world transform.

The engine applies the mask during scene preparation. The editor sends a
revisioned full snapshot of the explicitly hidden root IDs for the active scene
activation (`RuntimeSetEditingViewHiddenNodes`, exposed with
`IRuntimeWorldCommands.SupportsEditingViewMask`); Interop's `EditorModule`
queues it in order with the world commands, resolves authored IDs to
`NodeHandle`s through the node registry, retains unresolved IDs, and gives the
editing views of that scene one immutable hidden-root snapshot with its revision
through `ScenePrepContext`. `ScenePrepPipeline::PrepareView` resolves the
descendant closure once per frame when the set is non-empty and skips matching
nodes: they emit no render items, no depth and no shadow-caster sources for that
view. A node created or reparented under a hidden root is hidden on the next
frame without a new snapshot. While the runtime reports no mask support, the eye
keeps its state and persistence and logs a warning that viewport suppression is
pending.

This matches editor viewport hiding in other engines (Unreal's `bHiddenEd` and
Hide Selected remove the actor and its shadows from the editor viewport without
touching runtime visibility or dirtying the level). A scene-graph tag or
component would leak transient editor state into captures and the game; late
filtering in mesh processors would plumb exclusion lists through every pass; a
full snapshot avoids delta drift across panes.

Controlled qualification views omit workspace masks and restore the current
valid editing mask on return. Their opt-in adapters do not save a temporary
profile, camera ratio or Hide state. Qualification EvidenceRoot is an explicit
development-run option, not a persistent editor/project preference.

### 5.2 Viewport state storage and lifetime

Viewports owns the typed `WorldEditor/SceneViewports` setting through
`ViewportStateService` and the existing `IEditorSettingsManager`, with
`SettingContext.Project` on the canonical project root, as in §5.1. The scene
editor and the Model Editor both keep their panes there: a model's preview scene
is identified by the model's source identity, so its camera survives renames.
The versioned payload contains the project ID and a map of scene IDs to the
layout, the focused pane index, and per pane (by layout index) the editor camera
position, rotation and orbit focus point, view preset, orthographic size, camera
control mode and viewed scene camera node ID. Identity is the stable authored
node ID.

One coordinated service serializes writes and suppresses stale restoration. It
writes shortly after navigation stops, on layout, preset, mode or camera
assignment changes, and on document close. An unreadable or unsupported payload
is discarded with a warning. Nothing is written to scene documents, history,
authoring mounts, cooked output or validation requests.

### 5.3 Transform tool preferences

Viewports owns the typed `WorldEditor/TransformTools` setting through
`TransformToolSettingsService` and `IEditorSettingsManager`, with
`SettingScope.Application`, so the choice follows the user across projects. The
versioned payload holds the snap toggle, the translation, rotation and scale
increments and the World/Local space. Invalid increments are ignored; an unknown
version is discarded and the defaults apply. The active tool is per scene and
not persisted. Nothing is written to scene documents, history or cooked output.

### 5.4 Ground grid preferences

LivePreview's `PreviewSettingsService` owns the typed `WorldEditor/GroundGrid`
setting with `SettingScope.Application`, so the grid follows the user across
projects. It holds every `GroundGridConfig` field the engine renders: enabled,
spacing, major lines every N, line, major and axis thickness, fade start and
power, horizon boost, origin, smooth motion and its time, and the minor, major,
X axis, Y axis and origin colors. Each edit applies to every viewport pane
through `IEngineService.SetGroundGrid`, which reaches
`Renderer::SetGroundGridConfig` as an editor command that re-renders every pane.
The setting is restored and applied with the project preview preferences
whenever the workspace starts or resumes the engine. An edit outside the
engine's range is clamped, and one that is not a number keeps the current value;
a stored value outside its range restores its default. A pane's own grid toggle
is viewport state (§5.2) and still hides the grid in that pane. Nothing is
written to scene documents, history or cooked output.

### 5.5 Play session preferences

`PlaySessionSettingsService` owns the typed `WorldEditor/PlaySession` setting
with `SettingScope.Application`: player window width and height, VSync, and
frame cap (off or frames per second). The Play split button's dropdown edits it
([script authoring](../asset-editors/script-authoring.md#play-control)); each
edit is saved at once and restored when the editor starts. Values are written
into the next player launch file only. A stored value outside its range restores
its default. Nothing is written to scene documents, history or cooked output.

## 6. Mutation Path Rules

### 6.1 Scene-scope settings

Every scene-scope setting in §5 is mutated only through
`ISceneDocumentCommandService`. Direct property setters on `Scene`, `SceneNode`,
components, or slots are internal and only reachable from the command
implementation.

```csharp
// allowed
await commandService.EditTransformAsync(ctx, [nodeId], edit, session);

// forbidden: bypasses validation, history, revisions and live delivery
node.Components.OfType<TransformComponent>().First().LocalPosition = newPos;
```

The command path:

1. validates,
2. mutates,
3. records `HistoryKeeper` entry (one per `EditSessionToken`),
4. marks the scene dirty (existing document mechanism),
5. requests live sync,
6. publishes `OperationResult` for any warning or failure.

### 6.2 Project preview preferences

LivePreview's `PreviewSettingsService` owns the embedded engine's settings for
the active project: VSync, an optional frame-rate cap, whether idle viewports
render every frame, and native log verbosity. The defaults are **VSync on**,
**no cap** (the cap value, kept while off, starts at 60), **idle viewports
render on change** and **Error (`-2`)**; the editor imposes no frame rate of its
own. Preferences saved before these settings existed restore with these defaults
and keep their log verbosity. Every scene tab binds to the same service; edits
apply through `IEngineService` and save automatically using
`IEditorSettingsManager`, key `WorldEditor/Preview`, with
`SettingContext.Project` for the canonical, case-insensitive Windows project
root. The payload includes the project ID; a different project reusing that path
starts with defaults.

These are personal editing preferences, stored in the user-local SQLite
database. They never dirty scenes, enter `Project.oxy`, affect cooking or travel
with a copied project. Pause and single-step state remain temporary.

Restore before `StartAsync`, or before mounting the next project when the engine
is already running. A retired workspace's delayed load cannot change the active
runtime. Native startup uses the same defaults; startup JSON and CVar archives
do not own these toolbar preferences.

Use a dedicated settings-manager/DbContext instance and serialize its reads and
writes across project switches. Each write retains the originating project and
accepted values. Slider changes retain one active write and the latest pending
value; closing a scene commits focused input, then drains pending writes before
workspace teardown. A rejected runtime write keeps the previous displayed value
and publishes a `Runtime.Settings.Apply` failure. A storage failure keeps the
live value and reports “Applied for this session, but could not save.” Load
failures use the defaults and publish the error. Both paths log the exception
and project identity.

### 6.3 Editor preferences (`IEngineStartupSettings`)

Read once at engine `InitializeAsync`. Editing the preference between sessions
is allowed via existing `ISettingsService` pathways but is not part of the
inspector. V0.1 does not add a settings panel for these preferences.

### 6.4 Forbidden cross-scope writes

| Forbidden                                                                                          | Why                                                                |
| -------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| Storing scene environment in `IEngineStartupSettings`.                                             | Environment is scene authoring intent.                             |
| Storing `TargetFps` in `SceneData`.                                                                | Preview preference is per user/project, not per scene.             |
| Inspector code calling `ISettingsService<IEngineStartupSettings>.Save` directly.                   | Inspector touches scene commands; preferences are not scene scope. |
| Project policy fields (cook scope, content roots) being edited from the inspector.                 | Owned by `Oxygen.Editor.Projects` and the content workflow.        |
| Diagnostic overrides (log level via env var, runtime DLL path override) becoming durable settings. | Bootstrap/diagnostic only.                                         |

## 7. UI surfaces

Settings reach the user through these surfaces:

- Inspector component sections — scene-scope fields per
  [property-inspector.md](../scenes/property-inspector.md).
- Inspector Environment section — scene-scope per
  [environment-authoring.md](../scenes/environment-authoring.md).
- Scene editor toolbar Settings flyout — VSync, frame-rate cap, idle viewports
  and `EngineLoggingVerbosity` (writes per §6.2), and the ground grid (§5.4),
  with a reset to the engine defaults.
- Output/log panel + inline error placement — for `Settings`-domain diagnostics.
- Shell Settings menu — Themes and Density radio submenus for the Appearance
  setting (§5; [application density](./application-density.md)).

V0.1 does not introduce a generic Settings panel.

## 8. Persistence Behavior

| Setting class                                | Persisted? | When                                             |
| -------------------------------------------- | ---------- | ------------------------------------------------ |
| Scene-scope                                  | yes        | on `Scene.Save` (existing document path)         |
| Preview FPS and logging                      | yes        | automatically in project-scoped SQLite state     |
| Pause and single-step                        | no         | session-only                                     |
| Editor preference (`IEngineStartupSettings`) | yes        | by `ISettingsService` save                       |
| Diagnostic override                          | no         | command-line / env var                           |
| Workspace layout                             | yes        | by existing editor data services                 |
| Workspace Hide                               | yes        | through the project-scoped typed setting in §5.1 |
| Viewport layout and camera state             | yes        | through the project-scoped typed setting in §5.2 |
| Transform tool space and snapping            | yes        | through the application-scoped setting in §5.3   |
| Ground grid                                  | yes        | through the application-scoped setting in §5.4   |
| Appearance (theme, density)                  | yes        | on change, through `ISettingsService`            |

Scene round trips preserve typed values, identities and source modes through
`SceneJsonContext`. Text formatting need not match input bytes. The property
pipeline owns conversion and numerical qualification rules.

## 9. Validation And Defaults

Per-setting validation lives in the command/setter, not in the UI control:

- Numeric ranges (camera near/far, exposure compensation, intensity ≥ 0, scale
  axes ≠ 0, a frame-rate cap within `[1, MaxTargetFps]`) are enforced by the
  command/setter and surface diagnostics if rejected.
- Enums are constrained to the declared enum's defined members.
- The inspector, material and environment field tables define creation defaults.
  Constructors, schema defaults and canonical writers implement those values.
- Only fields declared optional by the current schema use its defaults. Missing
  required fields or obsolete representations require rejection or explicit
  migration; runtime readers do not infer a legacy format.

## 10. Operation Result Mapping

| Failure                          | Domain           | Code (existing prefix)              |
| -------------------------------- | ---------------- | ----------------------------------- |
| Scene-scope value invalid        | `SceneAuthoring` | `OXE.SCENE.*.Invalid`               |
| Cross-field constraint           | `SceneAuthoring` | `OXE.SCENE.*.<Constraint>`          |
| Runtime setter rejected          | `Settings`       | `OXE.SETTINGS.<SETTING>_REJECTED`   |
| Runtime not in `Ready`/`Running` | `Settings`       | `OXE.SETTINGS.RuntimeStateInvalid`  |
| Editor preference save failed    | `Settings`       | `OXE.SETTINGS.PreferenceSaveFailed` |
| Live sync rejected/unsupported   | `LiveSync`       | `OXE.LIVESYNC.*` (env LLD)          |

`OperationResult.AffectedScope`:

- scene-scope failures set `SceneId`/`NodeId`/`ComponentType`/`ComponentName`
  where applicable;
- runtime/editor preferences leave node/scene blank.

## 11. Dependency Rules

Allowed:

- Inspector → `ISceneDocumentCommandService` (scene-scope).
- Scene editor toolbar → `PreviewSettingsService` → `IEngineService` (live
  application) and `IEditorSettingsManager` (persistence).
- Existing editor preference UI → `ISettingsService<IEngineStartupSettings>`.

Forbidden:

- Inspector ↔ `IEngineService` direct read/write of any setting.
- Inspector ↔ `ISettingsService` for any scope.
- Scene-scope write paths bypassing `ISceneDocumentCommandService`.
- Project-scope mutation outside the owning project/content services.

## 12. Validation Gates

1. Each row of §5 has a tested mutation path going through the named API. Tests
   mutate via API, save, reopen, assert equality (scene scope) or assert live
   application and reopen/project-switch restoration (preview preferences).
2. Static check (project references): inspector projects do not reference
   `Oxygen.Editor.Runtime.Engine.EngineService` or `IEngineStartupSettings`
   types.
3. Scene save → reopen does not introduce any `Settings`-prefixed JSON outside
   the explicit scene authoring DTOs.
4. Mutating `TargetFps` in `Faulted` state surfaces
   `OXE.SETTINGS.TARGET_FPS_REJECTED` in the operation log; viewport keeps
   showing previous value.
5. Workspace Hide persists independently of authored data and project
   publication; stale project/node identities follow §5.1.

## 13. V0.1 boundary

Preview FPS and native log verbosity persist automatically per user/project; no
persistence toggle or project renderer preset is introduced. Scene settings use
the existing empty- selection Environment surface. There is no generic project
settings panel. Projects supplies mount/cook facts to ContentPipeline; native
startup preferences remain editor-local. Runtime capability and artifact
compatibility follows the runtime-integration contract.

The canonical [property-pipeline.md](../scenes/property-pipeline.md) governs
typed property entry points, shared sessions/history, current field diagnostics
and revision-aware runtime convergence. Existing record adapters implement the
same contract; they are not an alternative architecture.
