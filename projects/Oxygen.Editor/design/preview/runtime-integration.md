# Runtime integration

Status:
`final runtime and ED-M08 integration contract; delivery evidence tracked by milestone`

Last Updated: 2026-10-20 01:32

## 1. Purpose

Define the managed boundary between the WinUI editor and the embedded Oxygen
Engine runtime. It covers runtime lifecycle, native runtime discovery
assumptions, runtime settings, surface leases, engine view lifecycle,
cooked-root refresh ordering, threading, and the validation evidence needed for
the V0.1 live viewport and development-only ED-M08 qualification.

Scene synchronization, cooking and viewport tools retain their own LLDs. The
[standalone validation LLD](../proposals/standalone-runtime-validation/README.md)
owns the development protocol, runner and acceptance metrics; sections 17-20
here define its integration boundary and the ordinary runtime behavior it
exercises.

ED-M07 consumes this LLD only for validated cooked-root mount refresh after
content pipeline cook. ED-M08.V1 owns multi-viewport layouts.

## 2. PRD Traceability

| ID            | Coverage                                                                                                                                        |
| ------------- | ----------------------------------------------------------------------------------------------------------------------------------------------- |
| `REQ-025`     | Embedded viewport renders the active scene through the live engine.                                                                             |
| `REQ-027`     | Runtime surface/view lifecycle supports every V0.1 scene layout and the camera preview inset (ED-M08.V1).                                       |
| `REQ-028`     | Runtime presentation is routed to the correct editor surface for every live viewport.                                                           |
| `REQ-030`     | Partial: runtime presentation provides the embedded preview path used later for parity validation; full authored-content parity remains ED-M08. |
| `SUCCESS-003` | Live editor viewport presents correctly.                                                                                                        |
| `SUCCESS-005` | Runtime presentation is stable enough for later authoring validation.                                                                           |

ED-M04 consumes this LLD for `REQ-008`, `REQ-022`, `REQ-024`, and `REQ-026` only
to define runtime readiness, rejected runtime setting writes, and sync
completion semantics. ED-M04 does not reopen surface/view lifecycle scope.

## 3. Architecture Links

- `ARCHITECTURE.md`: runtime boundary, threading/frame phases, dependency
  direction, and diagnostics policy.
- `editor-workflows.md`: runtime integration LLD ownership and cross-LLD
  workflow chains.
- `PROJECT_LAYOUT.md`: `Oxygen.Editor.Runtime` owns the managed runtime service;
  `Oxygen.Editor.Interop` owns the C++/CLI bridge.
- `viewport-and-tools.md`: viewport UI consumes this LLD's runtime service and
  surface/view contracts.
- `diagnostics-operation-results.md`: runtime failure domains and operation
  result vocabulary.

## 4. Historical ED-M02 Baseline

This section records the original ED-M02 baseline and evidence gaps. It is not a
second runtime contract; subsequent sections define current ownership and
behavior. The baseline contained these runtime pieces:

- `Oxygen.Editor.Runtime` exposes `IEngineService` and `EngineService`.
- `EngineServiceState` models `NoEngine`, `Initializing`, `Ready`, `Starting`,
  `Running`, `ShuttingDown`, and `Faulted`.
- Native runtime discovery is process bootstrap infrastructure, not a Project
  Browser responsibility. The editor now defers engine startup until workspace
  activation/runtime use.
- LivePreview's `PreviewSession` starts the engine before cooked-root refresh.
  The baseline mount logic accepted the project `.cooked/container.index.bin`
  and a per-mount fallback. Canonical product execution uses the committed root
  and publication contract in `content-pipeline.md`; the old fallback is not a
  compatibility requirement.
- `IEngineStartupSettings` and `EngineStartupSettingsService` provide startup
  settings. `EngineStartupSettingsExtensions` maps them to the interop engine
  configuration.
- `IEngineService.TargetFps`, `MaxTargetFps`, and `EngineLoggingVerbosity`
  expose runtime-adjustable settings once the engine is ready/running.
- `ViewportSurfaceRequest`, `ViewportSurfaceKey`, and `IViewportSurfaceLease`
  model logical viewport-to-surface ownership.
- `Viewport.xaml.cs` attaches a `SwapChainPanel` through
  `IEngineService.AttachViewportAsync`, creates a native editor view, resizes
  the surface, and destroys the view before disposing the lease.
- `EngineService` tracks active leases, per-document surface limits, and
  blacklisted/orphaned viewport IDs when native cleanup fails.

Known ED-M02 gaps:

- Runtime operations mostly log failures; they do not consistently publish
  operation results.
- Attach/create/resize completion means "accepted by the managed/native
  boundary", not "a frame has visibly presented"; validation must use visual
  evidence and logs.
- Engine startup is owned by LivePreview's preview session
  ([live-preview.md](live-preview.md)); no code calls mount/surface operations
  before `Running`.
- Surface and view ownership is split between `Oxygen.Editor.Runtime` and
  WorldEditor viewport code. ED-M02 accepts this split but documents the
  invariants that must hold.

## 5. Runtime Design

Runtime flow:

```mermaid
flowchart LR
    Workspace[Workspace Activation]
    Runtime[IEngineService]
    Engine[Embedded Engine]
    Cooked[Cooked Root Refresh]
    Viewport[Viewport Control]
    Surface[Surface Lease]
    View[Engine View]
    Present[Visible Presentation]

    Workspace --> Runtime
    Runtime --> Engine
    Workspace --> Cooked
    Cooked --> Runtime
    Viewport --> Surface
    Surface --> Runtime
    Viewport --> View
    View --> Runtime
    Runtime --> Present
```

Invariants:

1. Project Explorer does not start the engine.
2. Workspace activation is the first normal runtime startup trigger.
3. Cooked-root mount, surface attach, resize, view create, and view destroy
   require `EngineServiceState.Running`.
4. Runtime settings are applied only in the `Running` state. Only the logging
   verbosity can be changed in `Ready` as well, when no engine exists yet.
5. Feature UI depends on managed `Oxygen.Editor.Runtime` contracts; native and
   C++/CLI types remain inside the Runtime/Interop boundary.
6. A surface lease owns the native composition surface reservation for one
   `(document, viewport)` key.
7. An engine view is associated with exactly one viewport surface target while
   it is visible.
8. Disposing a viewport destroys its engine view before releasing the surface
   lease.
9. Native registration failure, cleanup failure, or orphaned viewport IDs must
   not poison future unrelated viewports.
10. Surface limits are enforced before native registration and report
    `RuntimeSurface` diagnostics when exceeded.
11. UI code must not synchronously block on native frame progress.

## 6. Threading And Frame Ordering

ED-M02 runtime calls cross the WinUI UI thread, managed async services, and the
native engine frame loop. The ordering contract is:

1. Workspace activation serializes `InitializeAsync` and `StartAsync`.
   Cooked-root refresh is awaited only after the service reaches `Running`.
   `StartAsync` awaits native readiness after platform, graphics, and startup
   module registration complete; starting the loop thread alone does not admit
   workspace commands. All of it happens on the engine's own thread, so the
   window stays usable while the graphics load.
2. `SwapChainPanel` access and the surface attach entry point originate on the
   UI thread.
3. Runtime services own engine state transitions and reject invalid-state calls
   with diagnostics instead of allowing hidden asserts to be the only signal.
4. Viewport unload cancels pending attach/create/resize work where possible and
   still runs view-destroy and lease-dispose teardown idempotently.
5. Resize requests may be coalesced, but the latest measured viewport size must
   eventually be sent to the runtime while the lease remains active.
6. ED-M02 does not expose a managed "presented frame observed" completion
   signal. Validation therefore uses visual checks and correlated logs.

## 7. Ownership

| Owner                                   | Responsibility                                                                                                           |
| --------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| `Oxygen.Editor`                         | Process bootstrap, DI composition, native runtime discovery setup.                                                       |
| `Oxygen.Editor.LivePreview`             | Preview session: engine start when the project opens, cooked-root mounting and publication preview; scene preview; Play. |
| `Oxygen.Editor.WorldEditor` viewport UI | `SwapChainPanel` ownership, load/unload/size events, initial measured size, engine view request timing.                  |
| `Oxygen.Editor.Runtime`                 | Engine lifecycle, settings bridge, surface leases, view calls, input bridge access, runtime diagnostics mapping.         |
| `Oxygen.Editor.Interop`                 | Managed/native bridge calls and native handle abstractions.                                                              |
| Oxygen Engine                           | Frame loop, rendering, content loading, composition, native resource ownership.                                          |

ED-M02 accepts that viewport UI currently creates engine views directly after
surface attachment. Later runtime cleanup may wrap view lifecycle more tightly
inside `Oxygen.Editor.Runtime`, but the ED-M02 invariant is that all native
calls still pass through `IEngineService`.

View creation is initiated by viewport UI, but all native view operations are
invoked through `IEngineService.CreateViewAsync` / `DestroyViewAsync`; viewport
UI never calls `Oxygen.Editor.Interop` directly for view lifecycle.

## 8. Data Contracts

### Runtime State

`EngineServiceState` is the authoritative lifecycle state exposed to managed
editor code.

Runtime lifecycle transitions:

```mermaid
stateDiagram-v2
    [*] --> NoEngine
    NoEngine --> Initializing
    Initializing --> Ready
    Initializing --> ShuttingDown: partial initialization failure
    Ready --> Starting
    Starting --> Running
    Starting --> ShuttingDown: startup failure
    Running --> Faulted: loop exits unexpectedly
    Running --> ShuttingDown
    Ready --> ShuttingDown
    Faulted --> ShuttingDown: cleanup or reinitialization request
    ShuttingDown --> NoEngine: ownership released
    ShuttingDown --> Faulted: ownership remains
```

Rules:

- `Ready` means that the libraries are verified and the startup configuration is
  prepared. Nothing of the engine exists before `Starting`, and nothing after
  the run has ended. How the engine is started and ended is in
  [the editor's engine on the host](../proposals/engine-hosting/README.md).
- A start that fails has the engine's own reason as its error, and the viewport
  shows it. A start that a shutdown calls off, because the project or the editor
  is closed, goes from `Starting` to `ShuttingDown` and is no failure.
- Lifecycle and asynchronous surface/view operations share a gate. Shutdown
  drains earlier operations; repeated shutdown/disposal waits for prior cleanup.
- Normal-operation guards remain distinct from internal teardown preconditions.
  `Ready`, partial initialization, and faulted execution all have cleanup paths.
- A failed surface release is recorded independently. Remaining releases and
  safe native destruction still run. Unreleased native surfaces remain tracked
  until successful release or destruction of their native owner.
- Native loop exit ends waits for surface/view acknowledgments that can no
  longer arrive. Stop and loop completion precede context destruction; the
  interop `WaitForLoopCleanupAsync` signal additionally covers posted UI
  cleanup.
- Native `StopEngine` can be called from any thread, before, during and after
  the run, and as often as one likes.
- Another thread reaches the running engine only through the pointer that
  `EngineContext` lends it for one call. The engine is not released before all
  of them are given back, so nobody holds one while waiting for the engine.
- Shutdown/disposal cancels a pending startup wait before acquiring the
  lifecycle gate. Native stop requests made before activation completes remain
  effective; teardown still drains the loop and posted UI cleanup before
  destroying owners.
- `ShutdownAsync` reports accumulated failures after establishing final
  ownership state. An intermediate error can be reported even if eventual
  cleanup released everything. `NoEngine` is never reported while native
  ownership remains.
- `DisposeAsync` uses the same teardown as a non-throwing, logged fallback. Once
  disposal is requested, new runtime operations are rejected. Cleanup remains
  callable after failure; retained resources cannot be overwritten on restart.
- Initialization/startup exceptions retain their original cause; secondary
  cleanup failures are logged. Reinitialization first cleans any failed session.
- The application registers `EngineShutdownService` after the UI hosted service
  so ordinary host shutdown awaits runtime teardown before stopping the
  dispatcher. Hosted-service construction does not resolve UI-dependent
  services. Exiting the editor also shuts the runtime down: the editor's exit
  takes part in the Shell's close of its last window outside a project session,
  and shuts the runtime down in the close's finalization phase, after every
  close guard and document commit succeeds, after any session closed, and before
  native window destruction. A cancelled document close does not shut down the
  runtime, and closing a session's last workspace window returns to the Start
  window with the runtime still running.
- The application caller catches shutdown failures and publishes
  `Runtime.Shutdown` operation results and logs. Existing exit behavior is
  retained; this fix does not introduce retry dialogs or forced termination.

### Runtime Settings Snapshot

Settings inputs:

- startup `IEngineStartupSettings` mapped into editor engine config during
  initialization.
- runtime `TargetFps`.
- runtime native logging verbosity.

Rules:

- Startup settings apply only when a new engine context is created.
- Runtime FPS writes are immediate service calls and fail when the engine is not
  `Running`. Logging writes work in `Ready` too.
- Failed settings writes must produce a visible diagnostic in ED-M02 validation.

### Surface Lease

`ViewportSurfaceRequest` contains:

- document ID.
- viewport ID.
- viewport index.
- primary viewport flag.
- optional diagnostic tag.

`ViewportSurfaceKey` is `(DocumentId, ViewportId)`.

`IViewportSurfaceLease` provides:

- `Key`.
- `IsAttached`.
- `AttachAsync`.
- `ResizeAsync`.
- `DisposeAsync`.

Rules:

- A lease is the only managed object allowed to resize or release its native
  surface.
- Re-attaching an already attached lease is a no-op.
- A failed attach removes the reservation when possible.
- A failed native unregister marks the viewport ID orphaned so it is not reused.
- Surface limits are enforced before native registration.

### Engine View

Current ED-M02 view contract:

- Viewport UI creates a view after a surface lease is attached.
- The view config includes name, purpose, compositing target viewport ID,
  initial pixel size, and clear color.
- The native engine returns an engine view ID.
- Viewport UI stores the assigned view ID and destroys it before lease disposal.

Rules:

- No view creation before a surface target exists.
- No view creation before the scene is loaded into the engine.
- A failed view creation must leave the surface lease disposable.
- Destroy failures are logged and surfaced through diagnostics where possible,
  but must not prevent control teardown.

### Cooked Root Refresh

ED-M02 mount contract:

- Workspace activation requests cooked-root refresh after runtime is running.
- The refresh uses the existing workspace/runtime mount path. The exact
  cooked-index layout is brownfield behavior until ED-M07 owns content-pipeline
  parity.
- Missing cooked roots are non-fatal for workspace entry but must be visible in
  logs/diagnostics because assets may not resolve.

ED-M07 mount contract:

- ContentPipeline requests runtime refresh only after cooked output validation
  succeeds.
- Brownfield scene save, material save/cook, Content Explorer import/cook, and
  catalog-only refresh paths must stop publishing unvalidated cooked-root
  refresh messages; only a validated content-pipeline result may trigger runtime
  mount refresh in ED-M07.
- LivePreview's preview session still owns the actual `IEngineService` calls:
  the runtime mount calls. ED-M07B adds pause/drain, transaction coordination
  and rollback around these capabilities per content-pipeline section 16.
- The path passed to runtime is the validated cooked root for the active
  project/mount, not an authored asset path or a browser display path.
- Validated cook-result refresh mounts only the roots carried by that validated
  result. It must not rescan all `.cooked` child directories and accidentally
  mount stale or unrelated cooked output.
- `EditorModule` applies root changes at frame start through its existing
  complete-set replacement path. Prepared loader and virtual-path mappings
  commit together at the owning mutation boundary; individual roots are not
  added or cleared from managed code.
- Mount refresh failure is reported under `AssetMount`; staged cook and
  publication outcomes are distinct. ED-M07B restores prior roots or leaves
  preview explicitly unavailable with rollback output retained.

## 9. Commands, Services, Or Adapters

ED-M02 service operations:

| Operation              | Owner                                     | Completion Meaning                                                      |
| ---------------------- | ----------------------------------------- | ----------------------------------------------------------------------- |
| Runtime initialize     | `IEngineService.InitializeAsync`          | Libraries verified, startup configuration prepared; service is `Ready`. |
| Runtime start          | `IEngineService.StartAsync`               | Engine created and all modules registered; service is `Running`.        |
| Runtime shutdown       | `IEngineService.ShutdownAsync`            | Engine resources released or service faulted.                           |
| Apply startup settings | `EngineStartupSettingsExtensions`         | Settings copied into config before context creation.                    |
| Apply FPS/logging      | `IEngineService` properties               | Native service accepted the value.                                      |
| Attach surface         | `AttachViewportAsync`                     | Native surface registration completed and lease is attached.            |
| Resize surface         | `IViewportSurfaceLease.ResizeAsync`       | Native resize request accepted/queued.                                  |
| Create/destroy view    | `CreateViewAsync` / `DestroyViewAsync`    | Native view operation returned success or failure.                      |
| Refresh cooked roots   | `PreviewSession` through `IEngineService` | Existing cooked roots are mounted or a non-fatal warning is produced.   |

Frame-presented completion is not exposed as a managed contract in ED-M02. The
detailed ED-M02 validation plan must therefore use visual validation and engine
logs to prove presentation.

## 10. UI Surfaces

ED-M02 runtime UI surfaces:

- Project Explorer: no runtime UI; startup failures must not block Project
  Browser visibility.
- Workspace shell: shows the preview session's "runtime is starting / failed /
  cooked roots missing" state (`PreviewSession.State` and `Failure`).
- Viewport control: owns surface attach/resize failure presentation near the
  viewport when possible.
- Scene editor toolbar/settings surface: invokes runtime FPS/logging changes,
  publishes `Runtime.Settings.Apply` results, and shows rejected writes inline
  near the control when practical.
- Output/log panel: shows runtime diagnostic details and correlated operation
  result summaries.

Settings failures always appear in the output/log panel. Inline presentation is
required where the scene editor settings surface is visible.

## 11. Persistence And Round Trip

Persisted:

- runtime/editor settings through settings services.
- scene document viewport layout metadata through document metadata.
- workspace layout through workspace/persistent state services.

Not persisted:

- engine service state.
- active surface leases.
- native engine view IDs.
- mounted cooked roots.

On restart, workspace/project activation recreates runtime state from project
context, settings, document metadata, and cooked roots.

## 12. Live Sync / Cook / Runtime Behavior

ED-M02 covers runtime readiness and presentation only.

Later consumers:

- `live-engine-sync.md` consumes `Running` state and frame-phase ordering for
  scene mutation sync.
- `content-pipeline.md` owns full cooked-root mount behavior after cook.
- `standalone-runtime-validation.md` consumes runtime/cooked parity evidence.
- `viewport-and-tools.md` consumes surface/view contracts for layout and camera
  validation.

ED-M02 must not add authoring-specific scene mutation semantics here.

### Scene Asset Completion Lifetime

The interop editor module owns one `SceneAssetRequests` session alongside its
native scene. Retire that session before scene teardown or replacement and at
module destruction. Pending loader callbacks retain only a weak completion
inbox, so they cannot keep the old scene/module alive or apply results after
shutdown. No engine rebuild or new public runtime API is needed for this
coordination; it uses existing loader callbacks and `SceneMutation` ordering.

Within `SceneMutation`, queued authoring commands execute before the completion
inbox is drained. Generation validation and application occur on that same
mutation path. Full node handles protect node identity, and the separate scene
session lifetime prevents reused scene identifiers from accepting old results.
The generation and surface semantics belong to
[live-engine-sync.md](./live-engine-sync.md#82-surface-v01-behavior). Current
asset failures reach the editor through the request's failure callback, which
publishes them; the native trace logs them at verbose level only. They do not
change the managed queue-acceptance contract or roll back authored edits.

A new session holds its loads back until project content is first resumed, and
while content is suspended: before that, only the engine content is mounted, so
every project path would fail as unresolved. Resuming reloads what the mounted
content resolves and starts every held request it cannot resolve, so that
request reports its own failure instead of staying pending.

### ED-M04 Inspector-Driven Sync Semantics

ED-M04 adds **no new public surface** to `IEngineService`. It pins the exact
preconditions that the live-sync adapter
([live-engine-sync.md](./live-engine-sync.md)) consumes before invoking
`OxygenWorld` operations.

#### 12.1 Runtime readiness contract

Before the scene preview projects a change into the engine, the adapter MUST
observe **all** of:

| Precondition                                                              | Source                                                       | Failure classification                                                       |
| ------------------------------------------------------------------------- | ------------------------------------------------------------ | ---------------------------------------------------------------------------- |
| `IEngineService.State == Running`                                         | `EngineService.State`                                        | `SyncOutcome.SkippedNotRunning`, code `OXE.LIVESYNC.NotRunning`.             |
| Managed world capability is available for the matching run/scene lifetime | `IEngineService.WorldCommands` target contract in section 18 | Unavailable/stale target result; no concrete facade access from the feature. |
| `IEngineService.State != Faulted`                                         | `EngineService.State`                                        | `SyncOutcome.SkippedNotRunning`, code `OXE.LIVESYNC.RuntimeFaulted`.         |
| Scope cancellation token not cancelled                                    | command-supplied `CancellationToken`                         | `SyncOutcome.Failed`, code `OXE.LIVESYNC.Cancelled`.                         |

The adapter performs these checks **without** taking any runtime lock other than
reading managed state/capability availability. The Runtime adapter rechecks
run/target identity before native dispatch. The feature never blocks waiting for
`Running`, and nothing polls the engine state: the scene preview shows the open
scene document when the engine enters `Running` (`IEngineService.StateChanged`).

#### 12.2 Inspector-side rules

1. Inspector view-models and command services MUST NOT call
   `IEngineService.StartAsync` / `StopAsync` / `RestartAsync`. Engine lifecycle
   stays owned by LivePreview's `PreviewSession`.
2. Inspector commands do not own lifecycle subscriptions. The scene sync
   orchestrator owns visibly pending work and revision-aware reconnect under
   property-pipeline section 11. Full current-scene sync supersedes older queued
   values; stale document lifetimes never replay into a later scene.
3. Inspector commands MUST treat any thrown exception from the scene preview as
   `SyncOutcome.Failed` and continue. They MUST NOT re-throw to the UI.

#### 12.3 What "Accepted" means

`SyncOutcome.Accepted` means the engine boundary accepted the call. It does NOT
imply:

- a frame has been presented,
- the cooked geometry/material was resolved,
- the change is visible in the active view.

ED-M04 does not introduce a managed presented-frame completion contract. Visual
confirmation remains a manual validation step.

#### 12.4 Runtime setting writes

Inspector-adjacent runtime setting controls (target FPS, engine logging
verbosity) continue to use `Runtime.Settings.Apply` and the `Settings` failure
domain — unchanged from ED-M02. These do not flow through the sync adapter and
do not produce `OXE.LIVESYNC.*` codes.

## 13. Operation Results And Diagnostics

ED-M02 operation kinds:

- `Runtime.Start`.
- `Runtime.Settings.Apply`.
- `Runtime.Surface.Attach`.
- `Runtime.Surface.Resize`.
- `Runtime.View.Create`.
- `Runtime.View.Destroy`.
- `Runtime.View.SetCameraPreset`.
- `Runtime.CookedRoot.Refresh`.

Failure domains:

- `RuntimeDiscovery` for native DLL/path discovery.
- `RuntimeSurface` for surface attach/resize/release.
- `RuntimeView` for engine view create/destroy/preset failures.
- `AssetMount` for missing or failed cooked-root refresh when it affects runtime
  content availability.
- `Settings` for global runtime settings failures.

Minimum ED-M02 rule:

- failures that block visible viewport presentation must produce a visible
  user-facing diagnostic, not only a debug trace.
- non-fatal missing cooked roots may be warning diagnostics.
- invalid-state runtime settings writes produce `Runtime.Settings.Apply` /
  `Settings` diagnostics, with output/log panel presentation and inline
  presentation near the setting when possible.
- surface-limit rejection produces a `RuntimeSurface` diagnostic with reason
  `LimitExceeded`.
- ED-M02 only specifies that `Runtime.CookedRoot.Refresh` runs after `Running`,
  that missing/unmountable roots produce `AssetMount` warnings, and that the
  workspace remains usable. Cooked-index layout, validation, and refresh after
  cook are owned by `content-pipeline.md` in ED-M07.
- teardown failures may be log-only when the UI surface is already being
  destroyed, but must be visible in output/log diagnostics.

## 14. Dependency Rules

Allowed:

- `Oxygen.Editor.LivePreview` is the only domain module that depends on
  `Oxygen.Editor.Runtime` and `Oxygen.Interop`; viewport UI depends on
  `Oxygen.Editor.Runtime` for surface and view leases.
- `Oxygen.Editor.Runtime` depends on `Oxygen.Editor.Interop`.
- `Oxygen.Editor.Runtime` depends on DroidNet hosting/settings abstractions.
- The surface attach entry point may accept a `SwapChainPanel` passed by the
  WinUI viewport host; runtime contracts otherwise do not depend on feature UI
  modules.

Forbidden:

- Project Explorer must not depend on `IEngineService`.
- Feature UI must not call `Oxygen.Editor.Interop` directly for runtime engine
  operations.
- Runtime services must not depend on WorldEditor UI types.
- Runtime services must not own project cook policy.
- Engine view IDs and native handles must not be persisted.
- UI code must not infer success by parsing engine log text.

## 15. Validation Gates

ED-M02 can be validated when:

- normal launch still starts at Project Explorer without initializing or
  starting the engine.
- opening a valid project starts the runtime before workspace cooked-root mount.
- runtime DLL discovery loads native engine DLLs from the engine install runtime
  directory.
- one-pane layout presents the live viewport.
- multi-viewport validation is recorded as deferred, not as an ED-M02 gate.
- resizing panes/windows does not leave stale or blank surfaces.
- closing/reopening a scene releases old document surfaces and creates new
  surfaces without surface-limit leakage.
- runtime FPS/logging settings apply, or the UI shows a diagnostic explaining
  why they could not apply.
- an invalid-state or simulated rejected runtime setting write produces a
  visible `Settings` diagnostic.
- surface/view failure paths produce operation-result or output/log diagnostics
  with the affected document/viewport where known.

Tests are useful for state-machine and lease bookkeeping. Final ED-M02 closure
also requires manual visual validation because frame-presented completion is not
yet a managed contract.

## 16. V0.1 Completion Contract

Existing operation completion continues to mean accepted/queued where stated.
ED-M08's development targets provide explicit observed-state/capture completion;
normal runtime commands retain their existing semantics. Callers cannot
reinterpret accepted as presented. Runtime status uses the existing
workspace/viewport pending/failure surface plus operation/output details. No new
diagnostics dashboard is required.

## 17. Native Compatibility And Publication Boundary

ED-M07B implements the ordinary build-compatibility policy in PRD section 9.
Runtime startup checks Interop's recorded SDK dependencies; cooking verifies its
tools and schemas on demand. Missing/mismatched native artifacts disable the
affected capability visibly while Project Explorer and safe authoring/save
remain available. The public managed boundary is loadable without initializing
Interop merely to open the Project Explorer.

SDK data lives under `share/oxygen`: cooking reads `schemas`, and default editor
startup reads `shaders/shaders.bin` from the selected Debug, Release or bundled
installation. Explicit shader-library settings retain their path semantics.

Settings, `IEngineService`, view IDs/configuration and camera choices use
managed contracts. `EngineSession` exposes managed operations and ownership
facts; `NativeEngineSession` owns native config creation, runner/context access
and conversion. Its factory has a managed signature and cannot be inlined into
service construction. Omitted view options retain native defaults, and enum
conversion preserves named meanings at the native boundary.

`Oxygen.Managed.Core.Compatibility` reads SDK metadata recorded by the ordinary
Interop build and verifies the independently resolved runtime inventory. Cooking
captures its producer inventory and checks matching editor/native schemas.
Verification checks configuration and file identities, then returns an owned
artifact lease and portable fingerprint. Windows read handles remain open
through native execution and cleanup, preventing replacement between
verification and use. Failure/cancellation releases acquired ownership. There is
no fixed whole-editor qualification manifest, promotion command or development
probe in the production startup path; managed/UI edits do not require one in
Debug or Release.

ED-M08's opt-in development tools verify the native runner and runtime inputs
using ordinary build dependency identities. The concrete topology is
[standalone validation section 5](../proposals/standalone-runtime-validation/README.md#5-ownership-build-isolation-and-dependency-direction):
`Oxygen.Tools.EditorValidation.Native`, the shared
`Oxygen.Tools.EditorValidation.Capture` module and
`tests/EditorValidation/Oxygen.Editor.Validation.csproj`, referenced only by the
existing UI test host with `OxygenEditorValidation=true`. Native configuration
requires `OXYGEN_BUILD_EDITOR_VALIDATION=ON`. Both default off. Private builds,
matching SDK/Interop and staging live under `artifacts/ed-m08/<Configuration>/`;
normal engine builds continue through their existing build/SDK paths.

The development protocol, exports, hooks, observations and schemas are excluded
from normal Debug/Release references, resources, initializers, binaries,
installations and packages. The exclusion check inspects all of these and proves
zero development dependencies. Producer provenance and runtime identity remain
separate facts. Testing evidence is not a runtime admission manifest, and normal
startup does not discover development tools or require a qualification result.

Publication briefly pauses preview and admits a complete immutable root set. The
runtime retains the accepted selection until replacement succeeds; reader leases
protect old generations. ContentPipeline owns the journal, paths and reclamation
policy. Development standalone validation holds an output read lease. ED-M08's
opt-in test/tool targets observe native state and rendered frames;
validation-only instrumentation is excluded from production build graphs.
Existing accepted/queued responses remain insufficient for presented-frame
proof. The full publication transaction and recovery behavior are in
content-pipeline section 16.

Only one scene is live. Activation establishes document lifetime and current
revision before scene sync; late operations from an earlier activation cannot
change it. Pending edits remain visible until their actual current-state sync
succeeds. These guarantees are qualified in ED-M07A.4 and ED-M07B.2/4, with
standalone rendered evidence in ED-M08.

## 18. Managed World/Input Capabilities And Loop Supervision

### Capability Boundary (#10, ED-M07A.0)

Runtime owns injectable, managed-only `IRuntimeWorldCommands` and
`IRuntimeInputCommands`. IEngineService exposes WorldCommands/InputCommands, not
concrete OxygenWorld/OxygenInput. Port all feature consumers and remove the old
concrete properties in the same change; no forwarding compatibility facade
remains public. Existing direct facade use is migration debt under the prior
contract, not evidence that every old caller violated its accepted design.

World commands cover scene projection, node create/remove/reparent, scalar
property edits, geometry/material identity, scene environment and observed-state
requests. Feature/domain owners build immutable projection requests; Runtime
does not own a second authored scene model. Managed target records carry run ID,
scene/document lifetime, authored node ID, and view generation where relevant.
Input records carry managed key/button/modifier values, physical viewport-pixel
positions/deltas and that view target. WinUI event interpretation stays in the
UI bridge; native enum/struct/facade conversion is internal to Runtime adapters.

Capability responses identify operation/run/target and Accepted, Rejected,
Unavailable, Cancelled or Failed. Accepted remains boundary acceptance; observed
state and captures have their separate ED-M08 completion contract. An
unavailable capability is representable without loading the mixed-mode facade.
The adapter checks run/target lifetime again at dispatch and preserves #5 native
request acceptance, generation invalidation, and mutation-phase application.

Managed substitutes must simulate each outcome without constructing interop
world/input objects. Adapter tests cover key/button/modifier translation,
coordinate units, numeric payloads and identities. Dependency/call-site checks
reject feature facade access and native input DTO construction. Existing narrow
view configuration value types are not permission to expose world/input
behavior.

The managed implementation uses `RuntimeWorldRequest` with immutable
`RuntimeWorldCommand` records and `RuntimeInputRequest` with immutable input
records. `RuntimeSceneTarget` includes project, run, authored scene,
open-document and activation IDs; each full scene projection creates a fresh
activation. `RuntimeViewTarget` includes run, document, viewport, generation and
the process-local view value. The service registers a new generation after
native view creation and invalidates it before destruction. Input callers retain
the target captured at creation.

`RuntimeCommandDispatcher` serializes immediate dispatch with invalidation and
checks targets again after asynchronous acknowledgments. Run termination ends
pending creation waits. `NativeRuntimeCommandTransport` owns both concrete
facades; `RuntimeTransportConversion` owns native input/property DTO conversion.
The feature's WinUI input bridge interprets keys and scales positions/deltas
into physical viewport pixels. Scene sync keeps authoring policy and reduces
managed results to its existing per-operation outcomes. Asynchronous asset
failures retain their native generation and original immutable request. Native
generation validation precedes the Runtime event; the feature rechecks
request/scene/node validity after dispatching to the UI and publishes a LiveSync
operation result. Success is reported only after native application, including
refreshes of the same intent. Current request state retains the native
generation; a newer successful refresh invalidates queued failure feedback.
Runtime operation correlation rejects stale notification delivery; it does not
allocate or accept native load generations.

`IEngineService.ContentStatus` exposes the acknowledged root set and content
revision. Queued synchronous mounts do not establish availability. Replacement
and paused publication remain Updating until native resume completes; failure,
loop exit and shutdown invalidate availability. Shared asset presentation
combines these facts with publication/freshness and current project-scoped asset
outcomes. Native changes update the existing presentation stream without cooking
or reading source files again. Built-in identity stays separate from preview
availability.

### Active Run Observer (#6, ED-M07A.7)

The rebased #3 implementation already makes State read Faulted for a completed
loop task and ends surface waits when that task completes. Retain those
safeguards. `EngineService` installs one observer for each started run, using
the command dispatcher's unique run ID even if the loop completes during
startup. Under the lifecycle gate it distinguishes requested shutdown from
unexpected exit/fault and captures the state transition and original outcome.
`StateChanged` events and `Runtime.Loop` operation results are then delivered in
order outside that gate. UI subscribers marshal to the dispatcher and check the
notification's run identity. An old observer cannot modify a new run or dispose
its ownership.

Shutdown consumes the same captured loop completion before releasing the run, so
an observer waiting for the gate cannot lose its diagnostic. A loop already
completed when shutdown begins remains unexpected. Cancellation after a stop
request is ordinary completion; a non-cancellation exception is still reported.
Notifications preserve the original exception, with its type and details in the
shared operation-result store. Subscriber failure cannot interrupt cleanup or
suppress other state-change subscribers.

Resolve outstanding operation waits against run termination; no synchronous UI
wait or indefinite frame acknowledgment is permitted. Normal stop is not a
fault. Unexpected exit without an exception is still a diagnosed runtime
failure. State notification and diagnostics must occur without waiting for
another State getter or Shutdown call. Direct EngineService tests drive
controlled run tasks through fault, unexpected exit, stop, stop/exit race and
restart. This adds active supervision to #3; it does not repeat or weaken its
cleanup contract.

Current native asset-load failures use #5 request/session/target correlation.
ED-M07A.0 forwards current failures through the managed runtime diagnostic/event
boundary to existing feature result surfaces; superseded failures remain
discarded. This is additional feature-visible reporting over the landed native
mechanism, not a new loader-generation implementation or a change to Accepted
semantics.

## 19. Development-Only Validation Capture Session

Production camera presentation follows the Auto/Fixed authoring policy. Auto
derives effective aspect per target while retaining vertical FOV; Fixed
preserves its authored ratio and complete image using a centred content
rectangle. Add bars after scene exposure/post-processing so they cannot alter
metering. Neither policy permits viewport resizing to mutate saved camera data.
The engine view/composition path owns this ordinary runtime behaviour; editor
and development tools consume it. The opt-in capture records target/content
rectangles and effective projection, and the base fixture explicitly selects
Fixed 16:9.

The entire ED-M08 workflow is development-only. Its managed
`EmbeddedCaptureSession` owns one run/document/activation/view-generation
session inside the existing WinUI test host. Compile-gated delivery hooks close
the real scene-sync scheduling boundary before matching
projection/property/hierarchy/ environment/asset jobs reach
`IRuntimeWorldCommands`. Later jobs stay pending in the existing revision-aware
machinery, while authoring and Undo/Redo continue. Earlier native work drains; a
session control token then projects the verified saved snapshot through the same
production projector and native commands. Fresh activation and native request
generations reject displaced callbacks. The saved projection's resource
completions finish normally before readiness.

Navigation/profile delivery is held only for the captured view. The test host
reports its saved revision and later pending edits; it never claims the captured
preview is current. Layout resize cannot alter the private capture target or
persist camera settings. These hooks and their registration compile only into
the private development build; no hold service or validation command ships.

`Oxygen.Tools.EditorValidation.Capture` binds the real engine instance to an
opaque, generation-checked session. Its engine-thread module observes normal
scene/resource preparation, resets the actual scene/view histories and schedules
completed-view checkpoints. At the final scene target boundary before UI, it
uses Graphics `ReadbackManager` for pixels and the exposure pass's actual GPU
result. It retains texture/buffer/ticket ownership until copy fences and worker
encoding finish. Both embedded and standalone hosts use this module. There is no
duplicate loader, exposure calculation, camera-fitting algorithm or renderer.

The private
[version-1 C ABI](../proposals/standalone-runtime-validation/README.md#86-private-capture-abi-version-1)
uses an exact packed target record, opaque engine/session tokens and an
immutable UTF-8 request path. The development Interop hook maps actual runtime
scene/view lifetimes into the native registry; numeric view IDs alone cannot
select a target. Begin copies its inputs and schedules work. Poll copies bounded
status JSON into caller-owned buffers; native code never calls managed
completion delegates or returns allocator-owned memory. Cancel requests
owner-thread teardown. Release succeeds only after terminal native/GPU/file
drain. The host retains the DLL until every session and engine binding/hook is
released; none of these exports or declarations enters the normal product ABI.

Root/profile identity is the SHA-256 of the exact retained `roots-manifest.json`
and `profile.json` UTF-8 file bytes referenced by the request. Both hosts verify
bytes before parsing and use those same files; they do not reconstruct a
fingerprint by serializing parsed JSON or maintain duplicate inline payloads.

[Standalone sections 8.4-8.5](../proposals/standalone-runtime-validation/README.md#84-saved-revision-embedded-capture-session)
define gate acquisition, checkpoint hooks and release;
[section 10](../proposals/standalone-runtime-validation/README.md#10-process-lifetime-deadlines-and-recovery)
defines cancellation and drain ownership. On release, valid lifetimes receive a
coherent **current** full scene projection before later delivery resumes. Old
scene snapshots and workspace hide masks are not restored over newer intent.
Activation, close, view destruction or run replacement invalidate callbacks and
skip stale restoration. Runtime failure leaves authoring intact and preview
unavailable until normal restart/convergence.

The project admission uses the existing cook coordinator's writer scope, then
output/library readers; no independent validation writer is introduced. It lasts
through native/output cleanup. Once the ordinary project/window-close or
project-replacement decisions accept a transition, the opt-in pre-transition
hook blocks new validation, abandons capture restoration and cancels
admitted/queued validation **before** waiting for coordinator admission. It
awaits the independent CleanupCompletion task, then continues normal
project/runtime teardown. A canceled close dialog leaves validation live;
ordinary same-project cook/mount changes still queue. Project-lifetime
cancellation delivered only after replacement cannot provide this ordering. A
document-only close/activation change invalidates its embedded session without
closing project admission; after capture release, document navigation leaves an
independent standalone child running.

Cleanup and current-state convergence use an independent lifetime, never the
canceled execution token. Bounded wait expiry transfers unresolved handles/tasks
to their drain owner; it does not release ownership. Embedded scene/view
ownership ends before native child launch; published-file/artifact readers
remain owned until child and GPU work drain. Tests cover edit/Undo during
warm-up, async asset completion, resize, late callback, fault, repeated
cancellation, accepted/canceled close, queued mount changes, replacement and
restart races.

Preparation reuses ContentPipeline's destination-parameterized saved-snapshot
core with the acquired read set/document gates. Normal cooking retains its
project `.build/cook` destination; qualification supplies its private
`<EvidenceRoot>/<operation-id>/inputs` directory. The shared core validates
destination containment, no source/published-root overlap and no reparse points,
then performs the same copy/hash/coherency work without reacquiring admission.
It contains no qualification protocol or expected-state logic and creates no
second capture implementation in the runtime adapter.

## 20. Authored Visibility And Editor View Hiding

The
[scene authoring model](../scenes/scene-authoring-model.md#visibility-participation-and-shadow-source-state)
owns canonical Local/Inherit values and migration. The ordinary engine
scene/rendering path owns their effective behavior; this is production behavior,
not qualification instrumentation.

- Preserve each authored Scene Visibility and geometry Cast/Receive Shadows
  source mode. New roots resolve Shown/On/On; new children inherit. Resolve
  local overrides through native flags without an extra ancestor-pruning gate
  only for lights.
- Effective Hidden suppresses that node's geometry, caster contribution and
  lights. A locally Shown child remains independently eligible. Light Affects
  Scene maps `affects_world`; Off removes illumination/atmospheric contribution
  without rewriting intensity, colour, visibility or stored role assignment.
- Light Cast Shadows requests shadowed illumination. Geometry Cast Shadows
  controls occluders. Geometry Receive Shadows requires a shader-consumed value
  that disables direct-light shadow attenuation while preserving direct
  lighting, ambient occlusion and the surface's own casting. Qualify every
  supported surface path; a CPU observation alone is insufficient.
- Effective flag and hierarchy changes invalidate directional-light membership
  and affected environment/capture products before use. Resolver invalidation
  includes changes made by `Scene::Update`; a previously populated cache cannot
  retain stale visibility or hierarchy membership.
- Hidden camera nodes remain usable for explicit camera selection. Do not
  reinterpret runtime-loaded state as authored activation or stop component
  processing through a visibility flag.

Editor-only Hide is a separate **main-view representation mask**, correlated to
the current project/document/view lifetime. It hides geometry, shadows and
viewport picking (plus descendants) in the editing view; the transform gizmo
still renders when the node is selected and the node stays in the scene graph.
It drops the node's geometry, depth and cast shadows from editing views only;
capture, game and validation views are unaffected. Keep its per-user/project
workspace state outside authored assets. Preserve individual child hide choices
across parent hide/show; Show All clears the view overrides. Do not route this
feature through authored `SetVisibility`. The eye toggle records an undo step
and never dirties the document or requests cooking.

The mask is not built below the editor yet: the eye keeps its state, and the
viewports draw the object. When the mask changes, the editor sends the IDs of
the hidden nodes with a revision, through the Runtime port
(`RuntimeSetEditingViewHiddenNodes`,
`IRuntimeWorldCommands.SupportsEditingViewMask`) and Interop
(`OxygenWorld::SetEditingViewHiddenNodes`,
`EditorModule::SetEditingViewHiddenNodes`), which queues it with the world
commands. `OnPublishViews` resolves the IDs through `NodeRegistry` into the
snapshot of the scene's editing views, and keeps an ID that it cannot resolve
yet. A gap in `IRuntimeWorldCommands` is closed at the port, never by casting to
a concrete runtime type. The mask is independent of Lock and of runtime
visibility.

Visible off-screen casters remain eligible for shadows. Authored Hidden cannot
cast shadows; editor-only Hide retains eligibility. Blended shadow casting and
authored Shadows Only/Hidden Shadow modes are excluded from V0.1. Controlled
qualification targets use canonical authored visibility without workspace hide
masks; capture release preserves the current valid editing-view mask.

The per-light atmospheric assignment is None/Primary/Secondary, retaining
existing native names. Both sources must illuminate and shadow, including
Secondary alone; no automatic promotion or competing scene Sun pointer is used.
The celestial contract defines two contributors and analytic disks for V0.1;
sky-only authoring and lunar surface/phase/orbit features remain post-V0.1
scope.
