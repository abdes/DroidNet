# Settings scopes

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
  and `SetAlwaysRenderPanes(bool)`. The setters are valid in `Running`; the
  verbosity is valid in `Ready` too.
- `Scene` / `SceneNode` / components and `Scene.Environment` store authored
  values.
- Workspace / docking layout is persisted by existing editor data services and
  the typed settings manager.

## 5. Setting placement

What each setting does, with its defaults, is in
[editor settings](editor-settings.md).

For every listed setting, this matrix is normative. Implementation must reject
storing a setting outside its row.

| Setting                                                       | Scope                           | Owning service                                          | Storage                                          | Mutation API                             | Dirties scene?   | Live-applied?                                                    |
| ------------------------------------------------------------- | ------------------------------- | ------------------------------------------------------- | ------------------------------------------------ | ---------------------------------------- | ---------------- | ---------------------------------------------------------------- |
| `TransformComponent.LocalPosition/Rotation/Scale`             | Scene component                 | `SceneAuthoring`                                        | scene file (`TransformData`)                     | command                                  | yes              | yes (sync)                                                       |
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

## 6. Mutation Path Rules

### 6.1 Scene-scope settings

Every scene-scope setting in §5 is mutated only through `SceneAuthoring`. Direct
property setters on `Scene`, `SceneNode`, components, or slots are internal and
only reachable from the command implementation.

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

### 6.4 Forbidden cross-scope writes

| Forbidden                                                                                          | Why                                                                |
| -------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| Storing scene environment in `IEngineStartupSettings`.                                             | Environment is scene authoring intent.                             |
| Storing `TargetFps` in `SceneData`.                                                                | Preview preference is per user/project, not per scene.             |
| Inspector code calling `ISettingsService<IEngineStartupSettings>.Save` directly.                   | Inspector touches scene commands; preferences are not scene scope. |
| Project policy fields (cook scope, content roots) being edited from the inspector.                 | Owned by `Oxygen.Editor.Projects` and the content workflow.        |
| Diagnostic overrides (log level via env var, runtime DLL path override) becoming durable settings. | Bootstrap/diagnostic only.                                         |

## 8. Persistence Behavior

| Setting class                                | Persisted? | When                                                                                                                |
| -------------------------------------------- | ---------- | ------------------------------------------------------------------------------------------------------------------- |
| Scene-scope                                  | yes        | on `Scene.Save` (existing document path)                                                                            |
| Preview FPS and logging                      | yes        | automatically in project-scoped SQLite state                                                                        |
| Pause and single-step                        | no         | session-only                                                                                                        |
| Editor preference (`IEngineStartupSettings`) | yes        | by `ISettingsService` save                                                                                          |
| Diagnostic override                          | no         | command-line / env var                                                                                              |
| Workspace layout                             | yes        | by existing editor data services                                                                                    |
| Workspace Hide                               | yes        | through the project-scoped typed setting in [§5.1](editor-settings.md#51-workspace-visibility-storage-and-lifetime) |
| Viewport layout and camera state             | yes        | through the project-scoped typed setting in [§5.2](editor-settings.md#52-viewport-state-storage-and-lifetime)       |
| Transform tool space and snapping            | yes        | through the application-scoped setting in [§5.3](editor-settings.md#53-transform-tool-preferences)                  |
| Ground grid                                  | yes        | through the application-scoped setting in [§5.4](editor-settings.md#54-ground-grid-preferences)                     |
| Appearance (theme, density)                  | yes        | on change, through `ISettingsService`                                                                               |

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

- Inspector → `SceneAuthoring` (scene-scope).
- Scene editor toolbar → `PreviewSettingsService` → `IEngineService` (live
  application) and `IEditorSettingsManager` (persistence).
- Existing editor preference UI → `ISettingsService<IEngineStartupSettings>`.

Forbidden:

- Inspector ↔ `IEngineService` direct read/write of any setting.
- Inspector ↔ `ISettingsService` for any scope.
- Scene-scope write paths bypassing `SceneAuthoring`.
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
   publication; stale project/node identities follow
   [§5.1](editor-settings.md#51-workspace-visibility-storage-and-lifetime).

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
