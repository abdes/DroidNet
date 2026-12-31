# Editor shell

Status: `agreed`

Last Updated: 2026-12-30

## 1. Purpose

Define `Oxygen.Editor.Shell`, the application frame of the Oxygen Editor: the
workbench model (window kinds and the parts they show), what feature modules
contribute, the services parts consume, window placement, panels across windows,
closing and exiting, notifications, and what the Shell needs from Aura, Docking
and Routing.

**Rule: features never reference Aura windowing, Docking, window routing or a
`WindowId`.** They contribute descriptors and consume services scoped to the
part they run as. The Shell alone turns that into Aura windows, Docking layouts
and document lifecycles.

Module boundaries and naming are in [editor-modules.md](editor-modules.md);
scopes and container mechanics in [scope-topology.md](scope-topology.md);
documents, their histories and saving in
[editor-documents.md](../documents/editor-documents.md) and
[document-identity.md](../documents/document-identity.md); the menu bar in
[workspace-title-bar.md](../proposals/workspace-title-bar/README.md). The
[Shell README](../../../Oxygen.Editor.Shell/README.md) describes the behavior of
each built service in detail.

## 2. PRD Traceability

| ID        | Coverage                                                                                                |
| --------- | ------------------------------------------------------------------------------------------------------- |
| `REQ-003` | Layouts and window placement are restored per project and window kind (section 5.4).                    |
| `REQ-006` | Undo and Redo reach the active document's history or the session's global history from every part.      |
| `REQ-022` | Operation results reach the user through the passive panels and the notification policy (section 5.10). |
| `REQ-047` | Every contributed panel can be shown again after it was closed (section 5.3).                           |
| `REQ-048` | Every contributed command has an identity, a label, a category and key gestures for the menu bar.       |

## 3. Architecture Links

- [ARCHITECTURE.md](../../ARCHITECTURE.md) section 6: the Shell's ownership.
- [scope-topology.md](scope-topology.md): the scopes the Shell's modules
  register into, windows joining a session, retained panels, disposal.
- [editor-documents.md](../documents/editor-documents.md),
  [document-identity.md](../documents/document-identity.md): documents, tabs and
  document windows.
- [workspace-title-bar.md](../proposals/workspace-title-bar/README.md): the menu
  bar over the contributed commands, panel reopening and the project switcher.
- [diagnostics-operation-results.md](diagnostics-operation-results.md):
  operation results, which the notification policy reads.

## 4. Current Baseline

The Shell has its document service, document areas and tabs, histories,
contributions of panels, commands and document editors, the window's command
service and key bindings, `IPlacementService` for the part's own window,
retained panels in the workspace window, document windows, close and exit, and
desktop integration.

Not built yet:

- The open documents do not come back with a project, and the panels forget what
  is in them ([#89](https://github.com/abdes/DroidNet/issues/89)).
- `WindowPlacement` has only `Current`
  ([#90](https://github.com/abdes/DroidNet/issues/90)).
- The activity service, the clipboard and drag service, context-menu
  contributions and Aura's per-window dialog gate (Aura's `DialogService` has
  one gate for the process)
  ([#91](https://github.com/abdes/DroidNet/issues/91)).
- The context service, the `Rename` and `Duplicate` commands and the Delete
  gesture, the sources tree's and the scene viewport's handling of the editing
  commands, and the active part's visual
  ([#86](https://github.com/abdes/DroidNet/issues/86)).
- Panels across windows, with the panel registry and `IPanelHost`
  ([#88](https://github.com/abdes/DroidNet/issues/88)).
- Notifications ([#92](https://github.com/abdes/DroidNet/issues/92)).

## 5. Target Design

### 5.1 Decisions

1. **The Shell is the frame, features plug in.** Features contribute panels,
   commands, document editors and window kinds' content, and consume the Shell's
   services. The Shell references foundation modules only, and domain modules
   never reference the Shell.
2. **Window kinds are descriptors.** One factory creates every window from its
   kind; no keyed window registration exists (section 5.2).
3. **The URL names the layout, the layout store keeps it, and the docker applies
   it** (section 5.4).
4. **Panels are unique by default and retained.** One view model per panel,
   shown in at most one window at a time; closing a panel keeps its state. In
   the workspace window its view model is a singleton of the window's scope
   carrying `[RetainedViewModel]`; across windows the session's panel registry
   owns it (section 5.9).
5. **Documents are the session's, areas are the window's.** One editor per
   document, owned by the session's `IDocumentService`; each window's
   `IDocumentArea` shows the documents with a tab there. A document moves
   between windows by detaching and attaching its tab, and only its view is
   recreated ([scope-topology.md](scope-topology.md) decision 11).
6. **Every request that shows something names its placement** (section 5.8): the
   requesting window by default, a specific window, or a new window.
7. **Parts never hold a window.** A part reaches its window through services
   resolved at call time: its window's services, its `IPanelHost.Current`, or,
   for an editor, the `DocumentWindowServices` lent while its document has a tab
   there (`IDocumentWindowEditor`). Dialogs, pickers, drag and navigation find
   their window at call time.
8. **Commands are the automation surface.** A command takes no arguments and
   acts on the window's active document and its selection, so a script runs it
   by id without focus, as a key does. Behavior that needs arguments is a
   service call on a port, never a command.
9. **Closing is one negotiation.** The Shell is the only handler of Aura's
   `WindowClosing`; every part that has a say in a close is a participant of it
   (section 5.7).
10. **Domain modules never post notifications.** Deciding to interrupt the user
    is presentation policy (section 5.10).

### 5.2 Window kinds

A window kind is a descriptor, `WindowKind`: the name of its target, the page a
new window shows, its Aura window category, its style with its menu, and for
whom its position is kept. All of them have one frame, Aura's `RoutedWindow`,
whose page has the areas. The Shell's `WindowKindFactory` creates every window
from its kind. It is what gives the router the window of a target
(`IWindowSource`), and each navigation to a kind opens a new window. So a second
window of a kind (two workspaces of a session, several document windows) needs
no new registration.

| Kind            | Scope                            | Areas                                                | Contributed by                                              |
| --------------- | -------------------------------- | ---------------------------------------------------- | ----------------------------------------------------------- |
| Start           | Editor, no session               | One routed page                                      | ProjectExplorer                                             |
| Workspace       | A window of the session          | Dock layout and a document area; a preset fills them | Shell (kind), composition root (the scene workspace preset) |
| Document window | A window of the session          | One document area: torn-out tabs, a material window  | Shell                                                       |
| Panel window    | A window of the workspace window | One floating dock (section 5.9)                      | Docking, through its host for Aura windows                  |

The composition root has the kinds in `EditorWindows`. Its
`WindowPlacementService` opens a window where the last one of its kind was
closed: a workspace window where that of its project was, the Start window where
the user left it. A document window opens where its tab was dropped.

A window of a session carries the session in Aura's window metadata, and its
kind is its Aura category ([scope-topology.md](scope-topology.md) decision 10).

### 5.3 Parts

- **Panel**: contributed by a feature as a `PanelDescriptor`. Closing it
  destroys its view and keeps its view model and state;
  `IPlacementService.ShowPanelAsync` shows it again in its place, which the
  docker of the window keeps. Its title is the descriptor's until a part sets
  another (`SetPanelTitle`).
- **Document**: one per file, with one editor and at most one tab in the
  session, in the area of one window. A kind whose descriptor allows one
  document per area (scenes) replaces the shown one, after asking about its
  unsaved changes. A pinned, pin-locked tab (the scene's) never detaches.

A panel is semantically unique when it presents one piece of project state, so
two simultaneous views would show the same thing twice or need to be kept in
sync. Uniqueness is enforced by the model (one view model, one attachment), not
by hiding commands; MVVM would allow several views on one view model, and the
design attaches at most one.

| Panel            | Multiplicity | Reason                                                                                                                                  |
| ---------------- | ------------ | --------------------------------------------------------------------------------------------------------------------------------------- |
| Content Explorer | Unique       | One project-wide navigation state, filter, selection and history; a second view would need its own state or constant syncing            |
| Scene Explorer   | Unique       | One hierarchy of the active scene document, driven by the session's selection                                                           |
| Scene Inspector  | Unique       | Follows the single selection; a second follower shows the same content. A pinned, independent inspector would be a different panel kind |
| Output           | Unique       | One log stream per project                                                                                                              |
| Cooking          | Unique       | One cook run list per project, over the session's cook coordinator                                                                      |
| Problems         | Unique       | One problem list per project                                                                                                            |
| Cooked Inspector | Unique       | One inspection of the selected cooked package                                                                                           |

Multiplicity is declared by the panel's descriptor and defaults to `Unique`. A
panel kind that needs several independent instances declares `Multiple`; each
instance then has its own state and its own panel scope. That is a property of
that panel, not a change to the infrastructure. The document area and the
document editors are not panels: many exist, one per document, in any window.

### 5.4 Layout and routing

**Decision: the URL names the layout, the layout store keeps it, and the docker
applies it.** A workspace opens a layout by its name, and its URL has that name
from then on: `/?layout=scene`. A layout is what an `IDocker` describes: the
place of every panel, its size, and what is minimized, floats or is closed.

1. The Shell gets the layout of that name from the store. When the store has
   none, it is the first layout of that kind, which a workspace preset brings.
2. The open panels of the layout become routes, such as
   `/(renderer:dx//se:se//props:props)?layout=scene`. Panel routes resolve the
   panel's retained view model instead of creating one.
3. When the routes are active, the docker restores the layout and puts the
   panels in their places. A panel that no longer exists loses its place, and
   the others are restored. A panel that is open already is kept, although
   another name makes the router activate every route again.

Moving, floating or resizing a panel changes the layout, and not the URL.
Opening or closing one also adds or removes its route. A layout is saved under
its name shortly after its last change, and before its window closes. What
changes while a layout is restored is not saved.

**The layout follows the document.** Each kind of document names its layout, and
a kind that names none has the one of scenes. The presets are together in
`FirstLayouts` of the composition root, because only it knows the panels of all
features, and nothing else says where a panel stands at first. Activating a
document of another kind saves the current layout and navigates from
`?layout=scene` to `?layout=material`. A window without a document keeps the
layout it has.

**A panel that a layout does not know**, such as one of a feature that came
after the layout was saved, is closed. The View menu shows it where the preset
has it. When the panel it would stand beside is closed too, it stands where that
one would.

What routing gives the editor:

- **Restore by a name.** A URL is enough to come back to a workspace, and it
  stays valid when a panel is moved. The Content Explorer restores its panes and
  selection from its own URL.
- **History.** A sequence of URLs is a back and forward history; the Content
  Explorer keeps one for its navigation.
- **Uniform composition.** View models are created through routes, placed in
  outlets, and receive `IRoutingAware` navigation calls.
- **Addressability.** A URL names a place (a panel, a folder, a document view)
  for deep links, restore and tests.

| Option                       | Where the layout is                       | Keeps                                                                                           | Costs                                                                                                          |
| ---------------------------- | ----------------------------------------- | ----------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------- |
| A: the URL names it (chosen) | In the layout store, under the name       | One owner of each thing; short URLs that stay valid; navigation, composition and addressability | A URL alone does not bring the layout to another computer                                                      |
| B: the URL contains it       | In the URL, encoded                       | One string has everything, and there is no store                                                | A URL that nobody can read, which each move and resize changes, and which has window positions of one computer |
| C: shell layout model        | In a tree of areas and docks of the Shell | Direct ownership of panels by the registry                                                      | Its own serializer and history, and a second composition path beside routing                                   |

Panel-internal navigation (the Content Explorer's panes and history) is routed
too.

A workspace preset is the first layout of a kind of document, with its name. It
says in the Shell's words where each panel stands: at a side, beside another
panel or among its tabs, how large it is, and whether it is minimized. The Shell
makes a layout of it, so a preset, a saved layout and a reset are restored in
the same way. `View.ResetLayout` puts the preset in the place of the saved
layout.

The layout store is on top of the editor's settings manager, as the other things
the editor remembers: in its database, as JSON, for each project and window
kind, under the name of the layout. Nothing of it goes into the project's files.
A layout that cannot be read is reported, and the preset is used. The place of a
window (position, size, state) is kept in the same way, under its kind, never
under a URL.

### 5.5 Contributions

Features register their contributions through their modules. A registry checks
them once: a duplicate id, or a reference to an unknown area, command or part,
fails.

| Contribution              | Content                                                                                                             | Registered by                                         |
| ------------------------- | ------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------- |
| `IFeatureModule`          | A feature's `Panels` and `Commands`, and its services, view models and views in each workspace window               | The feature, listed in the editor scope               |
| `PanelDescriptor`         | `Id`, `Title`, `ViewModelType`, `Multiplicity` (default `Unique`), `IconUri`, default area                          | The feature's `IFeatureModule.Panels`                 |
| `CommandDescriptor`       | `Id` (such as `Edit.Undo`), `Label`, `Category` (default `General`), `KeyGestures`, icon                            | The feature's `IFeatureModule.Commands`, or the Shell |
| `IDocumentEditorProvider` | A `DocumentEditorDescriptor`: the document kind, the editor factory, closable, pinned, pin lock, icon, one per area | The feature's session module                          |
| `IDocumentViewModule`     | The views of a feature's document editors, in every window that shows its documents                                 | The feature, listed in the editor scope               |
| `WindowKind`              | The name of its target, its page, Aura category, style with its menu, and whose position is kept (section 5.2)      | The composition root, in `EditorWindows`              |
| `WorkspacePreset`         | The name of a layout, and the panels and positions it has at first (section 5.4)                                    | The composition root, in `FirstLayouts`               |
| `ContextMenuContribution` | A context (`scene-node`, `asset`, `folder`), a group, an order and a command id                                     | The feature that runs the command                     |

A command's category is its menu in the menu bar
([workspace-title-bar.md](../proposals/workspace-title-bar/README.md) decision
8). A context menu is built from the context-menu contributions of its context,
so keys, toolbars, menus and context menus run the same commands with the same
enabled state.

### 5.6 Services offered to parts

| Service                                                | Shape                                                                                                                                                                                     | Scope   |
| ------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------- |
| `IPlacementService`                                    | `OpenDocumentAsync(asset, placement)`, `ShowPanelAsync(id, placement)`, `ShowPanelsAsync`, `SetPanelTitle`, `OpenWindowAsync(kind, preset)` (section 5.8)                                 | Window  |
| `IDocumentArea`                                        | The window's documents, the active one and its editor; opens a file once and shows it there; saves its documents and asks in its window                                                   | Window  |
| `IDocumentWindowEditor`                                | Implemented by an editor: receives `DocumentWindowServices` (window, area, commands, placement, asset reveal) while its tab is in a window                                                | Window  |
| `IPanelHost`                                           | A panel's host: `Current` (observable, null while hidden: window, dialog owner, navigate-out router, placement context), `IsShown`, `Title`, `Badge`, `Reveal()`, `Close()` (section 5.9) | Panel   |
| Context                                                | The active window, the active part and the active document per window, observable                                                                                                         | Editor  |
| `ICommandService`                                      | The window's commands; `Register(handler)` while a part lives; `CanExecute` and `ExecuteAsync` by id from a context element; key bindings per window frame                                | Window  |
| `IDocumentService`                                     | Every open document's editor; saving, saving before an operation, reloading, following relocated files                                                                                    | Session |
| `IHistoryService`                                      | The session's global history; each document has its own                                                                                                                                   | Session |
| `IUnsavedDocuments`                                    | Which inputs have unsaved changes, for the cook, Play, relocations and the asset feed                                                                                                     | Session |
| `IDocumentClosePrompt`, `IDocumentConfirmations`       | The close prompt and the confirmations of documents, in the window given with each call                                                                                                   | Editor  |
| `ICloseAndExit`, `IWindowCloseParticipant`             | Closing windows and exiting (section 5.7)                                                                                                                                                 | Editor  |
| Clipboard and drag                                     | Typed payloads, session scoped, bridged to the system clipboard; Cut, Copy, Paste and Delete act on the active part's selection                                                           | Session |
| Activity                                               | Long-running work with progress, shown by the frame and by notifications                                                                                                                  | Editor  |
| `INotificationService`                                 | Section 5.10                                                                                                                                                                              | Editor  |
| `IAssetReveal`, `IProblemReveal`, `ICookedInspections` | Ports the Shell declares and features implement: the Content Explorer reveals an asset, Problems a problem, the Cooked Inspector opens an inspection                                      | Window  |
| `IDesktopIntegration`                                  | Copy text, show in File Explorer, move to the Recycle Bin                                                                                                                                 | Window  |
| `IPaletteSource`                                       | Implemented by a feature: completes and runs the lines of the command palette                                                                                                             | Session |
| `IToolWindows`                                         | Shows a tool beside a window: one of a kind for each window, in the front when it is open already                                                                                         | Session |
| `IEngineVariables`                                     | Implemented by a feature: shows the dialog of the engine's variables in a window, for the editors whose viewports lead to it                                                              | Session |
| `ICodeEditorService`                                   | Opens scripts and input files in the user's code editor, over the project folder (`IProjectFolder`)                                                                                       | Window  |

A command goes from the part the user works in outwards, then to the active
document's editor, then to the handlers registered with the window's command
service. Text entry keeps its own Undo.

**Keys belong to the editor's windows.** A window's frame binds the keys of its
commands, and gets only what Windows sends to that window. The editor asks for
no key of the whole system: what is pressed in another program stays there. In a
text field, a key runs a command only when its gesture says that it works in
text, as that of the command palette does.

**The command palette** is one for each window of a session.
`View.CommandPalette` (Ctrl+Shift+P) shows it over the window. It completes what
is typed, keeps the lines typed before, and goes after every line. It does not
know what a line means: the session's `IPaletteSource` completes and runs it.
The engine's commands and variables are
[its source](../preview/engine-console/README.md#the-palette) today.

Example: the Scene Inspector is focused and the user presses Ctrl+Z. The
window's key binding runs `Edit.Undo`; the Inspector has no Undo handler, so the
command reaches the active document's editor, which undoes the scene document's
history. Undo works the same from every part in every window, and the menu bar
shows the same enabled state.

**A tool window** shows a tool beside a window of the session, such as the
[engine's variables](../preview/engine-console/README.md#the-variables-dialog).
A feature describes it with a `ToolWindowKind` and asks `IToolWindows` for it;
one that is open already comes to the front as it is, so a window has at most
one of a kind. It is Aura's [tool window](../../../Aura/README.md#tool-windows):
it belongs to the window it was opened from, stays above it, and is minimized
and closed with it. It opens where the last of its kind was closed.

### 5.7 Close and exit

`CloseAndExit` is the only handler of Aura's `WindowClosing`. A participant
(`IWindowCloseParticipant`) declares its `WindowCloseLevel` (`Document`,
`Window`, `Session`, `Application`) and prepares a close; the close runs in
three phases, in level order:

1. **Prepare.** Each participant may veto or prompt and returns a
   `WindowCloseStep`. One prompt lists every dirty document of what closes.
2. **Commit.** Only when every participant prepared, each step commits:
   documents close, panels detach, windows close. A commit that returns false
   keeps the window open.
3. **Finalize.** The window's scope ends, then, when the editor exits, the
   session closes and the engine shuts down.

Participants by level: the window's documents (`WindowDocumentsClose`) and an
empty document window's own close; the window's scope (`WindowScopeClose`) and
what the editor keeps, which is written before the window goes
(`KeptStatesClose`); the composition root's window placement, its return to the
Start window when a session's last workspace window closes
(`SessionWindowClose`), and the editor's exit when its last window closes
outside a session (`EditorExit`). Closing the last workspace window of a session
returns to the Start window instead of exiting; the Start window opens before
that window closes, so the editor always has a window. Exiting is closing the
Start window or an explicit command. A window that belongs to another one does
not count when the last window is looked for: it closes with its owner, and
keeps no editor open.

### 5.8 Window placement

Every request that results in something appearing in a window (opening a
document, showing a panel) carries one `WindowPlacement`, and the editor
supports all of its cases:

| Placement          | Meaning                                                                               |
| ------------------ | ------------------------------------------------------------------------------------- |
| `RequestingWindow` | The window that raised the request; the default for callers that do not say otherwise |
| `Window(WindowId)` | A specific existing window                                                            |
| `NewWindow(kind)`  | A new window of a kind (workspace window, document window, panel window)              |

- The placement service resolves the value to a target window, creating it from
  its kind for `NewWindow` and joining it to the session
  ([scope-topology.md](scope-topology.md) 5.7). `RequestingWindow` comes from
  the requesting part: its window's scope, or its `IPanelHost.Current`.
- A `Window(WindowId)` that no longer exists falls back to the requesting
  window, then to any workspace window of the session, and publishes a visible
  operation result; it never fails silently.
- Delivery is resolve-and-deliver: the placement service resolves the target,
  then hands the request to that window's document area or layout. Nothing is
  broadcast and filtered by window.
- Aura supports every case, and the placement value is the only thing a caller
  chooses; the editor does not pick one policy and refuse the others.

### 5.9 Panels across windows

A unique panel has exactly one view model, owned by the session, and exactly one
view at a time, hosted by any window or by one that belongs to it. The session's
`IPanelRegistry` is the only way a panel view appears.

| Request                                    | Result                                                                                                                                                       |
| ------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Show, panel never created                  | Creates the view model and its panel scope once, then attaches a view at the resolved placement                                                              |
| Show, panel hidden                         | Attaches a new view of the retained view model at the resolved placement: the last remembered placement, else the requesting window                          |
| Show, panel visible, no explicit target    | Reveals and focuses it where it is; never creates a second view                                                                                              |
| Show, panel visible, explicit target (5.8) | **Moves** it: detaches the view from the old host, attaches a new view to the target; the view model and panel scope are untouched                           |
| User closes the panel                      | Detaches and destroys the view; the view model and its state stay, and the placement is remembered                                                           |
| User floats the panel, or puts it back     | The docker shows it in a window of its own, which belongs to the workspace window, or in its place again. Its view, view model and panel scope stay the same |
| Host window closes                         | Panels hosted there are detached as when closed; no panel is destroyed                                                                                       |
| Project session closes                     | All panels are detached, then disposed by the registry in reverse creation order                                                                             |

```mermaid
stateDiagram-v2
    [*] --> Absent
    Absent --> Hidden: first Show creates view model and panel scope
    Hidden --> Shown: Show attaches a view at the placement
    Shown --> Shown: Show with an explicit target moves the view
    Shown --> Hidden: close, host window closed
    Hidden --> [*]: session closed
    Shown --> [*]: session closed (detach, then dispose)
```

Rules:

- **The view model never knows its window.** It receives an `IPanelHost` whose
  `Current` (nullable, observable) exposes the window showing it. Dialogs, drag
  and navigation read it at call time; nothing caches a `WindowId` or a window
  router.
- **Hidden panels do no UI work.** Panels suspend subscriptions that only serve
  the view when hidden. State that must survive (filters, navigation history,
  selection) stays in the view model.
- **A panel module has two parts.** The panel scope is a sibling of the window
  scope, so the window's view locator cannot see a view registered in it: a
  session part (view model, state, local router services) and a window part (the
  top-level view type and its view-only dependencies), registered into whichever
  window shows the panel.
- **A floating panel is still the window's.** It stays in the workspace window's
  scope and docker, the keys of the window's commands work in it, and it closes
  with that window.
- **The view is transient and stateless,** created by the hosting window's view
  locator from the view model.
- **Routes name the panel, the registry owns it.** The window's routes keep
  naming the panel's view model type, and the window resolves the session's
  instance through its parent. The panel's view model carries
  `[RetainedViewModel]`, so a window's outlet detaches it without disposing it,
  and the registry is its only disposer. The dock loader asks the registry to
  attach instead of creating the view model, so a restored layout or a stale
  route cannot create a second panel: the registry refuses a second attachment
  and moves instead.
- **A move during an operation is safe.** The view model owns the operation, not
  the view; a moved or hidden host cancels only view-bound work.
- **A host that cannot perform a move** reports a visible failure and keeps the
  panel where it is.

### 5.10 Notifications

Any UI part can raise a notification, and every service reaches the user through
it indirectly. The user sees a notification as a toast in an editor window,
finds it later in the Notification Center, and receives it as a Windows
notification when no editor window is in the foreground.

The contract is the Shell's, beside its implementation and every presentation.
Feature modules reference the Shell, so every part can post.

```csharp
public interface INotificationService
{
    NotificationHandle Post(NotificationRequest request);
}

public sealed record NotificationRequest(
    NotificationSeverity Severity,          // Info, Success, Warning, Error
    string Title,
    string? Message = null)
{
    public string? Source { get; init; }                 // module or part id
    public string? GroupKey { get; init; }               // coalesces repeats
    public NotificationScope Scope { get; init; }        // Editor, Session, Window
    public IReadOnlyList<NotificationAction> Actions { get; init; } = [];
    public NotificationUrgency Urgency { get; init; }    // Normal, High
    public Guid? OperationId { get; init; }              // links an operation result
}

public sealed record NotificationAction(string Label, string CommandId, string? Argument = null);

public sealed class NotificationHandle
{
    public Guid Id { get; }
    public void Update(NotificationRequest request);     // progress, final state
    public void Dismiss();
}
```

- Actions name commands, not delegates. A command id with a string argument
  survives a Windows notification activation, which can arrive after the toast
  is gone; the command service resolves it in the current context.
- `Post` is callable from any thread; the Shell marshals presentation to the
  right dispatcher. A `Window` scope targets the window of the posting part
  (from its window's scope or `IPanelHost`); the others target the active editor
  window.
- **Attention is presentation policy.** A domain service reports what happened
  through the contracts it has. A Shell policy turns selected operation results
  into notifications (failures, partial successes and results with a primary
  action), linked by `OperationId`, so existing publishers get toasts without
  change. An event that needs the user's response (a file changed on disk) is
  raised by its service as its own event; the feature that owns the related UI
  posts the notification with the right actions. The service never learns about
  toasts.

| Surface              | Behavior                                                                                                                                                                                                                                                          |
| -------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Toast                | In the target window's frame, stacked in a corner, at most three visible. Info and Success dismiss after a few seconds, Warning after longer, Error stays until dismissed. A repeat with the same `GroupKey` updates the toast. Announced to assistive technology |
| Notification Center  | A passive panel (`Oxygen.Editor.NotificationCenter`) listing the history, filterable by severity and source, with an unread count in the frame. Editor-scoped, bounded; a session's notifications keep their entries, with actions disabled once the session ends |
| Windows notification | When no editor window is in the foreground, notifications of High urgency or Warning and above go to Windows through the Windows App SDK app notifications. Activating one restores the editor window and runs the action                                         |

User settings control the Windows notification threshold and a do-not-disturb
mode (for example while playing a scene).

**Banner or notification.** What the user should act on now, and stays true
until they do, is a banner where it applies: the engine has stopped, a file
changed on disk. A banner offers the next best action, and cannot be closed.
What the user only needs to see, and can then forget, is a notification. No bar
has a close button: needing one means that it is a notification.

Operation results stay the diagnostic record of an operation, and every result
still goes to Output. Output is the log, Problems the list of persistent
problems, and the Notification Center the history of attention requests. A
"Details" action opens Output filtered to the linked operation.

### 5.11 What the Shell needs from the libraries

| Library | Property                                                                                                                                                                                            | Why                                              |
| ------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------ |
| Docking | Docks, dockables, their places, ids and the docking maneuver per `IDocker`                                                                                                                          | Two workspaces use the same panel ids            |
| Docking | Floating docks, and a host for Aura's windows (`Aura.Docking`)                                                                                                                                      | Panel windows (5.9)                              |
| Routing | `[RetainedViewModel]` and `RoutedViewModels.Release` in the router, outlets and Aura's `RoutedWindow`; runtime routes found by outlet; change-set deletes release; `NavigationError` per navigation | Retained and routed panels, diagnosable failures |
| Routing | Window targets created by the window-kind factory                                                                                                                                                   | Several windows of one kind (5.2)                |
| Aura    | Window categories, metadata and the per-window tab source; tab drag between windows (`DocumentTransfers`, `IDocumentWindowFactory`)                                                                 | Window kinds and document windows                |
| Aura    | A dialog gate per window                                                                                                                                                                            | A dialog in one window must not block the others |
| Aura    | An overlay layer in the window frame                                                                                                                                                                | Toasts                                           |

## 6. Ownership

| Folder of `Oxygen.Editor.Shell` | Owns                                                                                                                    |
| ------------------------------- | ----------------------------------------------------------------------------------------------------------------------- |
| `Contributions/`                | Feature modules, panel descriptors, editor providers, document view modules and their registry                          |
| `Documents/`                    | The document service, each window's document area and tabs, histories, closing, prompts, banners                        |
| `Commands/`                     | Command descriptors, the window's command service, key bindings and context menus                                       |
| `Palette/`                      | The command palette of a window, the lines typed before, and the port of what completes and runs them                   |
| `Windows/`                      | Window kinds and their factory, tool windows, placement, the context service, reveal ports, close and exit              |
| `Layout/`                       | The docking workspace: its host, dock views and layout, the routes of its panels, the layout store, the Docking adapter |
| `Panels/`                       | The panel registry and `IPanelHost`                                                                                     |
| `Activity/`                     | Long-running work and its progress                                                                                      |
| `Desktop/`                      | File Explorer, Recycle Bin, the clipboard and drag service, the external code editor                                    |
| `Notifications/`                | The notification service, result policy, toasts and Windows delivery                                                    |

The Shell's modules register into each layer: `ShellModule` (editor),
`ShellSessionModule` (session), `ShellWindowModule` and `DockingWindowModule`
(workspace window), `ShellDocumentWindowModule` (document window). The Shell
composes none of them; the composition root lists them.
`Oxygen.Editor.NotificationCenter` owns the notification history panel.

## 7. Data Contracts

The descriptors of section 5.5, the placement values of section 5.8 and the
notification request of section 5.10.

## 8. Commands, Services, Or Adapters

`ShellCommands` declares the Shell's own commands: Undo, Redo, Cut, Copy, Paste
and Delete (`Edit.*`), Frame Selection, Frame All and Command Palette
(`View.*`), and Reset Layout (`View.ResetLayout`, not built). The Docking
placement adapter (`DockingPlacementService`) implements `IPlacementService` for
the workspace window, and `DocumentWindowPlacement` for a document window.

## 9. UI Surfaces

The document area (`DocumentAreaView`) with its missing-file and changed-on-disk
banners, the close prompt, the command palette, tool windows, panel windows,
toasts and the Notification Center.

## 10. Persistence And Round Trip

The layout store keeps layouts in the editor's database, per project, window
kind and name, with the place of every panel. Window placement is kept per
window kind and instance, and that of tool windows per kind. The code editor
choice is a per-user setting, and so are the lines typed in the command palette.

## 11. Live Sync / Cook / Runtime Behavior

None. `IUnsavedDocuments` is how the cook, Play and relocations ask about
unsaved changes ([editor-documents.md](../documents/editor-documents.md) 5.3.3).

## 12. Operation Results And Diagnostics

The Shell publishes the failures of its own operations (a save that failed, a
Start window that did not open, a placement that fell back) as operation
results, and presents results through the notification policy.

## 13. Dependency Rules

- The Shell references foundation modules only: Aura, Docking, Routing,
  `DroidNet.Composition`, `DroidNet.Documents`, TimeMachine,
  `Oxygen.Editor.Documents`, `Oxygen.Editor.Data`, `Oxygen.Editor.Routing`,
  `Oxygen.Managed.Core` and `Oxygen.Managed.Assets`.
- Features reference the Shell; domain modules never do.
- No feature references Aura windowing, Docking, window routing or `WindowId`.

## 14. Validation Gates

The Shell's unit and UI tests cover the document service, areas and tabs,
closing and the close negotiation (`CloseAndExitTests`), commands, the command
palette and placement. The composition root's tests cover its close participants
(`EditorCloseTests`).

## 15. Open Issues

1. The editor runs unpackaged. App notifications for unpackaged Windows App SDK
   applications need registration at startup and activation handling in
   `Program`; the requirements of the version in use are to be confirmed.
2. Notification history persistence across editor restarts.
3. Where user notification settings live (`KeptState`, for the user).
4. Status bar and user key bindings are not designed.
