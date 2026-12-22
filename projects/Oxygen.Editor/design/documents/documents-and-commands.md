# Documents And Commands LLD

Status: `review`

## 1. Purpose

Define the ED-M03 document lifecycle and command foundation for scene authoring:
open/activate/save, dirty state, undo/redo, shared selection, operation results,
and the rule that user-facing mutations enter through a document command surface
instead of directly changing scene state from view models.

This LLD does not define every component inspector. ED-M03 creates the command
and document rails that ED-M04 component editors must use.

## 2. PRD Traceability

| ID            | Coverage                                                                                                                             |
| ------------- | ------------------------------------------------------------------------------------------------------------------------------------ |
| `REQ-004`     | Scene documents can be opened, activated, edited, saved, closed, and reopened.                                                       |
| `REQ-005`     | Partial: ED-M03 establishes command rails for component-bearing node creation; full component add/remove/edit inspectors are ED-M04. |
| `REQ-006`     | Dirty state follows successful authoring commands and save results.                                                                  |
| `REQ-007`     | ED-M03-supported scene data saves and reopens.                                                                                       |
| `REQ-008`     | ED-M03-supported mutations request live sync when the embedded engine is available.                                                  |
| `REQ-009`     | Partial: ED-M03 creates supported primitive/light nodes through commands; production component completion continues in ED-M04.       |
| `REQ-022`     | Save/command failures produce visible operation results.                                                                             |
| `REQ-024`     | Diagnostics identify document, authoring, and sync failure domains.                                                                  |
| `SUCCESS-002` | Supported scene edits survive save/reopen.                                                                                           |

## 3. Architecture Links

- `ARCHITECTURE.md`: document lifecycle, command path, live-sync boundary,
  diagnostics, dependency direction.
- `DESIGN.md`: cross-LLD workflow chains and selection model ownership.
- `PROJECT_LAYOUT.md`: `Oxygen.Editor.Documents`, `Oxygen.Editor.WorldEditor`,
  `Oxygen.Editor.World`, and feature editor boundaries.
- `scene-authoring-model.md`: scene graph data and mutation invariants.
- `scene-explorer.md`: hierarchy UI consuming this command and selection model.
- `diagnostics-operation-results.md`: operation-result contract.

## 4. Current Baseline

Useful existing pieces:

- `Documents` and `Oxygen.Editor.Documents` provide generic document metadata,
  document service events, and editor document service tests.
- Each window's `IDocumentArea` opens documents, replacing the window's scene
  when a scene opens, and selects an already-open document. The editors belong
  to the project session's `IDocumentService`.
- The Shell's `DocumentAreaViewModel` resolves the active editor view and
  deactivates the leaving editor's view during document switches. It makes one
  view per editor and shows that view again whenever its document becomes
  active; when a document's tab closes or moves to another window
  (`IDocumentArea.DocumentsChanged`), its view is released once it no longer
  shows.
- `SceneEditorViewModel` implements `IAsyncSaveable`, tracks document metadata,
  updates dirty state from the undo stack, and saves through its scene document,
  of the Scenes module's document kind.
- `DroidNet.TimeMachine.UndoRedo` / `HistoryKeeper` already back scene explorer
  and inspector undo stacks.
- Scene explorer selection is published through messenger messages:
  `SceneNodeSelectionChangedMessage` and `SceneNodeSelectionRequestMessage`.
- Scene explorer operations use `SceneDocumentCommandService`, which drives
  `SceneMutator` and `SceneOrganizer` and requests `ISceneEngineSync`.
  `SceneExplorerService` was retired as a second mutation surface (Explorer plan
  D-a / C39); `RenameItemAsync` and the per-kind delete copies went with it.

Brownfield gaps:

- Command boundaries are inconsistent: scene explorer, inspector, quick-add,
  component add/remove, and save paths use different direct mutation and
  messenger patterns.
- `SceneEditorViewModel.AddPrimitive` is a placeholder; `AddLight` directly
  mutates scene state, calls live sync, and marks dirty without a command
  contract.
- Inspector transform/geometry/component edits record undo and call live sync
  directly from inspector view models.
- Scene explorer undo records inverse delegates, but command result, dirty-state
  update, validation invalidation, and live-sync failure handling are not
  centralized.

## 5. Target Design

ED-M03 introduces `ISceneDocumentCommandService` inside WorldEditor. UI surfaces
request commands through this service; commands coordinate:

```text
User action
  -> scene document command service
  -> validate request
  -> mutate scene authoring model
  -> record undo/redo
  -> update selection if needed
  -> mark document dirty
  -> request live sync when supported
  -> publish operation result on failure/partial success
```

The implementation may use the existing `HistoryKeeper` underneath. The target
contract is not "every command is a new class"; it is that every supported
mutation has one command-shaped entry point with consistent side effects.
Undo/redo entries for ED-M03-supported scene and explorer mutations are recorded
only by this command service; view models must stop writing direct
`History.AddChange` entries for those paths.

## 6. Ownership

| Owner                                  | Responsibility                                                                                                                                    |
| -------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------- |
| `Oxygen.Editor.Documents`              | Generic document metadata/service lifecycle and events; no ED-M03 changes are expected unless generic document tests reveal a gap.                |
| `Oxygen.Editor.WorldEditor`            | Scene document command service, scene document selection service, command orchestration, dirty-state wiring, save workflow, hierarchy command UX. |
| `Oxygen.Editor.World`                  | Scene graph and component domain objects, serialization DTOs, domain invariants.                                                                  |
| `SceneDocumentCommandService` partials | Hierarchy command implementation for create/delete/rename/reparent/folder layout, plus clipboard and native-sync outcomes.                        |
| `ISceneEngineSync`                     | Live sync adapter consumed by commands; it does not own authoring state.                                                                          |
| Inspector view models                  | ED-M04 command consumers; in ED-M03 they remain brownfield except where needed for selection/dirty/save reliability.                              |

## 7. Data Contracts

### Scene Document Context

Workspace-scoped context for an open scene document:

- document ID.
- scene ID/name.
- scene authoring model reference.
- document metadata.
- command history key.
- selection state key.
- save state.

The context references the scene model; it must not duplicate scene graph data.

### Scene Document Command Request

Minimum fields:

- `CommandId`: stable operation kind, e.g. `Scene.Node.Create`.
- `DocumentId`.
- command-specific payload.
- optional expected selection/revision facts for stale UI detection.
- cancellation token where the workflow is async.

### Scene Document Command Result

Minimum fields:

- success/failure/cancelled state.
- affected scope: document, scene, node/component IDs where known.
- undo label/change handle when an undo entry was produced.
- live-sync result when sync was attempted.
- operation result ID when a visible result was published.

### Selection State

Document-scoped selection model, owned by one document-scoped service
(`ISceneSelectionService` in WorldEditor) as the single authority:

- row-kind context: `Empty`, `Scene` (root row), `Node`, `Folder` or `Mixed`.
- ordered selected scene-node IDs and ordered selected explorer-folder IDs.
- explicit primary identity: a primary node ID or primary folder ID — the row
  the user last explicitly activated, never inferred from row order.
- selection source (`SceneExplorer`, `Command`, `Reconcile`, `Clear`, later
  `Viewport`) carried with every change notification.

Published contexts are immutable snapshots: the service does not retain writable
caller-owned identity collections. Scoped Inspector messages carry the document
ID and the stored snapshot; a queued message for an inactive document or a
superseded snapshot cannot change the Inspector.

Selection is identity-based. UI adapters may hold object references, but shared
selection state is ID based so it survives tree rebuilds. IDs whose rows are not
currently realized remain authoritative: they re-attach to their replacement
rows after a rebuild, scene switch or row insertion, instead of being dropped
because a projection happened not to show them.

Writers publish the whole classified context in one write. Every store change
raises `SelectionChanged(documentId, context, source)`; consumers (Explorer
rows, Inspector routing, later the viewport) reconcile from that notification
and forward the stored context rather than reconstructing it. A node-only view
of the selection is a projection for node consumers (gizmo, picking), not a
replacement for the context.

Folder-only and mixed batches present a grouping summary; consumers must not
reduce them to their node subset and present that as a component edit. The scene
root row is exclusive: it never shares a selection with node or folder rows, and
it never participates in range or select-all selection.

The primary selected row is the last explicitly activated row. If a tree rebuild
removes it, the selection service falls back to the first surviving node ID in
the previous stable order, then the first surviving folder ID if no node
survives. Reconciliation prunes deleted nodes and folders, preserves a surviving
folder primary, and retains the existing snapshot when nothing changes. An
unresolved node selection remains a node selection: the Inspector shows an
unavailable-selection notice rather than exposing scene-environment edits.

Selection changes are not scene mutations. They do not mark the document dirty,
do not create undo/redo entries, and do not publish operation results on the
success path. Revealing a collapsed row for selection expands its ancestors as
transient view state and never writes authored expansion. Stale/no-such-node
selection requests may publish a scoped `SceneAuthoring` diagnostic.

## 8. Commands, Services, Or Adapters

`ISceneDocumentCommandService` is the ED-M03 authoring command contract,
consumed by the scene editor and the scene explorer. It lives in
`projects/Oxygen.Editor.WorldEditor/src/Documents/Commands/` and **is** the
source of truth for the method list: this section records the command families
and the invariants they share, not a mirrored signature index. Each method takes
a `SceneDocumentCommandContext` plus a typed edit or an identity list, and
returns `SceneCommandResult` — or `SceneValueCommandResult<T>` where the caller
needs the entity the command created.

Normative invariants for every command below:

- **Single mutation authority.** Every authoring change to a scene document goes
  through this service. UI adapters call commands; they never mutate the scene
  graph, the explorer layout or native state directly. The retired
  `SceneExplorerService` was a second, history-less mutation surface, and its
  removal is part of this contract.
- **Identity-based targeting.** Commands address entities by authored `Guid`,
  never by a UI row, an index or a captured node reference, so a tree rebuild
  between request and execution cannot aim a mutation at the wrong entity.
- **Whole-batch prevalidation.** An id batch is validated before anything
  changes; a stale or ineligible target fails the whole batch with a visible
  result and no partial mutation is committed.
- **One undo step per batch.** A batch records one history entry, so one Ctrl+Z
  reverts one user intent rather than half of it.
- **Synchronous dirty and revision advance.** Success marks the document dirty
  and advances its change version before the call returns, so an immediate save
  sees the edit. The one ratified exception is the editor-view Hide toggle: it
  records an undo step and never dirties the document, because the user expects
  Ctrl+Z to reach an accidental hide while saved content, cook demand and source
  hashes must stay untouched (D8, R4).
- **Visible failure.** A refused or failed command publishes an operation result
  with a stable diagnostic code and a user-facing message. Logging a failure
  alone is a defect: an editor that hides its own errors acts as though nothing
  happened.

Command families. `SceneOperationKinds` in
`Oxygen.Managed.Core/src/Diagnostics/` is authoritative for operation kinds, and
the interface's XMLDoc is authoritative for each method's contract:

| Family                       | Methods                                                                                                                                                                                                                               | Operation kinds                                                                                                                                                        |
| ---------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Node lifecycle               | `CreateNodeAsync`, `CreatePrimitiveAsync`, `CreateLightAsync`, `RenameNodeAsync`, `DeleteNodesAsync`, `ReparentNodesAsync`, `DuplicateNodesAsync`, `DuplicateNodesFromDataAsync`                                                      | `Scene.Node.Create`, `.CreatePrimitive`, `.CreateLight`, `.Rename`, `.Delete`, `.Reparent`, `.Duplicate`                                                               |
| Explorer layout              | `CreateFolderAsync`, `RenameFolderAsync`, `DeleteFolderAsync`, `MoveNodesToFolderAsync`, `RemoveNodesFromFolderAsync`, `MoveFolderToParentAsync`, `ReorderNodesAsync`                                                                 | `Scene.ExplorerFolder.Create`, `.Rename`, `.Delete`, `Scene.ExplorerLayout.MoveNode`                                                                                   |
| Component and property edits | `EditTransformAsync`, `EditGeometryAsync`, `EditSurfaceMaterialAsync`, `EditPerspectiveCameraAsync`, `EditDirectionalLightAsync`, `AddComponentAsync`, `RemoveComponentAsync`, `EditPropertiesAsync`, `EditPropertiesForTargetsAsync` | `Scene.Component.EditTransform`, `.EditGeometry`, `.EditSurfaceMaterial`, `.EditCamera`, `.EditLight`, `.Add`, `.Remove`                                               |
| Environment                  | `EditSceneEnvironmentAsync`, `EditSceneEnvironmentPropertiesAsync`                                                                                                                                                                    | `Scene.Environment.Edit`                                                                                                                                               |
| Scene document               | `SaveSceneAsync`, `SaveSceneCopyAsync`, `RenameSceneAsync`, `ReloadSceneAsync`, `CompleteEditSessionsAsync`, `AcquireCookReadAsync`                                                                                                   | `Scene.Save`, `Scene.Rename`, `Scene.Reload`                                                                                                                           |
| Editor view state            | `SetEditorHiddenAsync`                                                                                                                                                                                                                | `Scene.Node.SetEditorHidden` — recorded here because it is the ratified history-without-dirty exception; the hidden set itself is workspace state, never scene content |
| Mixed selection              | `DeleteItemsAsync`                                                                                                                                                                                                                    | `Scene.Node.Delete` or `Scene.ExplorerFolder.Delete`, chosen per target row kind                                                                                       |

Two more kinds exist in the vocabulary without a command-service method of their
own: `Scene.Mutation` labels deferred native world mutations on the live-sync
path, and the batch/delete entry point reuses the node and folder kinds above.

There is deliberately **no** one-to-one method-to-kind mapping.
`DeleteItemsAsync` dispatches two kinds from the row kind of each target, and
four layout methods share `Scene.ExplorerLayout.MoveNode`. An earlier revision
of this section listed method names that no implementation ever had and claimed
the one-to-one relation; both are dropped here.

`ISceneSelectionService` is a separate document-scoped service for selection
state. It is not an undoable command service.

`RenameSceneAsync` coordinates a saved scene-asset rename with the authoring
lifetime, save gate, document title, source/cook notifications and history. Its
Projects-owned `RenameSceneAssetAsync` operation is reusable by future asset
rename consumers; Content Explorer rename and Save As are not wired to it yet.
Rename preserves authored identity and pre-existing/newer dirty edits instead of
saving the live graph. A clean document remains clean because the rename itself
is already persisted. Undo/Redo call the same persistence operation and repair
project-local scene Extra Assets paths in both saved and live state. An
unapplied replay failure preserves the history step for retry; this does not
claim rollback of partially applied generic history batches.

Scene rename also relocates the open document's cook registration atomically,
retaining its document ID and read callback. A read waiting for the old path
releases its acquired lease and cancels if the owner has moved. Metadata/source
registration is refreshed before automatic work is queued; automatic requests
for the previous path are retired and cancelled. Undo/Redo use the same path
transition, including when a restored source has a previously seen saved hash.

Native scene filenames use the descriptor identifier rules (for example,
`Small Scene.oscene.json` produces `Small_Scene.oscene`); cook ownership retains
the authored URI separately from that normalized output. Cooking after a rename
reconstructs the affected owned root without the missing scene source and
preserves its other source-owned assets. Unknown assets or auxiliary files block
reconstruction rather than being silently discarded. Retained publication
generations remain under lease-safe maintenance; retirement removes the old
scene from the selected output.

Document-title changes update the rendered tab header as well as its metadata.
Reactivating an already-current scene projection republishes readiness without
rebuilding it, allowing the newly activated editor to recreate its viewport.

Layout and deletion semantics, as ratified by the owner:

- Explorer folders are grouping constructs. `Scene.ExplorerFolder.Delete`
  promotes the contained entries in place; it never deletes a node and never
  changes scene-graph parentage or transforms.
- `Scene.Node.Delete` deletes each target's subtree, as in the scene graph.
- Grouping nodes **into** a folder is not a promise that parenting never
  changes: when the folder's scene scope differs from a node's current scene
  parent, the command reparents the node with the ratified preserve-local policy
  and then applies the layout grouping.

Adapters:

- Scene explorer calls hierarchy commands instead of mutating scene graph
  directly.
- Quick-add calls create commands instead of direct scene mutation. The V0.1
  menu offers ten primitive shapes and directional, point and spot lights, and
  every entry maps to a kind in the table above; an unsupported kind fails as a
  visible create failure rather than a thrown switch arm.
- Inspector mutation remains brownfield unless ED-M03 touches it; any touched
  path must move to the command surface.
- Live sync is requested by commands after authoring state changes. A sync
  failure does not roll back the authoring command in ED-M03; it produces a
  visible/diagnostic result and leaves the document dirty state accurate.

## 9. UI Surfaces

ED-M03 surfaces:

- document tabs/host: active document, dirty marker, save command.
- scene editor quick-add menu: primitive/light creation through commands.
- scene explorer: hierarchy create/delete/rename/reparent and selection.
- inspector: consumes shared selection; no longer owns the selection source of
  truth.
- output/log/result surfaces: command/save/sync failures.

## 10. Persistence And Round Trip

### Saving While Editing

A successful save acknowledges the revision captured with its immutable source
snapshot. It does not clear newer edits or replace current authoring state.
Ordinary save reports "Saved; newer changes remain unsaved" when appropriate;
save-and-close additionally requires that no newer revision remains dirty.

Scene commands record authoring changes before live synchronization awaits,
including changes to an already-dirty document and undo/redo. Multi-node
property application updates all model targets synchronously before pushing
engine work. Scene Explorer services emit their authoring-change notification
before live sync; deletion updates scene graph and explorer layout before
synchronization. Transform previews retain their existing commit/cancel
semantics.

Scene saves are serialized per scene across command-service instances. Snapshot
capture serializes the graph, environment, and explorer layout into an owned
JSON string before resolving storage folders or awaiting writes. Project-level
writes are also serialized per destination. Successful completion advances only
the captured saved version; failure preserves authoring state and the previous
saved version. Save gates for destinations are removed after all users finish.

See [issue #4 implementation plan](../../plan/issue-004-save-revisions.md) for
the deterministic storage-gated validation scenarios.

### Unsaved Document Closure

The Shell's `DocumentTabs` prepares closure before removing tabs or raising
`DocumentClosed`. Its asynchronous `DocumentClosing` vetoes apply to both
individual closes and every document in a window's close. Scene replacement uses
this same path with `force: false`.

Each window's `DocumentCloseCoordinator`, which the window's document service
registers with the tabs, owns editor close preparation and the
`IDocumentCloseParticipant` editors. Participants drain pending saves and edits,
expose save success, and close only after an explicit decision. View-model
disposal releases resources; it does not authorize discard.

The Shell's `DocumentClosePrompt` asks one question for a tab, a window and a
project replacement alike: _Save changes to 2 documents?_ with Save, Don't Save
and Cancel. Each document is listed with its asset; when there are several, a
check box chooses which ones Save saves, and the others are discarded.

Selected saves run while the dialog remains open. Failed saves show a
per-document message and publish an operation result. Retry preserves already
successful saves; Cancel preserves all open documents, unsaved authoring state,
history, selection, and active context. Successful saves are not rolled back by
Cancel. No unchecked document is discarded while any selected save is failing.

The Shell's `WindowDocumentsClose` prepares all documents of its window as the
first participant of the window's close, which the Shell's `CloseAndExit` runs
during Aura's cancelable `WindowClosing` event. Aura awaits the handler before
running completion callbacks: approval commits the document transaction; a veto
disposes preparation without closing documents. Duplicate close requests cannot
bypass a pending decision. Document opening, detaching, and activation are
rejected while the window's close transaction is pending. Edits detected during
a selected save remain dirty and prevent that close from proceeding.

Automated coverage exercises cancellation and scene replacement through the real
document service, selected workspace saves and discards, late vetoes,
overlapping requests, material save I/O failure/retry and disposal, and native
window/dialog asynchronous behavior. Full editor workflow validation remains a
separate gate.

### Scene Round Trip

`Scene.Save` persists supported scene graph state through the existing scene
serializer path. ED-M03 must prove:

- create/rename/delete/reparent survives save/reopen.
- primitive and light nodes created through ED-M03 commands survive save/reopen.
- dirty state clears only when the current committed revision is successfully
  saved.
- failed save leaves dirty state set.

Scene persistence reports the saved source revision, not a cooked result.
Successful Save notifies the existing content coordinator, which schedules
incremental cooking of that revision under the cooking workflow contract. The
persistence operation does not perform or await an implicit native cook; cooking
progress/failure remains a separate ContentPipeline outcome.

## 11. Live Sync / Cook / Runtime Behavior

Commands may request live sync through `ISceneEngineSync`. They must not call
native interop directly.

Every required V0.1 authored change participates in coherent live delivery:
hierarchy, components, all surfaces, Local/Inherit flags, Auto/Fixed cameras,
atmospheric assignment and environment fields. Source authoring remains
available while runtime is unavailable; delivery is visibly pending and
converges on the current scene when available. Accepted/queued operations are
not presented-frame proof; development qualification observes actual native
state and frame output.

## 12. Operation Results And Diagnostics

Operation kinds:

| Operation Kind                  | Failure Domain                |
| ------------------------------- | ----------------------------- |
| `Scene.Node.Create`             | `SceneAuthoring` / `LiveSync` |
| `Scene.Node.CreatePrimitive`    | `SceneAuthoring` / `LiveSync` |
| `Scene.Node.CreateLight`        | `SceneAuthoring` / `LiveSync` |
| `Scene.Node.Rename`             | `SceneAuthoring`              |
| `Scene.Node.Delete`             | `SceneAuthoring` / `LiveSync` |
| `Scene.Node.Reparent`           | `SceneAuthoring` / `LiveSync` |
| `Scene.ExplorerFolder.Create`   | `SceneAuthoring`              |
| `Scene.ExplorerFolder.Rename`   | `SceneAuthoring`              |
| `Scene.ExplorerFolder.Delete`   | `SceneAuthoring`              |
| `Scene.ExplorerLayout.MoveNode` | `SceneAuthoring`              |
| `Scene.Save`                    | `Document`                    |

Command failures must publish an operation result when triggered by direct user
action. Async live-sync failures after a successful command are reported as
partial success or warning, not hidden in logs.

## 13. Dependency Rules

Allowed:

- WorldEditor command services depend on `Oxygen.Editor.World`,
  `Oxygen.Editor.Documents`, diagnostics contracts, and runtime sync services.
- Scene explorer and inspector depend on the WorldEditor command/selection
  surface.
- World domain exposes synchronous model methods and serialization.

Forbidden:

- `Oxygen.Editor.World` must not depend on WorldEditor, runtime, routing, or UI.
- Generic document contracts must not depend on WorldEditor.
- UI view models must not invoke `Oxygen.Editor.Interop` behavior directly:
  engine, surface, view, or native runtime calls must go through runtime/sync
  services. Existing managed value-type references from interop are brownfield
  and are not expanded by ED-M03.
- Feature UI must not bypass commands for any ED-M03-supported mutation.
- Save success must not be inferred from cook success.

## 14. Validation Gates

ED-M03 documents/commands are complete when:

- opening a project opens/restores a scene document and selection starts empty.
- create primitive and directional light produce scene nodes through commands.
- rename, delete, and reparent update the hierarchy, dirty state, undo stack,
  and persisted scene data.
- undo/redo restores authoring state for create/delete/rename/reparent.
- selection changes in scene explorer are reflected by inspector consumers.
- folder/layout operations are command-shaped, layout-only, dirty tracked, and
  save/reopen where current explorer layout persistence supports them.
- save acknowledges its captured revision; newer changes remain dirty.
- save/reopen preserves ED-M03-supported hierarchy and created nodes.
- command/save/sync failure paths produce operation results or output/log
  diagnostics with document/node scope where known.

## 15. Open Issues

- Cross-document commands are out of ED-M03.
- Cross-document selection and cross-document undo are out of ED-M03; selection
  and history are isolated per scene document.
- Command batching for sliders/text fields is ED-M04.
- Current field diagnostics are keyed by document lifetime, target/PropertyId
  and revision; newer successful edits replace resolved current errors and
  revalidate affected near/far and sun/reference dependents. ED-M07A.3
  implements this mechanism; ED-M08.4–M08.6 tools consume it without another
  validation model.

## 16. V0.1 Authoring Integrity Qualification

ED-M07A owns proof of this cross-cutting contract; previous ED-M03 validation
remains evidence for its original scope. Material documents obey the same rules
through their own persistence owner. The issue-fix implementation may supply
parts of this behavior; its completion does not automatically validate ED-M07A.

- Authoring and saved revisions are distinct. Every committed change, undo/redo,
  and persisted explorer-layout edit advances authoring revision synchronously
  with the mutation, before asynchronous sync. Saving an already-dirty document
  must not suppress later revision increments.
- Save finishes/cancels a pending gesture, waits for the document/destination
  save gate, then captures owned serialized bytes and revision before I/O
  awaits. Snapshot capture covers all nested state. Queued saves capture when
  they gain the gate; writes cannot finish out of order or acknowledge a
  reopened lifetime.
- A successful write acknowledges only its captured revision. If newer edits
  exist, report Saved; newer changes remain unsaved. Preserve current model,
  selection and history. Save-and-close requires the current revision to be
  saved.
- Save uses a same-directory temporary file, flushes completed bytes, and
  atomically replaces the destination while retaining the previous valid file
  until commit is established. Failures/interrupted writes preserve a valid
  prior saved file and the current authoring state; incomplete temporary files
  are never loaded as authored data. New-file creation never overwrites an
  existing asset.
- V0.1 is single-writer per project/document destination. A second editor writer
  is rejected through an owned project/write lease. Before replacement compare
  disk identity/content hash with the opened/last-saved baseline under write
  coordination. Changed or inaccessible files produce Document.Conflict rather
  than overwrite. External tools must not race writes to open authoring files;
  collaborative simultaneous authoring and forced overwrite are unsupported.
- Conflict UI offers Reload from disk (through explicit unsaved-discard
  confirmation), Save Copy to a new normal authored target, or Cancel/keep
  edits. Save Copy creates a distinct asset identity and does not silently
  redirect existing scene references. Never overwrite the externally changed
  source.
- Crash recovery is explicitly limited to the last successful Save. There is no
  autosave timer or unsaved recovery snapshot feature in V0.1. This limitation
  does not excuse corruption of a previously saved file by a failed later save.

ED-M07A gates use deterministic storage coordination: capture A, edit B,
complete A; queue another save; fail before/after temporary-file flush; replace
externally; close/reopen the document; cancel a close with unsaved newer edits.
Inspect actual persisted bytes, revisions, dirty state, identity and history for
both scene and material paths. Repeat with already-dirty documents, undo/redo
and layout changes. Process interruption tests prove reopening finds the last
valid saved source.
