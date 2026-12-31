# Scene Explorer

- **Purpose:** How the hierarchy of a scene is shown and edited.
- **Status:** Partly built.
- **Reviewed:** Not yet

## 1. Purpose

Define the scene hierarchy UI: hierarchy projection, shared selection, node
create/delete/rename/reparent UX, folder/layout-only behavior, drag/drop,
undo/redo expectations, dirty state, and command/result integration.

The scene explorer is not the scene graph owner. It is the primary hierarchy UI
for the active scene document.

## 2. PRD Traceability

| ID        | Coverage                                                                          |
| --------- | --------------------------------------------------------------------------------- |
| `REQ-004` | Scene document hierarchy is visible and usable.                                   |
| `REQ-006` | Hierarchy commands update dirty state.                                            |
| `REQ-007` | Hierarchy changes save and reopen through the scene document.                     |
| `REQ-008` | Hierarchy commands request live sync through the command pipeline when supported. |
| `REQ-022` | Hierarchy command failures are visible operation results.                         |
| `REQ-024` | Hierarchy diagnostics identify scene authoring vs. live-sync failure.             |

## 3. Architecture Links

- `ARCHITECTURE.md`: workspace UI surfaces, command path, diagnostics, runtime
  boundary.
- `editor-workflows.md`: scene explorer LLD ownership and cross-LLD selection
  model.
- `documents-and-commands.md`: shared command and selection contract.
- `scene-authoring-model.md`: scene graph and explorer layout data.
- `diagnostics-operation-results.md`: result/failure-domain vocabulary.

## 4. Built On

- `SceneExplorerViewModel` derives from `DynamicTreeViewModel` and follows the
  open scene. `SceneExplorerProjection` decides which rows are shown.
- `SceneAuthoring` is the only way to change a scene. It runs edit records,
  keeps the history and the dirty state, and asks for live sync. Nothing may add
  a second way.
- `ISceneSelectionService` owns the selection, by identity.
- `ISceneNodeClipboard` belongs to the project session.

## 5. Target Design

The flow of an edit:

```text
Document activated
  -> load scene adapter tree
  -> reconcile explorer layout
  -> publish empty/current selection
  -> user action
  -> SceneAuthoring
  -> scene edits
  -> dirty + undo + sync + result
  -> rebuild/reconcile tree without losing selection where possible
```

## 6. Ownership

| Owner                                       | Responsibility                                                         |
| ------------------------------------------- | ---------------------------------------------------------------------- |
| `SceneExplorerViewModel`                    | UI state, tree projection, command invocation, selection presentation. |
| `SceneAuthoring`                            | Runs the edits of hierarchy and layout; sole history authority.        |
| `documents-and-commands.md` command service | Command result, dirty state, undo/redo, shared selection ownership.    |
| `scene-authoring-model.md`                  | Scene graph/domain data rules.                                         |

## 7. Data Contracts

### Hierarchy Item Model

Explorer items are projections:

- `SceneAdapter`: scene root projection.
- `SceneNodeAdapter`: projection of a `SceneNode`.
- `FolderAdapter`: layout-only folder.
- `LayoutItemAdapter`: layout projection glue.

Only `SceneNodeAdapter` maps to runtime scene graph data. Folders never become
scene nodes.

The authored layout is a placement overlay, not a visibility filter. Nodes
without layout seats, including newly created descendants, remain visible under
their scene-graph parent. Already seated nodes retain their authored placement
and appear only once.

Deleting a folder is a layout operation only: its entries re-attach to the
deleted folder's own parent entry, no node is deleted, and scene-graph parentage
and world transforms are unchanged — including where the grouping followed a
lineage-driven reparent. Deleting a node deletes its subtree.

### Selection Projection

The Explorer is one writer to the single document-scoped selection service, and
publishes the full classified context (see `documents-and-commands.md` §
Selection State):

- document ID.
- row kind: scene root, node, folder or mixed.
- ordered selected node IDs and ordered selected folder IDs.
- explicit primary identity: the last activated row, node or folder.
- source = `SceneExplorer`.

The Explorer may keep selected adapter references locally, but shared selection
is ID-based. Selection follows identities, not rows: a command reveal, viewport
pick or restore may name a node whose row is not realized yet; the Explorer
reveals (expanding ancestors as transient view state, never authored) and
re-selects when it resolves, and unresolved IDs remain authoritative rather than
being dropped by a rebuild, switch or filtered projection. The Explorer
subscribes to the service's change notification and reconciles its rows from
foreign writes without echoing its own.

Projection refill suppresses intermediate selection publications and restores
the latest stored context, including foreign writes made during refill. Folder
expansion caused by selection reveal stays transient across adapter replacement,
just like search reveal.

The scene root row is exclusive: selecting it clears node/folder rows and
select-all or range selection never adds it. Folder-only and mixed selections
publish a grouping summary to the Inspector; they never reduce to the node
subset as a component edit nor to an empty list as the scene selection.

The primary selected row is the last explicitly activated row. If a tree rebuild
removes it, the selection service keeps the first surviving selected ID in the
previous stable order.

### Drag/Drop Payload

Minimum payload:

- moved item IDs.
- item kinds: node or folder.
- destination item ID/kind.
- insertion index where known.
- requested transform policy: a move keeps the local transform.

### Context Menu Payload

Every menu action resolves to a document command request with:

- active document ID.
- target node/folder/scene IDs.
- command kind.
- optional user-provided text such as new name.

## 8. Commands, Services, Or Adapters

Hierarchy commands:

| User Action                   | Command                                                                    |
| ----------------------------- | -------------------------------------------------------------------------- |
| Add empty node                | `Scene.Node.Create`                                                        |
| Rename node                   | `Scene.Node.Rename`                                                        |
| Rename scene asset            | `Scene.Rename`                                                             |
| Delete selected node(s)       | `Scene.Node.Delete`                                                        |
| Drag node to node/root/folder | `Scene.Node.Reparent` plus optional layout update                          |
| Create folder                 | `Scene.ExplorerFolder.Create`                                              |
| Rename folder                 | `Scene.ExplorerFolder.Rename`                                              |
| Delete folder                 | `Scene.ExplorerFolder.Delete`                                              |
| Move node into folder         | `Scene.ExplorerLayout.MoveNode` plus scene reparent if lineage requires it |

Folder commands are layout commands. They update explorer layout and dirty state
but do not call live sync unless they also trigger scene graph mutation.
Selection changes go through `ISceneSelectionService`, not the undoable command
surface. Selection success does not mark dirty, does not enter undo, and does
not publish an operation result; stale/no-such-node selection requests may
publish a scoped `SceneAuthoring` diagnostic.

Scene-root inline, toolbar and context-menu rename move the scene's file through
the content relocation. The root remains protected from cut/delete; that
protection does not prohibit its dedicated asset rename.
`SceneExplorerViewModel.RenameSceneAssetAsync` checks the name and asks for
unsaved documents to be saved; the shared relocation does the rest, as for any
other asset. It renames the saved `Content/Scenes/<name>.oscene.json` file and
authored scene name, preserving the scene GUID and GUID-based default-scene
selection. It repairs matching project-local scene `References.ExtraAssets`
paths and updates acknowledged source versions. Read-only mounted assets and
arbitrary string fields are not rewritten. Cooked identity is path-derived; a
subsequent cook uses the new path.

A rename works on saved files. If a document it must read or change has unsaved
edits, the editor asks before it saves them; refusing cancels the rename, and
nothing is written. One history step reverses the persisted rename and reference
repair; Redo reapplies them. Invalid names, occupied destinations and
external-write conflicts produce visible failures without discarding an
unapplied Undo/Redo step. If the rename commits but editor refresh fails,
feedback reports the completed rename with a warning rather than claiming it was
rejected.

## 9. UI Surfaces

The surface includes:

- active scene hierarchy tree.
- empty scene state with create action.
- context menu for create/rename/delete.
- inline rename.
- drag/drop reparent or layout move.
- visible selection state.
- undo/redo availability inherited from document command state.
- operation result presentation for failed commands where practical.

## 10. Persistence And Round Trip

Scene graph and layout edits persist through the scene document:

- scene graph mutations persist through `Scene` serialization.
- folder/layout mutations persist through `Scene.ExplorerLayout`.
- hidden and locked nodes, the category filter, the open nodes and the selection
  are kept for the author, not in the scene
  ([settings](../application/editor-settings.md#51-workspace-visibility-storage-and-lifetime)).

The dedicated scene-asset rename persists immediately through its Projects
owner, not through a save of the live scene graph. Scene writes are serialized
per project; individual replacements use compare-and-swap baselines. Observed
write/move failures roll back completed replacements. This is not a multi-file
crash-atomic transaction. A save snapshot captured before rename is rejected
rather than recreating the old source file.

Save/reopen must preserve:

- node names.
- hierarchy parent/child relationships.
- root order where command semantics define it.
- layout folders where the scene explorer already persists them.

## 11. Live Sync / Cook / Runtime Behavior

Scene explorer does not call runtime or interop directly.

Hierarchy commands request live sync through the command pipeline. Layout-only
folder commands do not request sync. If live sync fails after authoring state
changed, the command remains applied and the result is warning/partial success.

## 12. Operation Results And Diagnostics

Failure mapping:

| Failure                                  | Domain           |
| ---------------------------------------- | ---------------- |
| stale node/folder ID                     | `SceneAuthoring` |
| invalid reparent cycle                   | `SceneAuthoring` |
| empty/invalid name                       | `SceneAuthoring` |
| folder layout corruption                 | `SceneAuthoring` |
| live sync create/delete/reparent failure | `LiveSync`       |

User-triggered hierarchy failures must produce visible operation results or
output/log diagnostics with document and node/folder scope where known.

## 13. Dependency Rules

Allowed:

- Scene explorer depends on WorldEditor command services, World domain data,
  document service, and diagnostics contracts.

Forbidden:

- Scene explorer must not call `Oxygen.Editor.Interop` directly.
- Scene explorer must not persist scene data except through scene document save.
- Scene explorer must not treat folders as scene nodes.
- Inspector and viewport must not own scene explorer selection state.

## 14. Validation Gates

The Explorer is complete when:

- opening/restoring a scene shows the hierarchy.
- selecting one or more nodes updates shared selection and inspector consumers.
- create, rename, delete, and reparent commands update hierarchy and dirty
  state.
- undo/redo restores create, rename, delete, and reparent.
- folder/layout operations remain layout-only and save/reopen where supported.
- invalid operations fail before partial scene graph mutation.
- command/live-sync failures publish operation results or scoped diagnostics.

## 15. Interaction Contract

What the Explorer does, in every case. The [scene edits](scene-edits.md) own how
a change is made and undone.

### Single loaded scene and switch lifecycle

1. On fresh project activation load the scene among the documents that come
   back, or the configured default when none does. An explicit Open/Load Scene
   request does not rewrite the default. Template creation should seed the
   manifest's default from StarterScene. A repeated ProjectContext notification
   for a mount/settings change is not fresh activation and must not reset an
   explicit loaded scene.
2. Explorer root, Inspector scene context, editing viewport, hierarchy commands
   and Project.ActiveScene follow the **same accepted loaded-scene identity**.
   Focusing a material/inspection tab does not unload or reset it. Explicitly
   loading another scene is a coordinated replacement, not another Explorer
   root. No multi-scene drag destinations or retained inactive editable graphs.
3. Before replacement settle active edits, then use existing Save/Discard/Cancel
   guards if unloading loses unsaved authoring. Cancel or save failure leaves
   the old scene, selection and clipboard intact. Do not silently auto-save,
   discard, or load a new scene merely because a document opened in the
   background.
4. Stage source/DTO validation before replacing the current scene; metadata and
   serialized staging payloads are not additional loaded editing scenes. During
   handoff disable authoring/drop, cancel gestures, retire old adapter/runtime
   targets and clear old scene UI before installing the new graph. Publish the
   accepted identity once installation succeeds. Do not show old rows under a
   new scene title, assign ActiveScene before success, or route work to half a
   load.
5. If a same-project replacement fails before retirement, retain the old
   accepted scene. If failure occurs after retirement, report unavailable state
   and offer reload of the previous saved scene; never present a stale graph as
   current. Project-switch failure must not expose the previous project's rows
   as the new project's scene. New project activation again follows its own
   configured default.
6. Requests carry project activation, scene/document lifetime and operation
   identity; asynchronous completion checks all three. Latest accepted request
   wins. A cancelled or older load cannot overwrite a later one. Clipboard cut,
   drag, rename, timers and native picks cannot span a committed replacement.

This lifecycle belongs to Projects/document/workspace integration, not
DynamicTree. Bind the Explorer to the current project context; do not retain a
constructor- captured IProject across project switches. Keep metadata/history
owned by their existing services without keeping a second live scene tree just
for a transfer.

### Presentation and discovery

- A deliberate Scene Explorer heading/icon consistent with the Inspector; no
  docking-layout redesign. Where the native dock tab already owns the title,
  avoid a duplicate heading in the content body. Keep the native dock/tab
  ownership.
- Search field with “Find an object…” intent, clear action and a match/result
  count. Search matches names, includes group/scene-parent context and opens
  match paths. Empty scene and no matches are different states. Search does not
  alter selection, authored data or viewport eligibility. Clearing restores
  previous expansion.
- Separate **Explorer row-filter** category toggles: Mesh, Light, Camera, only
  when represented in the scene. Determine availability from the whole scene,
  not search results. No unsupported Physics/Volume buttons. Disabling a
  category filters its rows from the Explorer only; it does not change viewport
  eligibility, active selection or targeting. Uncategorized nodes remain
  eligible, and matching descendants retain their ancestor context. Search and
  category predicates compose, and result counts include only matches visible
  under the active category filters.
- Stable row columns: indentation/disclosure/type icon/name, optional root
  count, reserved eye and lock actions. Essential state actions are always
  discoverable, not hover-only. Use semantic node-type icons, not random
  previews; a node with children does not become a folder icon.
- Target 32-DIP compact and 40-DIP comfortable minimum interaction rows, 14-DIP
  body/input and 12-DIP caption roles, 4-DIP spacing rhythm, 16-DIP action
  glyphs and 20-DIP section glyphs. Implement through scoped
  resources/MinHeight/padding; text scaling may grow rows. Do not invent a
  global density preference here; consume an existing owner if available and
  test both resource profiles.
- Long tree labels may ellipsize with their full name available through tooltip
  and automation; header/search/error text must not clip. Narrow layout keeps
  all actions reachable. Semantic Light/Dark/contrast resources and visible
  focus are required; selection is not a substitute for focus.
- Bottom commands in showcase order: **New node, New folder, Rename, Cut, Copy,
  Paste, Delete**. Share typed command instances and availability with context
  menus/keyboard. Use tested ToolBar overflow at narrow widths rather than
  hiding commands or forcing a fixed-width strip.

### Required contextual menu: contents and targeting

**Implement a right-click/context-action menu.** It is a complementary command
surface, not a new command system and not a replacement for the context-aware
toolbar or always-visible eye/lock actions. It makes destination-specific Paste
and hierarchy actions discoverable without requiring pointer drag/drop.

Use the existing `DroidNet.Controls.Menus` data/host infrastructure:
IMenuSource, MenuItemData/MenuBuilder and ContextMenu attached
surface/PopupMenuHost. Keep the normal textual menu treatment and short related
groups, with Delete last in its edit group; do not build another icon-only
command bar inside the popup. Microsoft also recommends CommandBarFlyout for
common edit actions, but the already-owned DroidNet menu gives consistent
command identity/input/accessibility across Oxygen without a second menu
renderer. Native TextBox context menus remain untouched.

#### Invocation and immutable context

- Right-click a selected row: preserve the whole selection, including mixed
  node/folder membership. The clicked row is the menu anchor, not a new primary
  selection and not permission to reduce the batch to one item.
- Right-click an unselected row: settle the current Inspector edit through its
  normal policy, select/focus that row exclusively, then open its menu. Lock
  prevents manipulation, not selection/context access. Do not apply Ctrl/Shift
  selection modifiers just because they happen to be held during right-click.
- Right-click tree background: open a scene-root-targeted creation/Paste menu
  **without clearing the existing selection or changing the Inspector**. Exclude
  selection edit commands so background Delete can never delete unrelated
  selected rows. Do not also open the row menu by bubbling the same request
  twice.
- Shift+F10/Menu key or touch/pen context action: invoke the same policy for the
  focused/requested row. With focus on a selected row, retain its batch; focus
  on an unselected row selects it before opening. Keyboard placement is near the
  row, not at stale pointer coordinates. On tree background it uses the root
  context.
- Invoking a menu never begins drag, expands a disclosure, toggles protection or
  dirties a document. When inline rename/search has focus, its TextBox owns the
  context action and Cut/Copy/Paste; no tree-level hijacking. Starting another
  row's context action settles pending rename using the documented commit/cancel
  policy.
- Freeze a typed menu context at opening: project activation, loaded
  scene/document lifetime, selected identities/order, anchor and resolved
  destination. Commands validate this captured context again at execution and
  after asynchronous work. They must not reread current selection and operate on
  a different row. Close the menu when its context is invalidated by selection
  change, target deletion, row recycling, scene replacement or project switch.
  Lock/clipboard changes may update eligibility without changing the captured
  targets or rearranging rows.
- Restore focus to the requesting row on dismissal if it survives; after Delete,
  use the selection owner's surviving neighbor; after Rename, focus the inline
  editor. Escape closes the popup first and does not simultaneously clear Cut or
  scene selection. Keep tree/viewport shortcuts from firing while menu
  navigation consumes them. Root menu with no loaded scene offers no inert
  creation/Paste.

#### Menu contents by context

Maintain group/order consistency within each menu shape. Omit commands that have
no semantic meaning for that kind; retain relevant commands disabled when locks,
clipboard state or validation currently prevent them. Remove empty separators.

| Context                              | Creation group                          | Edit group                                                                                                                      | Secondary groups                                                                                                                                                                                 |
| ------------------------------------ | --------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| One node                             | New child node; New folder beside node. | Rename; Cut; Copy; Paste; **Paste as child (keep world pose)**; Delete node.                                                    | Hierarchy: Expand/Collapse when it has children; Remove from folder when directly grouped; Move to scene root when not already directly there. Editor state: Hide/Show in editor; Lock/Unlock.   |
| One folder                           | New node in folder; New subfolder.      | Rename; Cut; Copy; Paste; **Remove folder (keep objects)**.                                                                     | Hierarchy: Expand/Collapse when it has children. No fake Hide/Lock/transform actions. Folder moves use Cut/Paste or drag within its valid scope.                                                 |
| Several nodes, folders or mixed rows | None: choose one creation destination.  | Cut; Copy; Paste when the shared destination resolver is unambiguous; Delete selected items. No multi-rename or Paste as child. | For node-only batches, explicit Hide selected / Show selected and Lock selected / Unlock selected. Omit protection for mixed/folder-only batches rather than silently acting on the node subset. |
| Scene root row                       | New node; New folder.                   | Paste at scene root. No Rename/Cut/Copy/Delete of the scene itself.                                                             | Expand/Collapse; Show all in editor when hidden entries exist. Scene Save/Load/default configuration remain with their project/document command surfaces.                                        |
| Tree background with a loaded scene  | New node; New folder.                   | Paste at scene root.                                                                                                            | Show all in editor when needed. No inherited selection-specific commands.                                                                                                                        |

Creation requires one destination (scene root, node or folder); multiple
selected rows do not invent a creation parent. Labels can explain the context,
but action IDs, icons, eligibility, command ownership and resolved effect must
match the toolbar. “Paste” uses the sibling/group/root resolver below; “Paste as
child” explicitly selects its child destination and preserves world pose. Do not
add different implicit local-transform behavior to its keyboard equivalent.

The Hierarchy group provides a small keyboard-accessible alternative to drag:
**Remove from folder** promotes a node to the enclosing visual container without
changing its actual Parent/TRS; **Move to scene root** uses the same validated
preserve-world move request as a root drop, and can also remove grouping for an
actual root node. Do not silently unwrap descendant folders or bypass scope/lock
checks. Avoid a nested menu containing the entire scene tree, a new
reparent-picker framework, Frame commands with missing viewport capability, or
redundant Inspect commands when selection already displays the Inspector.

For workspace state, show explicit opposite verbs for a definite single-node
state. For mixed node batches show explicit Hide/Show and Lock/Unlock choices,
not a guessed boolean toggle or a misleading checkmark. Eligibility checks the
entire captured selection. An inherited state disables the blocked action with
the named ancestor explanation; it never unlocks/shows parents as a side effect.
Keep disabled reasons accessible via existing help/tooltip/automation
mechanisms, not an unrelated paragraph inside the menu. Folder-removal wording
makes its non-destructive effect clear; node Delete must explain subtree impact
when asking for confirmation, including descendants hidden by search/collapse.

#### Shared implementation, not duplicate state

1. Define the supported actions once in an Explorer-local command presentation
   owner: stable identity, contextual label, icon, real shortcut and eligibility
   reason. Project menu subsets per captured context; toolbar resolves its
   current selection through the same policy. Both invoke the same typed
   authoring or workspace commands. No reflection, menu-specific history or
   direct setters.
2. Current MenuItemData passes **itself** to ICommand.CanExecute/Execute; it has
   no arbitrary CommandParameter property. Use a small context-bound invocation
   adapter to forward the captured ExplorerCommandContext to the common typed
   command if needed. Do not assume WPF CommandParameter binding exists here or
   make the shared command silently use whichever selection is current later.
3. DynamicTree only supplies/reuses generic item/context-request and realization
   hooks; Oxygen constructs the menu. Do not add a SceneExplorer menu,
   scene-kind enum or dependency on Oxygen services to DynamicTree. A non-Oxygen
   consumer must be able to attach a different context menu or none at all.
4. Resolve context/selection before the menu host opens; do not depend on event
   registration order between an attached menu's ContextRequested handler and a
   later selection handler. Use the existing host/request contracts or add a
   minimal generic prepare-context hook at its natural owner if necessary.
   Verify menu reopening after unload/reload and keyboard-versus-pointer origin;
   the current ContextMenu surface disposes its host on Unloaded. Fix a needed
   generic lifecycle/input bug in Menus, not with an Explorer popup workaround.
5. Use the host for popup placement, focus, dismissal, theming and automation.
   No permanent popup per scene node: attach/create presenters for realized rows
   and dispose/detach them on clearing. Do not share one mutable captured
   context across recycled rows. Advertise shortcuts only when registered and
   scoped; AcceleratorText alone is not an accelerator implementation.

### Selection, rename and protection

- Root selects Scene Inspector; folder selects a grouping summary; node selects
  Component Inspector. Folder-only and mixed node/folder selection never display
  an arbitrary node or accidentally select scene environment. Root is exclusive;
  Ctrl membership applies to nodes/folders. Shift range uses the displayed rows.
- One document-scoped selection owner, with ordered identities and explicit
  active/primary identity. Keep node selection for viewport operations separate
  from Explorer row-kind context, not as a second independent authority.
- Clicking eye/lock/disclosure or invoking its keyboard action does not
  accidentally select, rename or start dragging the row. Context-menu invocation
  and row selection follow one deliberate policy. Editing keys belong to inline
  rename before global Delete/Cut/Paste/Undo/typeahead handlers.
- F2/Rename starts the same inline editor. Enter commits once through a document
  command; Escape cancels; invalid names show local feedback. Capture
  item/document identity before awaits. No direct adapter setter followed by
  history observation.
- Eye = **Hide in editor**; lock = **prevent manipulation, allow inspection**.
  Local state is workspace state, not authored visibility or component
  protection. Effective node state follows actual scene ancestry, not a logical
  folder's visual position. Inherited action is disabled with a named
  parent-state explanation; showing/unlocking a parent preserves child local
  choices.
- **Show all** clears current-scene local hide entries, not locks, search or
  category filters. It is a single recovery action and never changes scene
  history/dirty state. Root/folders have no fake geometry-hide action.
- Enforce effective lock in rename/delete/reparent/component/property
  manipulation and tools, not just the row buttons. A batch containing
  ineligible targets is rejected atomically, with an explanation, rather than
  partially editing a subset. Copy/inspect of locked nodes remains possible;
  paste into locked destinations does not. Existing structural/component locks
  remain distinct.

### Hierarchy and clipboard

- Row top/bottom quarters mean **Before/After**, with an insertion line; middle
  means **Into**, with a visible container target. Hit testing and displayed cue
  must agree. Preserve batch relative order and drop once; selected descendants
  travel with selected ancestors once.
- Folder moves are grouping-only. A drop that cannot be represented within the
  approved layout model must reject with a clear cue/message, never secretly
  reparent nodes. Same-scene node/root drops perform real reparent and keep the
  local transform. Before/After resolves a destination sibling index, not an
  index into a filtered list. Reordering must actually persist the requested
  order; remove unconditional “folders first” sorting where it contradicts
  authored layout.
- Validate graph and layout cycles, root/protected items, locks, stale targets
  and scene ownership before mutation. Do not resolve a stale drag to a
  different active scene merely because an ID matches.
- Paste keeps world poses. Compute the local TRS using the existing transform
  convention and IgnoreParentTransform behavior. Check
  inverse/decomposition/recomposition; reject singular, non-finite or
  unrepresentable shear results atomically. No approximate TRS, new Euler
  convention or viewport camera movement.
- Cut marks/stages source roots; it does **not** delete immediately. Paste
  performs the move in one authored transaction. Escape/cancel clears cut state.
  Source deletion/reload invalidates cut payloads. Copy snapshots authored
  subtrees/layout, then Paste creates new node/component/folder identities and
  remaps internal references according to domain policy; asset references remain
  shared identities.
- Create/rename/delete/move/paste each use the scene's existing document
  history, revision/dirty and save pipeline. Successful batch = one undo step;
  rejection/no-op = none. Live-sync failure preserves the valid authored
  operation and reports preview divergence; it is not an excuse for half a
  graph/layout transaction.

### Precise drop intent and cancellation

| Destination                                        | Node roots                                                                                                                                                 | Logical folder roots                                                                                                 |
| -------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------- |
| Into scene root, or clearly marked empty root area | Reparent to root, preserve-local by default; append in stable order.                                                                                       | Move grouping to root; contained nodes keep their actual scene parent.                                               |
| Into node                                          | Reparent to that node, preserve-local by default; append as children.                                                                                      | Accept. A folder move whose scene-parent scope differs performs the lineage-driven reparent inside the same command. |
| Into folder                                        | Group; where the folder's scene-parent scope differs, the same command performs the reparent.                                                              | Nest grouping; reject cycles. Cross-scope grouping reparents — it is not rejected and not a separate confirm step.   |
| Before/After node or folder                        | Insert into the target's underlying visual sibling list. Reparent node roots when that list belongs to another node/root scope, preserve-local by default. | Reorder/regroup; a scope change reparents within the same command.                                                   |

Grouping a child under a folder in another scope reparents it, in the same
command and the same undo step. Rejected: asking the person to reparent first
and group afterwards. Reject with a useful reason, not a mystery no-drop cursor,
for the cases that remain genuinely invalid: cycles, stale targets and
unrepresentable transforms. Nodes plus folders in a batch are accepted only when
every destination rule is valid.

- Begin drag from an already selected row without collapsing multi-selection.
  Dragging an unselected row selects that row first. Row actions/rename editor
  are not drag handles. Snapshot identity and the normalized root set at drag
  start.
- Default is Move; Ctrl at the target requests Copy. Show “Reparent”, “Move to
  folder”, “Reorder” or “Copy” with the destination/count, plus matching
  insertion cue. A forbidden operation advertises None and its reason. No Link
  operation.
- Ctrl-drag duplicates through the same snapshot/duplicate command used by Paste
  but **does not overwrite or consume the user's clipboard**. Do not implement
  it by invoking CopyItemsAsync followed by PasteItemsAsync as a side effect.
- Hover Into a valid collapsed destination for the existing 600-ms delay to
  expand; edge-hover scrolls the bounded tree. Auto-expansion/scroll are
  transient view actions, not authored history. Cancel restores drag-induced
  expansion where safe; successful drop leaves its destination open and
  reveals/selects moved roots.
- While searching, retain displayed-range selection and target by stable sibling
  anchor identity, not row index. Before/After insert relative to that actual
  anchor with hidden siblings retaining their order. Do not silently relocate a
  moved root elsewhere merely to keep it matching search; report/reveal its
  result.
- Normalize ancestor/descendant roots before calculating destination indices;
  adjust same-parent insertion after removing source roots; detect exact no-ops.
  Drop revalidates current parents, locks, targets and TRS representability. If
  a changed destination no longer matches the shown intent, reject rather than
  guess.
- Escape, unsupported external payload, outside drop, document/project
  replacement or disposed row cancels with no mutation/history. Stop
  hover/scroll timers and clear cues. Do not replace the whole selection as a
  side effect of cancellation.
- Use WinUI DataPackage allowed/accepted operations and required deferrals
  around awaited work. A successful drop submits exactly one domain command.
  DropCompleted clears gesture state only: the command already moved the source.
  Do not delete it again using the generic file-transfer example from Microsoft.

### Clipboard payload, destinations and switch behavior

One Oxygen Explorer clipboard service owns node/folder transfer for the active
project session; DynamicTree only dispatches generic intents. Its immutable Copy
payload contains source project/scene identity, supported authored
node/component DTOs, logical folder layout, root world poses and reference-remap
metadata. No live adapters, SceneNode pointers, native handles, dirty state or
history records. It copies the full authored hierarchy, including
collapsed/search-hidden children, not just realized rows. Duplicate mutable DTO
collections as well as their records.

| Clipboard event                              | Copy                                                                                                            | Cut                                                                                                                                                     |
| -------------------------------------------- | --------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Capture                                      | Snapshot accepted source values; do not modify/dirty source.                                                    | Stage live root identities in the current scene lifetime and mark them; do not delete or create an undo entry.                                          |
| Paste success                                | Insert fresh independent identities in destination; keep payload for repeated Paste.                            | Move existing identities atomically; clear cut payload/marks once, after successful commit.                                                             |
| Paste rejection/no-op                        | No mutation; retain payload.                                                                                    | No mutation; retain staging so the user can choose another destination or cancel.                                                                       |
| Successful same-project scene switch         | Retain snapshot: copying A, loading B, then pasting is supported without keeping A loaded.                      | Cancel staging and clear marks. Cross-scene Cut is unsupported because it needs two authored scene transactions. Never silently convert Cut to Copy.    |
| Source deleted/reloaded                      | Snapshot remains usable if its typed references validate at Paste.                                              | Cancel if roots are deleted or the source lifetime is replaced. Revalidate parent/locks at Paste; unrelated scene edits do not invalidate it wholesale. |
| Successful project switch                    | Clear the Oxygen clipboard. Project-relative asset URIs must not bind silently to a different project's assets. | Cancel and clear; never mutate an unloaded project's scene.                                                                                             |
| Cancelled scene/project switch               | Retain unchanged snapshot.                                                                                      | Retain unchanged staging.                                                                                                                               |
| New Copy/Cut or explicit Escape cancellation | New capture replaces the old payload; Escape cancels staging, not text editing or unrelated system clipboard.   | Clear previous cut marks before staging the new roots.                                                                                                  |

This slice supports app-session node clipboard, not cross-application/project
import. Do not clear the Windows clipboard globally on project switch. Native
TextBox clipboard keeps precedence. If a Windows custom-format bridge is used,
keep the same service authoritative and validate payload version/project scope;
ordinary text/file formats are not node-transfer commands.

**Paste destination is explicit and predictable:**

| Current destination                          | Normal Paste                                                                                      | Paste Into / Paste as Child                                    |
| -------------------------------------------- | ------------------------------------------------------------------------------------------------- | -------------------------------------------------------------- |
| Scene root or no selection                   | Append at scene root.                                                                             | Same destination.                                              |
| One folder                                   | Append into that logical folder, using its scene-parent scope for newly created Copy nodes.       | Same destination.                                              |
| One node                                     | Insert after that node as a sibling in its visual container; do not accidentally make it a child. | Explicitly insert under that node, preserving root world pose. |
| Several rows in the same visual sibling list | Insert after the last selected sibling in canonical order.                                        | Disabled: choose one container.                                |
| Multiple destination scopes                  | Disabled with “Choose one destination”; no arbitrary first node or silent root fallback.          | Disabled.                                                      |

Toolbar/keyboard and context-menu Paste use the same resolver. Context-menu
selection, captured destination and dismissal follow the required
contextual-menu contract above; never resolve the target again from a later
selection after an await.

Both Paste and Paste Into preserve captured root **world** poses and descendant
local transforms. Cut uses the source's current accepted poses at commit; Copy
uses its snapshot poses. No automatic offset, snap-to-parent-origin or
coordinate unit conversion. Fresh root names may receive a predictable display
suffix for recognition; existing duplicate node names remain legal and never
establish identity.

Remap node/component/folder IDs only inside the copied closure. Keep geometry/
material/texture identities unchanged within the same project; do not import or
clone assets. Preserve surface IDs because they belong to the referenced
geometry, not the duplicated node. Source scene Environment is never included.
Copied directional lights become AtmosphereSlot.None, retaining other authored
light properties: duplication must not steal Primary/Secondary roles. Report
that role policy in command help/result, not as a silent conflict repair.
Same-scene external node references may remain if valid; cross-scene external
references reject the entire Paste with a field-specific explanation until an
explicit remap workflow exists. Unknown component/reference types must not be
guessed or dropped.

### Deletion and creation follow scene semantics, not a file manager

A logical folder has no transform/domain object, so normal **Delete folder
removes the grouping only**, promoting its child entries in place and preserving
graph/TRS. Node Delete removes its authored subtree. Mixed Delete combines these
meanings once in one transaction; normalize overlapping node/folder closure so
nodes are not deleted twice. Reject protected/locked affected items atomically.
If deleting folder contents is desired later, expose an explicitly named
destructive command with a count/confirmation; do not make ordinary folder
Delete unexpectedly erase scene objects. Undo restores exact folder identity and
layout position.

New node under root/no selection uses root; under a node creates a child with
the domain's default local TRS; under a folder creates in that folder's actual
parent scope and groups it. New folder under a folder nests grouping; with a
selected node it is created as a sibling grouping in that node's parent scope,
not as a transform parent. Creation requires a single destination;
multi-selection creation is disabled rather than guessing a parent. Creation
defaults are different from pasting existing objects, which keeps their world
pose.

### Show in Editor and Lock

- Two states, fully independent of each other and of runtime visibility: **Show
  in Editor** (an eye icon) controls viewport presentation _while editing_ — it
  has zero effect on runtime visibility, cooked assets or game rendering.
  **Lock** (a lock icon) controls editability, preventing accidental
  manipulation. Neither implies the other in either direction.
- The row's trailing area reserves two fixed-width slots, vertically aligned
  across every row in the tree: slot 1 = Show in Editor, slot 2 = Lock. Showing
  or hiding an icon must never collapse its slot or shift neighbouring icons,
  text or buttons. Lock never migrates into slot 1 and vice versa.
- Default states are quiet; suppressed states are loud. When an item is Shown in
  Editor and Unlocked, both slots are empty until the pointer enters the row, at
  which point the interactive Eye and UnlockKeyhole appear at muted opacity.
  When a state is suppressed — Not Shown in Editor, or Locked — that slot holds
  its icon **permanently**, regardless of pointer or selection: EyeOff as a
  warning that the object is not visible in the editor viewport, LockKeyhole in
  an active/accent treatment as a warning that the item is protected. All four
  hover/permanent combinations of the matrix are required.
- Pointer exit removes only the default-state affordances immediately. A click
  toggles its own state at once and must never leave the sibling icon pinned
  open — the two slots' hover lifetimes are separate.
- Hover-revealed controls are input targets; permanently visible status icons
  are indicators. Passive status content must not intercept row input, and hover
  subscriptions must be idempotent under row recycling.

The eye keeps its state, and logs a warning, until the engine can leave a node
out of the editing views. _Not built_, items 34 to 37 of
[the open work](../../plan/ED-M09-v01-gaps-and-blocking-issues.md): a hidden
node will not be drawn and will cast no shadow in those views. It stays visible
in the game, in captures and in cooked content, and it cannot be picked in a
viewport. Hiding follows the parents in the scene, never the folders, and
`Show All` clears the scene's set.
[Settings](../application/editor-settings.md#51-workspace-visibility-storage-and-lifetime)
own where the state is kept.

### What other editors taught us

The interaction rules above follow this requirement of the maintainer: **one
loaded scene at a time, the project's configured default on activation, and a
different scene only after an explicit load.**

Sources consulted on 2026-10-03:

- [Unity 6.6 Hierarchy](https://docs.unity3d.com/6000.6/Documentation/Manual/Hierarchy.html)
  explicitly separates sibling reordering from parenting and distinguishes Paste
  as Child with local/world transform preservation. This supports explicit
  intent rather than a surprising implicit parent change. Oxygen keeps the local
  transform when it reparents, and the world pose when it pastes; it does not
  copy Unity's multi-scene model.
- [Godot Node.reparent](https://docs.godotengine.org/en/stable/classes/class_node.html#class-node-method-reparent)
  defaults to retaining global transforms and documents recursive duplication.
  This supports preserving pose and complete subtrees; Oxygen retains its own
  identity, reference and transform rules, including allowed duplicate node
  names.
- [Microsoft drag/drop](https://learn.microsoft.com/en-us/windows/apps/develop/data/drag-and-drop)
  separates source allowed operations, target acceptance, asynchronous deferrals
  and completion. Oxygen's domain command remains the one mutation authority;
  DropCompleted must not delete the source a second time.
- [Microsoft clipboard](https://learn.microsoft.com/en-us/windows/apps/develop/communication/copy-and-paste)
  distinguishes Copy/Move payloads and emphasizes built-in text-control
  handling. Oxygen's node clipboard must not steal a rename/search TextBox's
  native shortcuts.
- [Microsoft contextual commanding](https://learn.microsoft.com/en-us/windows/apps/develop/ui/controls/collection-commanding)
  recommends item context menus alongside frequent-action accelerators,
  including right-click, Shift+F10/Menu key and touch/pen invocation. The
  toolbar is the discoverable fast path; the context menu gives the same
  commands near the target. Unity's Hierarchy documentation also exposes
  explicit child-paste and sibling operations through right-click. Oxygen should
  adopt that clarity, not copy every peer editor command or replace its existing
  toolbar with a hidden menu.

Peer editors inform predictable interaction, not Oxygen's serialization
contracts. No research source justifies adding multi-scene loading, arbitrary
cross-project asset transfer, destructive folder deletion or a second
clipboard/command owner.
