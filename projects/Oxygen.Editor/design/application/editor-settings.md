# Editor settings

- **Purpose:** What each setting of the editor does, its defaults, when it takes
  effect, and where the user changes it.
- **Status:** Partly built. Hiding an object saves the choice, and the viewport
  still draws it: [ED-M09](../../plan/ED-M09-v01-gaps-and-blocking-issues.md),
  items 35 to 37.
- **Reviewed:** Not yet

Who owns a setting, where it is stored and who may change it is in
[settings scopes](settings-scopes.md). The sections keep the numbers that other
documents cite.

## 5.1 Workspace visibility storage and lifetime

WorldEditor owns the typed `WorldEditor/SceneInteraction` setting through
`SceneNodeInteraction` and `KeptState`. Use `SettingContext.Project` with the
canonical project root. The payload contains the project ID and a map of scene
IDs to explicit hidden-node IDs, locked-node IDs, the Explorer's category
filter, the nodes whose rows the author left open, and the selection. A row that
a search or a selection opened is not the author's choice and is not kept. A
scene opens with the selection it had, without the nodes that are gone. Identity
is the stable authored node ID, not its name or row; an instanced node, which
has no node ID of the scene, is identified by its instance root's ID and its
node path ([scene instances](../scenes/scene-instances.md) section 6.2). One
coordinated service serializes writes and suppresses stale project/scene
restoration. The data store is user-local; no interaction state is written to
scene documents, authoring mounts, cooked output or validation requests.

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

## 5.2 Viewport state storage and lifetime

Viewports owns the typed `WorldEditor/SceneViewports` setting through
`ViewportStateService` and `KeptState`, with `SettingContext.Project` on the
canonical project root, as in §5.1. The scene editor and the Model Editor both
keep their panes there: a model's preview scene is identified by the model's
source identity, so its camera survives renames. The versioned payload contains
the project ID and a map of scene IDs to the layout, the focused pane index, and
per pane (by layout index) the editor camera position, rotation and orbit focus
point, view preset, orthographic size, camera control mode and viewed scene
camera node ID. Identity is the stable authored node ID.

`KeptState` writes shortly after the last change of navigation, layout, preset,
mode or camera assignment, and before a window closes. A scene that changed
while the record was read is newer than the stored one. An unreadable or
unsupported payload is discarded with a warning. Nothing is written to scene
documents, history, authoring mounts, cooked output or validation requests.

## 5.3 Transform tool preferences

Viewports owns the typed `WorldEditor/TransformTools` setting through
`TransformToolSettingsService` and `KeptState`, with `SettingScope.Application`,
so the choice follows the user across projects. The versioned payload holds the
snap toggle, the translation, rotation and scale increments and the World/Local
space. Invalid increments are ignored; an unknown version is discarded and the
defaults apply. The active tool is per scene and not persisted. Nothing is
written to scene documents, history or cooked output.

## 5.4 Ground grid preferences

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

## 5.5 Play session preferences

`PlaySessionSettingsService` owns the typed `WorldEditor/PlaySession` setting
with `SettingScope.Application`: player window width and height, VSync, and
frame cap (off or frames per second). The Play split button's dropdown edits it
([script authoring](../asset-editors/script-authoring.md#play-control)); each
edit is saved at once and restored when the editor starts. The next player
starts with these values, and a running one follows them. A stored value outside
its range restores its default. Nothing is written to scene documents, history
or cooked output.

## 6.2 Project preview preferences

LivePreview's `PreviewSettingsService` owns the embedded engine's settings for
the active project: VSync, an optional frame-rate cap, whether idle viewports
render every frame, and native log verbosity. The defaults are **VSync on**,
**no cap** (the cap value, kept while off, starts at 60), **idle viewports
render on change** and **Error (`-2`)**; the editor imposes no frame rate of its
own. Preferences saved before these settings existed restore with these defaults
and keep their log verbosity. Every scene tab binds to the same service; edits
apply through `IEngineService` and save automatically using `KeptState`, key
`WorldEditor/Preview`, with `SettingContext.Project` for the canonical,
case-insensitive Windows project root. The payload includes the project ID; a
different project reusing that path starts with defaults.

These are personal editing preferences, stored in the user-local SQLite
database. They never dirty scenes, enter `Project.oxy`, affect cooking or travel
with a copied project. Pause and single-step state remain temporary.

Restore before `StartAsync`, or before mounting the next project when the engine
is already running. A retired workspace's delayed load cannot change the active
runtime. Native startup uses the same defaults; startup JSON and CVar archives
do not own these toolbar preferences.

Each write retains the originating project and accepted values. Of the changes
of a slider only the last one is written, shortly after it; closing a scene
commits focused input, then drains pending writes before workspace teardown. A
rejected runtime write keeps the previous displayed value and publishes a
`Runtime.Settings.Apply` failure. A storage failure keeps the live value and
reports “Applied for this session, but could not save.” Load failures use the
defaults and publish the error. Both paths log the exception and project
identity.

## 6.3 Editor preferences (`IEngineStartupSettings`)

Read once at engine `InitializeAsync`. Editing the preference between sessions
is allowed via existing `ISettingsService` pathways but is not part of the
inspector. V0.1 does not add a settings panel for these preferences.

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
  setting ([§5](settings-scopes.md#5-setting-placement);
  [application density](../proposals/application-density/README.md)).

V0.1 does not introduce a generic Settings panel.
