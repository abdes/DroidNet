# Viewport and tools

Status: `review`

## 1. Purpose

Define the ED-M02 viewport design: live embedded viewport presentation for the
scene layouts, editor camera defaults/framing, runtime settings surface, and the
boundary between current stabilization work and later authoring tools. ED-M08.V1
owns multi-viewport layouts and the camera preview inset; ED-M08.V2 owns
viewport state persistence.

Selection highlights, transform gizmos, node icons, picking, and advanced
overlays are planned for ED-M08.4–M08.6. They are intentionally not ED-M02
blockers.

## 2. PRD Traceability

| ID            | Coverage                                                                                                                    |
| ------------- | --------------------------------------------------------------------------------------------------------------------------- |
| `REQ-025`     | A live embedded viewport renders the active scene.                                                                          |
| `REQ-027`     | Every scene layout and the camera preview inset are stable (ED-M08.V1).                                                     |
| `REQ-028`     | Each viewport presents to its surface (ED-M08.V1); layout and camera state survive reopening (ED-M08.V2).                   |
| `REQ-030`     | Partial: ED-M02 verifies the active scene is visibly rendered in the embedded viewport; full preview parity remains ED-M08. |
| `SUCCESS-003` | Users can see the scene in the editor viewport.                                                                             |
| `SUCCESS-005` | Live viewport is stable enough for later authoring work.                                                                    |

## 3. Architecture Links

- `runtime-integration.md`: runtime lifecycle, surface leases, engine views,
  settings, and diagnostics.
- `documents-and-commands.md`: later owner of command/selection integration.
- `scene-explorer.md`: later owner of hierarchy selection that viewport tools
  will consume.
- `diagnostics-operation-results.md`: visible viewport/runtime failures.

## 4. Current Baseline

The current editor has:

- a WorldEditor workspace route with a center renderer outlet.
- the Shell's `DocumentAreaViewModel` and `SceneEditorViewModel` hosting scene
  documents.
- `SceneEditorViewModel` creates `ViewportViewModel` instances according to
  `SceneViewLayout`.
- layout menus for one, two, three, and four pane variants.
- `Viewport.xaml.cs` attaches `SwapChainPanel` instances to runtime surface
  leases.
- each viewport can create a native editor view after surface attach.
- every viewport clears to one neutral colour.
- camera preset menu entries call runtime view camera preset APIs.
- FPS and logging verbosity controls read/write through `IEngineService`.
- initial layout creation is deferred until `SceneLoadedMessage` to avoid
  creating views before the scene exists in the engine.

Known ED-M02 gaps:

- several later tool concepts are present in UI names/menus but are not
  production-ready authoring tools.
- frame-all/frame-selected commands are not yet explicit user workflows.
- runtime/viewport failures are logged more reliably than they are presented.
- multi-view validation is deferred out of ED-M02.

Three-pane variants are existing UI but are not ED-M02 validation targets unless
the implementation touches them. If they remain exposed, they must not
catastrophically regress; correctness evidence is required only for the
supported single viewport layout in ED-M02.

## 5. Target Design

ED-M02 target viewport flow:

```mermaid
flowchart LR
    SceneLoaded[Scene Loaded]
    Layout[Scene View Layout]
    VM[Viewport VM]
    View[Viewport Control]
    Surface[Runtime Surface Lease]
    EngineView[Native Editor View]
    Presented[Visible Presented View]

    SceneLoaded --> Layout
    Layout --> VM
    VM --> View
    View --> Surface
    Surface --> EngineView
    EngineView --> Presented
```

Target invariants:

1. Viewports are created only after the scene is available to the runtime.
2. Each visible viewport has one viewport ID, one surface lease, and at most one
   assigned engine view.
3. Hidden/removed viewports release their engine view and surface lease.
4. Layout changes update viewport metadata before surface/view requests rely on
   index/primary flags.
5. Every layout routes each pane to its own surface.
6. The editor camera is owned by the runtime/editor view, not by scene camera
   authoring data.
7. ED-M02 framing means the default camera observes authored content after load;
   explicit frame commands are ED-M08.4–M08.6.
8. Runtime settings controls reflect service state and fail visibly.
9. Viewport UI remains responsive while attach/resize/create work is async.

## 6. Ownership

| State Or Behavior                                   | Owner                                        |
| --------------------------------------------------- | -------------------------------------------- |
| Scene document layout metadata                      | WorldEditor scene document metadata          |
| Viewport collection and layout selection            | `SceneEditorViewModel`                       |
| Viewport identity, index, primary flag, clear color | `ViewportViewModel`                          |
| `SwapChainPanel` lifetime and size events           | `Viewport` WinUI control                     |
| Surface lease                                       | `Oxygen.Editor.Runtime`                      |
| Engine view ID                                      | Runtime result stored by `ViewportViewModel` |
| Runtime camera preset calls                         | `ViewportViewModel` through `IEngineService` |
| Runtime FPS/logging settings                        | Scene editor UI through `IEngineService`     |
| Selection/picking/gizmos                            | ED-M08.4–M08.6 LLD scope, not ED-M02         |

## 7. Data Contracts

### Viewport Layout

`SceneViewLayout` describes the requested pane arrangement, from one to four
panes. ED-M02 validated one pane; ED-M08.V1 qualifies every variant.

### Multi-Viewport Layouts

- Each pane holds one surface lease and one engine view. A layout change creates
  and releases only the panes that change and keeps the surviving panes' state.
- The lease and the view belong to the engine that runs. When it ends, the pane
  forgets both and asks that engine nothing more. When an engine runs again and
  has the pane's scene, the pane takes new ones from it, and its cameras are as
  they were. Before that, the engine refuses a view.
- Panes are independent: editor camera, view preset, orthographic size, camera
  control mode and viewed scene camera are per pane. A camera piloted in one
  pane moves live wherever it is shown; one pane at a time pilots a given
  camera.
- Each document has one focused pane. Keyboard shortcuts, frame commands, Scene
  Explorer camera commands and Align to View act on it. Pointer input goes to
  the pane under the pointer and focuses it.
- Selecting a camera node shows a camera preview inset in the focused pane,
  rendered through that camera with its framing. It is composed through the
  engine's destination viewport and z-order, is excluded from the host view's
  metering, and hides when the camera is deselected or already viewed by the
  pane.
- The inset is its own engine view that presents nothing alone: it names its
  host view, takes 30% of the host surface in the bottom-right corner, is
  composed as a layer over the host's image, receives no input, and does not
  render while the surface is too small for it.
- A pane owns its view's lifetime and keeps its camera state while it has no
  view. Before a view is released (dock move, document switch, maximize) the
  pane reads the editor camera back; view creation carries the preset, editor
  camera and viewed scene camera, so the new view is correct on its first
  presented frame.
- Maximize is presentation only: the layout and pane indexes are unchanged, and
  the hidden panes release their views but keep their state.

### Viewport Identity

Each viewport has:

- owning document ID.
- stable viewport ID for the current viewport instance.
- zero-based layout index.
- primary viewport flag.
- assigned native view ID, invalid when no view exists.
- neutral clear colour, shared by every pane.

Viewport IDs are runtime/session state and are not persisted as authoring data.

### Camera State

ED-M02 camera state is runtime/editor-view state:

- perspective/default view.
- orthographic preset requests where already exposed.
- initial camera framing generated by the runtime/editor view.

Each viewport also renders, independently, either its editor camera or an
authored scene camera:

- **Look through.** The camera menu lists every node with a perspective or
  orthographic camera (rebuilt when the menu opens). Picking one renders the
  viewport through it with its own projection and aspect policy, so Fixed
  cameras show bars. Picking any editor item returns to the editor camera, which
  kept its pose. The runtime resolves the node by id every frame: a deleted node
  falls back to the editor camera and an undone delete restores the view.
- **Pilot.** While looking through a camera, Pilot Camera makes navigation move
  it. The editor camera takes the camera's world pose and is navigated as usual
  (orbit, fly and pan work for orthographic cameras too); the scene camera
  follows it every frame in its parent's space, and the wheel resizes an
  orthographic camera. When no button or key is held and input pauses, the
  gesture is committed as one undoable transform edit (plus one orthographic
  size edit when the size changed). Stopping the pilot commits first and keeps
  looking through the camera; the editor camera stays at the camera's pose.
- **Align to view.** Align Selected Camera to View (`Ctrl+Shift+F`) moves the
  selected camera to the viewport's editor camera as one undoable edit, and
  takes the view's orthographic size for an orthographic camera when the view is
  orthographic. It requires the viewport to show its editor camera.
- Locked cameras cannot be piloted or aligned.
- Scene Explorer offers Look through camera / Return to editor camera, Pilot
  camera / Stop piloting camera and Align camera to view on a camera node; they
  act on the active (focused) viewport of the active scene document.

### Runtime Settings Surface

ED-M02 viewport-adjacent settings:

- target FPS.
- native logging verbosity.
- simple view/preset menu state where already present.

Controls must not pretend a setting applied if `IEngineService` rejects it.
Rejected writes publish `Runtime.Settings.Apply` / `Settings` diagnostics,
appear in the output/log panel, and appear inline near the control when the
scene editor settings surface is visible.

## 8. Commands, Services, Or Adapters

ED-M02 commands and service calls:

| User/UI Action            | Owner                  | Runtime Interaction                               |
| ------------------------- | ---------------------- | ------------------------------------------------- |
| Open scene document       | document/workspace     | scene sync happens before layout creation.        |
| Restore/change layout     | `SceneEditorViewModel` | create/remove viewport VMs.                       |
| Viewport loaded           | `Viewport` control     | attach surface lease, create engine view, resize. |
| Viewport unloaded/removed | `Viewport` control     | destroy engine view, dispose lease.               |
| Engine ended              | `ViewportViewModel`    | forget engine view and lease.                     |
| Scene in a new engine     | `ViewportViewModel`    | attach surface lease, create engine view, resize. |
| Pane/window resized       | `Viewport` control     | debounce and resize surface lease.                |
| Camera preset selected    | `ViewportViewModel`    | call `SetViewCameraPresetAsync`.                  |
| FPS changed               | scene editor UI        | write `IEngineService.TargetFps`.                 |
| Logging verbosity changed | scene editor UI        | write `IEngineService.EngineLoggingVerbosity`.    |

Command-based scene mutation, undoable transform tools, and selection tools are
deferred to ED-M03/ED-M08.4–M08.6.

## 9. UI Surfaces

ED-M02 UI surfaces:

- viewport content area.
- viewport toolbar/menus for layout and view presets.
- scene editor FPS/logging controls.
- output/log panel diagnostics.

Failure presentation:

- fatal runtime startup/surface/view failure should be visible near the
  workspace or viewport.
- non-fatal resize/create warnings may be visible in the output/log panel.
- missing cooked roots should be visible as a warning when geometry/material
  assets may not resolve. Full cooked-index and content-pipeline behavior is
  ED-M07 scope.

## 10. Persistence And Round Trip

Persisted:

- per scene, as user-local workspace state (ED-M08.V2, settings architecture
  §5.2): the layout, the focused pane, and each pane's editor camera pose and
  orbit focus, view preset, orthographic size, camera control mode and viewed
  scene camera. Pilot is not restored: the pane reopens looking through the
  camera. A missing camera falls back to the editor camera.
- workspace layout.
- runtime/editor settings through their settings service.

Not persisted:

- viewport IDs.
- assigned engine view IDs.
- active surface leases.
- the maximized pane and the camera preview inset.

Restart behavior:

- opening the project/workspace recreates the runtime.
- opening/restoring a scene recreates viewport VMs.
- each loaded viewport attaches a new surface and creates a new engine view.

## 11. Live Sync / Cook / Runtime Behavior

ED-M02 depends on runtime presentation. It does not own live scene mutation
sync, cooking, or asset import.

Required ordering:

1. Project context is active.
2. Workspace starts runtime.
3. Workspace refreshes cooked roots using the existing runtime mount path.
4. Scene is loaded/synchronized into runtime.
5. Scene editor creates/restores layout.
6. Viewport controls attach surfaces and create views.
7. Viewports resize to measured panel sizes.

If a later step fails, earlier successful state remains valid where possible.
For example, missing cooked roots do not prevent the workspace from opening, but
may prevent asset-backed geometry/materials from rendering. ED-M02 only requires
the warning and ordering; cook orchestration and cooked-index policy belong to
later content-pipeline milestones.

## 12. Operation Results And Diagnostics

ED-M02 viewport operation kinds:

- `Runtime.Surface.Attach`.
- `Runtime.Surface.Resize`.
- `Runtime.View.Create`.
- `Runtime.View.Destroy`.
- `Runtime.Settings.Apply`.
- `Runtime.View.SetCameraPreset`.
- `Viewport.Layout.Change`.

Failure domains:

- `RuntimeSurface`.
- `RuntimeView`.
- `Settings`.
- `WorkspaceRestoration` for restored layout issues.

Diagnostics must include document ID and viewport ID when available. Runtime
view ID should appear only in technical details/logs because it is not stable
authoring identity.

`Viewport.Layout.Change` is a user action, but ED-M02 does not require a success
result for every successful layout switch. Layout failures publish a result only
when the change cannot be applied, restoration fails, or runtime surface/view
work fails.

## 13. Dependency Rules

Allowed:

- WorldEditor viewport UI depends on `Oxygen.Editor.Runtime`.
- Viewport UI may use WinUI controls and `SwapChainPanel`.
- Viewport VM may store runtime-assigned view ID as session state.

Forbidden:

- Viewport UI must not call C++/CLI interop directly.
- Viewport IDs or view IDs must not be serialized into scene authoring data.
- Scene camera components must not be mutated by editor camera navigation,
  except while the user pilots that camera; pilot gestures and Align to view
  reach the document only as undoable authoring edits.
- ED-M02 must not introduce selection/gizmo-specific dependencies.
- Layout changes must not depend on log parsing to decide whether presentation
  succeeded.

## 14. Validation Gates

ED-M02 viewport validation is complete when:

- one-pane scene viewport renders the active scene.
- multi-viewport validation is recorded as deferred, not as an ED-M02 gate.
- the supported live viewport can be correlated to a distinct document/viewport
  ID in logs.
- resizing the workspace or split panes keeps viewports correctly scaled and
  non-overlapping.
- closing/reopening a scene releases old surfaces/views and creates new ones.
- default editor camera observes authored content without clipping the whole
  scene.
- camera preset menu calls do not fault the runtime.
- FPS/logging controls apply or produce visible diagnostics.

Evidence must include manual single-viewport notes or screenshots, logs showing
the document/viewport ID, and targeted tests for pure layout/metadata helpers
where practical.

## 15. Closed V0.1 Decisions

ED-M02 remains the recorded presentation/lifecycle baseline. ED-M08.4–M08.6
implements the interaction contract below and consumes ED-M07A's
command/session/diagnostic mechanism. ED-M08.V1 qualifies every multi-pane
layout; until it does, a crash-prone mode does not qualify as supported.

## 16. V0.1 Viewport Interaction Contract

### Navigation And Focus

The perspective camera orbits in the Turntable (default) or Trackball style.
Alt+left drag orbits, a middle drag pans (with or without Alt), Alt+right drag
dollies and the wheel zooms. Holding the right button flies in either style: the
mouse looks, WASD moves, Q/E move down and up, Shift moves faster and the wheel
sets the fly speed instead of zooming. WASD/QE move only while the right button
is held, so the bare letters stay editor shortcuts; the arrow keys move the
camera without it. Flying carries the orbit pivot along at its distance, so a
later orbit turns around what the camera now faces. Home resets the view. These
are the existing native EditorViewport navigation feature families.
Focus/capture routes input only to the active viewport. Release capture and held
keys on focus loss, document change, publication pause, cancellation and
viewport destruction. Navigation never mutates authored camera components or
adds scene undo entries, except in the explicit pilot mode described in Camera
State.

Frame Selected (`F`) frames the combined world bounds of the selected nodes and
their descendants. With no selection, the pane shows a brief notice and the view
is unchanged. Frame All (`Shift+F`) frames all visible scene content. Framing
keeps the view direction, uses a 10% margin with the current aspect/FOV and
moves the editor camera with a short eased transition that navigation input
interrupts; orthographic views resize instead of moving closer. Nodes without
geometry use a default point extent, and an empty scene frames the origin.
Invalid bounds leave the view unchanged with a notice. Framing moves only the
editor camera: while a pane looks through or pilots a scene camera it is refused
with a notice, so it never adds an authored change. Double-clicking a Scene
Explorer node row frames that node in the focused pane; the scene row frames
everything. Rename stays on F2.

Editor input goes through the engine's input system, as a game's does. Chords
such as Alt+Shift+left drag, the state of each key and, later, shortcuts that a
person can change then have one owner. Rejected: a second input path for the
editor, which would track the keys again and disagree with the first.

_Not built:_ the pointer during a drag that moves the camera. It should
disappear while the camera orbits or pans, stay locked where the drag began so
that the rotation has no limit, and come back at that place on release. Over a
gizmo handle it should show what the handle does.

### The Viewport's Controls

One quiet, icon-led row, in which every control does something.

- **HUD row.** Left to right: View camera ▾, View mode ▾, Show ▾, spacer, the
  transform group (focused pane only), Layout ▾ and Maximize. Controls are 32 px
  icon + short label on a translucent strip over the render, with tooltips
  naming shortcuts. As a pane narrows, labels drop first and then lower-priority
  controls move into a Viewport settings flyout; a quarter pane at 1280×720
  shows no clipped control.
- **View camera flyout.** Perspective modes as described rows (Turntable: orbit
  with a level horizon; Trackball: orbit freely, including roll; Fly: move
  through the scene), then a 3×2 grid of orthographic directions. Below: fly
  speed in m/s with a slider and the input hint; vertical FOV (perspective
  only); a Clipping disclosure summarizing the range, with validated near/far
  and a lens reset that leaves mode, speed and pose unchanged; and the existing
  scene-camera look-through, Pilot and Align to View entries. The button label
  names the mode or orthographic direction.
- **View modes.** Lit, Unlit (base colour), Wireframe and Lit + wireframe; a
  Lighting group (direct only, indirect only); and a Buffer visualization group
  (world normals, roughness, metalness, linear depth, directional shadow mask).
  Each maps to the existing per-view Vortex `RenderMode`/`ShaderDebugMode`,
  applies only to its pane and persists with the pane state. The inert shading
  enum and its Wireframe default are removed.
- **Show flyout.** Grid (the existing ground-grid pass, in every projection),
  Statistics (a corner readout of FPS and frame time from engine frame
  statistics, and the scene's node count) and the camera preview inset. Icons
  and Selection outline are there too. The former Show FPS, Show Stats, Stat1–3
  and Show Toolbar toggles are removed.
- **Layout picker.** A flyout of pictograms for the 14 layouts in their groups
  (One Pane, Four Quadrants; Two, Three and Four Panes with Main
  Left/Right/Top/Bottom), current layout highlighted. It replaces the hamburger
  menu. Maximize/restore is presentation only, as in the layouts above.
- **Changed variables.** While somebody has changed variables of the editor's
  engine, the focused pane says how many beside its statistics, such as "2
  engine variables changed": they change the picture, and nothing in the scene
  tells why. A click opens the
  [variables dialog](../preview/engine-console/README.md#the-variables-dialog)
  with only these. The model editor's viewport says it too.
- **Gesture hint.** The focused pane shows a quiet bottom-left chip with its
  mode and next gestures (for example "Alt+drag orbit · wheel zoom · RMB+WASD
  fly"); it hides while navigating and after first use per session.
- **Scene document toolbar.** Save, Cook scene, Add ▾ (Empty node, the ten
  primitives, the three light types and both camera types, created in front of
  the focused pane's camera, selected and undoable), Browse to asset (Ctrl+B,
  reveals the selected nodes' geometry/material assets in the Content Browser)
  and Environment (selects the scene root's environment). Existing commands
  only; no second document lifecycle.

### Picking And Selection

Unmodified left click selects the nearest visible pickable geometry or camera/
light icon; Ctrl+click toggles membership and Shift+click adds. Empty-space
click clears selection; a modified empty click changes nothing. A left drag
beyond a small threshold draws a marquee that selects every node with visible
pixels inside it, with the same modifiers; the node nearest its centre becomes
active. Escape ends what is in progress first (a gizmo or helper handle drag,
then a marquee); with nothing in progress it clears the selection, with no undo
entry. Workspace-hidden nodes are not pickable; locked nodes are selectable but
not manipulable. Picking has no category filter. A viewport pick scrolls the
active Explorer row into view without taking keyboard focus. SceneExplorer and
Inspector consume the same document-scoped selection service. Gizmo, helper
handle and orientation triad hits take precedence over object picking; Alt/RMB
navigation never selects objects. Picking results include scene/document/view
lifetime and are ignored if stale. Engine-owned picking/render identity is
mapped to authored node IDs through runtime services; UI does not maintain a
second scene database.

**The pick pass.** On request, Vortex renders node IDs and depth for a pick
rectangle of one view (visible, non-hidden geometry; M08.6 adds icons) and reads
them back asynchronously. A result carries the hit nodes, nearest depth, world
position and geometry surface. Requests carry the view and its generation;
results for a recreated view, replaced scene or closed document are dropped. An
idle viewport pays nothing.

Selection highlight follows the same IDs and updates after undo, deletion,
reparent, scene activation and missing-geometry resolution. It is a crisp
screen-space outline of the selected nodes and their descendants, drawn after
post-processing in every editing pane and view mode: accent colour, brighter for
the active node and dimmed where occluded. Each pane's Show menu has a
"Selection outline" toggle, on by default and kept with the pane's state.

Objects are picked on the GPU, in one way for all of them. Rejected: trying a
ray on the CPU first and the GPU when it misses. Both answer at the earliest one
frame later, because the click crosses to the engine's thread, so a miss would
cost two frames, and the two could disagree.

### Scene Helpers And Orientation

Every visible light and camera node shows an icon of constant screen size,
tinted by the light's colour (cameras use a neutral tint). An icon click uses
the same selection operation, modifiers and marquee as a geometry click; when an
icon and geometry overlap, the hit nearer the cursor wins. Each pane's Show menu
has an "Icons" toggle, on by default and kept with the pane's state.
Workspace-hidden nodes, and their descendants, show no icon and no helper.

Each selected light or camera shows its helper: a camera its view frustum and,
with Fixed aspect, its frame; a directional light its direction arrow; a point
light its range sphere; a spot light its range and its inner and outer cones. A
pane never draws the helper or icon of the camera it looks through, and the
camera preview inset draws no icons, helpers or triad.

Point and spot lights expose handles for range and, on spot lights, the inner
and outer cone angles. Handle drags run natively like gizmo drags and go through
the same command/property session: previews without history, one undo entry on
release, and Escape, right-click, focus loss or a selection change restore the
starting value exactly. Each update is computed from the value at drag start.
Range stays at least 0.01 m; the outer cone stays between half a degree and just
under 90 degrees and never below the inner cone, which stays between zero and
the outer cone. Angles closer than the engine can represent snap equal. Locked
nodes show their helper without handles. The drag chip shows the current value.

The orientation triad sits in each editing pane's bottom-left corner: X, Y and Z
letters in the axis colours, following the view's rotation. Clicking a letter
switches the pane to that axis's orthographic view (X Right, Y Front, Z Top);
clicking it again while in that view switches to the opposite one (Left, Back,
Bottom). The view switch is editor camera state only. The triad is drawn by the
engine and has no keyboard focus; the pane's camera menu reaches the same views
from the keyboard.

### Transform Tools

The focused pane's left tool rail holds Select (Q), Move (W), Rotate (E) and
Scale (R), then Frame (F). Move is the default tool, so a selection shows its
gizmo at once. With viewport focus, Delete, Ctrl+Z and Ctrl+Y (or Ctrl+Shift+Z)
run the Scene Explorer's commands for the document.

Keys reach three layers in order. Text entry owns every key while it has focus.
The focused pane then keeps its navigation keys: arrows, Home, End, Page Up and
Down, Enter, Space and Escape. The workspace runs the editor-wide scene
shortcuts for keys no pane handled, whichever pane has focus: Q, W, E and R pick
the tool, F frames the selection and Shift+F the scene in the focused pane,
Ctrl+D duplicates in place, F2 renames the selected node and Ctrl+F moves focus
to the Scene Explorer's search box. The Explorer therefore has no type-ahead;
its search box finds nodes. While the right button flies, the viewport consumes
every key, so flying never switches tools. Locked nodes, and the descendants of
selected nodes, get no gizmo.

Provide World/Local space; default World. The pivot is the active
(last-selected) node's origin and orientation for Local, and its world position
with world axes for World. Multi-selection applies one common world-space delta
around that pivot while preserving each target's original transform. Scale
always acts along each target's own axes, whatever the space: scaling a rotated
node along world axes would need shear. A multi-selection scales each target
about its own origin and spreads the positions from the pivot. The space
toggle's tooltip states this.

**The handles.** Native translate (axis arrows, XY/XZ/YZ plane handles and a
view-plane centre), rotate (axis rings and a view ring) and scale (axis handles,
plane handles and a uniform centre). They keep a constant screen size, use X red
/ Y green / Z blue, highlight on hover, have hit targets larger than their
visuals, and dim rather than hide occluded parts. Oxygen's Z-up world makes XY
the ground plane.

**Feedback during a drag.** The active axis draws a guideline through the pivot
and other handles hide. Rotation follows the mockup's rotation-feedback
contract: only the active ring, start and moving spokes, and a translucent
signed, multi-turn swept sector in the ring plane (never the shortest arc). A
chip near the pointer shows the applied value ("X 1.250 m", "Z 45.0°", "Y
1.200×") and "Esc cancel".

Gizmo interaction runs natively in the editor module: it hit tests and drags the
handles on the engine's frame, draws them through the per-view overlay, and
reports begin, update, commit and cancel with each target's new local transform.
WorldEditor stays the only writer of the authored scene and applies those
results through the existing command/property session owner: the first update
begins the session and snapshots targets, previews update authoring without
history, release commits one entry, Escape or right-click restores all
before-values. A pane that keeps focus away, or a selection or scene change,
cancels an unfinished drag. Reject non-finite/zero-scale or nonrepresentable
parent-transform results without partial model changes; do not invent shear or
silently approximate a transform the authored model cannot represent. The drag
chip names the rejection.

Alt held when a drag begins duplicates. The drag previews on the originals;
release restores them and creates the copies at the dragged transforms, after
their sources and in their Explorer folders, as one undo entry, and selects the
copies. A cancelled Alt-drag leaves no copy and no history.

Snapping is a toggle in the HUD transform group, off by default: translation
0.25 metre and rotation 15 degrees, as in Unity, and scale increment 0.1, as in
Godot. Each increment offers presets (0.01–10 m, 1–90 degrees, 0.01–1) and a
custom value. In World space translation snaps the pivot to the world grid; in
Local space it snaps the applied offset. Rotation and scale snap the applied
delta, and Ctrl inverts snapping for one drag. The toggle, the increments and
the space are per-user editor settings that persist across sessions and
projects, never scene render intent. A narrow pane folds the group into its
settings flyout. One snapped or unsnapped drag still produces one undo entry.

### Overlays And Diagnostics

Required overlays are selection highlight, transform gizmo, camera/light icons,
selected-node helpers, the orientation triad and the existing grid/origin
affordance. Highlight, icons and grid have a Show menu toggle; the gizmo follows
the active tool, and helpers follow the selection. Their state is view/session
metadata; disabling them for parity does not dirty the scene. Field/tool errors
use ED-M07A.3's current revision-scoped diagnostics and existing
operation/output surfaces. Tool rejection leaves before-values intact. No new
validation dashboard or independently scheduled full-scene validation is added.

A new pane shows the grid, the icons and the outline, and no statistics. The
axis colours are X red, Y green and Z blue in the gizmos, the guides, the triad
and the vector fields.

### ED-M08.4–M08.6 Pass/Fail Gates

- [ ] Navigate each existing mode, lose focus during drag/key hold,
      close/reopen, and pause for publication: no stuck input, leaked capture,
      or authored-camera mutation; only the supported single viewport is
      enabled.
- [ ] Frame selected/all handles multiple transformed parents, tiny/large finite
      bounds, missing geometry, camera/light-only and empty scenes as specified.
- [ ] Picking, Ctrl membership, empty clear, icons, hierarchy and inspector
      agree on selection; stale async results never select a different active
      scene.
- [ ] Translate/rotate/scale, World/Local, multi-selection, snapping,
      commit/cancel and invalid parent transforms pass through the same
      command/session path. Each gesture has one undo entry and exact
      before-value restoration.
- [ ] Icons and helpers draw in every projection and view mode; an icon click
      selects its node; range and cone handle drags each leave one undo entry
      and cancel to the exact starting value; triad clicks switch to the
      matching orthographic view and flip on a second click.
- [ ] Highlight/icons/helpers/gizmo/grid visibility survives expected view
      operations and never changes saved/cooked scene content. Overlay-off
      captures match M08 state.
- [ ] The PRD's 100-node viewport remains responsive; actual user validation
      records interaction outcomes, not screenshots alone or engine API
      acceptance.

## 17. How Panes Are Drawn

### Who Draws What

- **WinUI draws chrome; Vortex draws anything anchored in 3D.** The HUD,
  flyouts, tool rail, readout chips, marquee rectangle and Content Browser are
  WinUI/DroidNet controls. Grid, selection outline, gizmos, icons, helpers and
  the orientation triad are rendered per view by an editor overlay stage, so
  they are depth-correct and never lag native navigation.
- **Generic engine primitives, editor policy in Interop.** Vortex gains reusable
  overlay primitives (lines, screen-sized billboards and handle meshes;
  depth-tested, always-on-top and occluded-dimmed modes) and an on-demand
  ID/depth pick pass. Interop `EditorModule` decides what to draw from
  selection, tool and settings. The standalone runtime never enables the editor
  overlay stage.
- **Overlays and tools are view state.** They never enter the authored scene,
  history, Save or Cook; they are composed after post-processing and are
  excluded from exposure metering and grading. Pane-level toggles persist with
  the state of the pane; snapping is a per-user editor setting and the active
  tool is session state.
- **One mutation path.** Native code performs hover and drag math without a
  managed round trip per pointer move. Managed code owns begin/commit/cancel: a
  drag previews through the existing property edit session (live projection, no
  history), release commits one undoable command for every target, and Escape
  restores the starting values exactly.

### When A Pane Is Drawn

- **Panes render on demand; the user owns the frame clock.** A pane renders when
  an event may have changed what it shows: a scene-changing command, a completed
  load, newly resident renderer content, input or a move of its camera, or a
  command that somebody has run in the engine, which every pane follows. An idle
  pane keeps its last image and costs no rendering, composition or present.
  VSync and the frame-rate cap are engine-wide settings in the scene editor's
  Settings flyout; the editor imposes no rate of its own, and each frame has
  exactly one clock: the display with vsync on, the cap with it off.

These rules come from a review of the editor with several panes against the
native MultiView example. The gap was in how the editor drove the shared engine,
not in the shading of Vortex or in managed code: both run one `AsyncEngine`
frame loop on the engine thread, and the managed layer does no work for each
frame.

- **One frame clock, owned by the user.** Each composition surface presented
  with a fixed `Present(1, 0)`, ignoring the vsync setting that the windowed
  swap chain honours, while the engine also paced to a 60 FPS deadline that only
  the editor imposed. The two clocks beat against each other, and every pane
  added a vsync-interval present that could block the engine thread; the native
  example presents once. Composition surfaces follow the engine's vsync setting.
  Their swap chains carry a frame-latency waitable object at maximum latency 2;
  with vsync on, the engine presents every surface and then waits on each
  latency object, and because the frames retire at the same vblank, N surfaces
  cost one wait. The wait is bounded at 100 ms so a hidden panel never stalls
  the engine. With vsync off, surfaces present at interval 0 (DWM composition
  cannot tear) and the frame-rate cap is the clock, or nothing when the cap is
  off. A cap below the refresh rate with vsync on is the user's choice, and both
  apply.
- **Engine settings in the Settings flyout.** The scene editor's Settings flyout
  holds the settings that apply to the whole embedded engine, persisted with the
  project's preview preferences: VSync, on by default; a frame-rate cap, off by
  default and up to the engine maximum when on; idle viewports, rendered on
  change by default or always rendered; and the existing native log verbosity.
  The editor imposes no rate of its own: `EngineConstants.DefaultTargetFps` is
  0, and preferences saved earlier keep their log verbosity but not their 60 FPS
  cap. `EngineRunner` exposes vsync through the engine's `gfx.vsync` setting and
  the idle-pane choice through `EditorModule`. Vsync and the frame rate are
  variables of the engine too: when a command changes one, the setting follows.
  Every other variable (fog, occlusion, atmosphere) is in the
  [variables dialog](../preview/engine-console/README.md#the-variables-dialog),
  which "Engine variables…" in this flyout opens.
- **Panes render on demand.** `EditorModule::OnPublishViews` published every
  visible pane every frame, so four panes rendered four full deferred pipelines
  while one was navigated. A pane now renders only when what it shows may have
  changed, and the triggers are events, not timers:
  - every pane, when an executed command can change the scene, a completed asset
    load or cooked-content refresh changes it, the selection outline changes, a
    piloted scene camera moves, or the renderer's resident content changes
    (`Renderer::GetResidentContentRevision`: streamed textures, uploaded
    geometry, refreshed environment probes and exposure masks);
  - one pane, when a command that only affects that view runs (its settings,
    camera mode, visibility, framing), input is routed to it, or a pick is
    pending for it;
  - one pane, when its resolved view and projection matrices or its extent
    differ from the image it last rendered.

  Each command declares its reach (`EditorCommand::GetInvalidation`: scene by
  default, one view, or nothing for queries), so a new command cannot leave
  panes stale by omission. A surface renders all its panes or none, because a
  host and its camera inset compose together. A held pane stays published
  through `Renderer::HoldPublishedRuntimeView`, keeping its identity and output,
  and its surface is neither composed nor presented, so it keeps the last image.
  A pane whose image still moves on its own, such as auto exposure adapting,
  renders until the renderer reports rest. With idle viewports set to render,
  every visible pane renders each frame.

- **One compositing submission.** `Renderer::OnCompositing` acquired a command
  recorder per target surface; it records every surface's composition into one
  recorder per frame, and each backbuffer reaches its present state once after
  the last composition targeting it. The copy into each surface stays: it is
  inherent to one swap chain per pane.
- **Lean per-frame editor work.** Publication is split into collecting the
  panes, deciding which render and publishing them, so the on-demand rules live
  in one place, and the selection outline and pane overlays are built only for
  panes that render. Commands run through one helper that logs failures and
  records their invalidation.
- **The editor renderer gets the runtime's capabilities.** The editor's
  capability set left out shadowing, so shadow debug views and the shadow-only
  profile were refused while shadows rendered, and enabled diagnostics only with
  ImGui, which disabled the GPU timeline and pass diagnostics in the editor. The
  editor requests all eight capability families; ImGui stays governed by its own
  setting.
- **Fog follows the scene.** Editor views hardcoded height and local fog off,
  overriding the scene. The flags derive from the scene environment as in the
  runtime shell (fog enabled and rendered in the main pass; any enabled local
  fog volume), so fog authored in M08.10 renders in the editor.
- **No unused pane depth.** Each pane allocates a depth texture that Vortex
  never uses, since it renders depth in its own scene textures; the pane
  framebuffer keeps only its color target.
- **The ground grid is stable on a floor at Z 0.** The grid writes its analytic
  plane depth and depth-tests it against the scene, so a surface at Z 0 has the
  same depth up to precision and the winner flips per pixel. Other editors leave
  this unresolved: Unreal closed its grid z-fighting reports as Won't Fix and
  users move floors off Z 0, and Blender biases its grid behind coplanar
  geometry, losing the grid on floor objects. Our grid resolves coplanarity in
  world units: its depth moves toward the camera by the ray distance at which a
  surface within a height tolerance of the plane would lie (the tolerance over
  the ray's vertical component). An object standing on the plane shows the grid
  only within that height of its base, at any viewing angle, because the ray
  meets it no higher than the tolerance. The tolerance grows with distance to
  match depth precision. A floor at Z 0 shows the grid drawn steadily on it, and
  anything clearly above the plane still hides it.
- **Eye adaptation in editor panes.** Auto exposure in the runtime adapts
  gradually: when the view moves from a dark area to a bright one, the exposure
  eases toward the new level at the authored speeds (EV per second brightening
  and darkening), as an eye adapts. That needs the previous frame's exposure,
  which Vortex keeps per view state. Runtime views carry a persistent
  `ViewStateHandle` (RenderScene allocates one for its main view); editor panes
  publish none, so editor auto exposure jumps to its metered value every frame,
  the authored adaptation speeds have no effect, and exposure transitions and
  other temporal history are unavailable. Each pane publishes a persistent state
  handle derived from its unique view id; the renderer releases the state with
  the publication, so a pane withdrawn while hidden starts its exposure afresh.
  Adaptation then moves the image with no input change, so Vortex reports a view
  as adapting (`Renderer::IsExposureAdapting`) while its auto exposure has not
  reached its target, and the pane renders until it settles. The flag travels in
  the exposure's existing completed status, which an adapting-capable view now
  copies back on every rendered frame; panes render a few frames past
  convergence because readbacks lag.

Kept as they are after review: the runtime command dispatcher calls the native
input transport under its run gate, because the gate is what keeps teardown from
destroying the transport during the call; and the wheel's navigation-settle
debounce, one small allocation per wheel step.

### Views And Their Targets

| Item                   | Change and rationale                                                                                                                                                                                                                            |
| ---------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| R1 Frame logging       | Per-frame, per-view publication and composition logs move to debug verbosity: they scale with pane count and flood the log.                                                                                                                     |
| R2 Composite targets   | Surface composite framebuffers carry no depth attachment; composition writes colour only, and a depth texture per backbuffer per surface is wasted GPU memory.                                                                                  |
| R3 Dead paths          | Remove the unused `EditorCompositor` copy path and the `EditorView` renderer registration/render-graph members; composition goes only through `Renderer::RegisterRuntimeComposition`.                                                           |
| R4 Target identity     | A view names its compositing target by surface key, not a raw `Surface*`, so a view outliving its surface can never present into a new surface at a reused address.                                                                             |
| R5 Resize flush        | One GPU queue flush per frame covers every surface resized that frame, instead of one flush per surface.                                                                                                                                        |
| R6 Editor camera scene | Editor navigation cameras live in an editor-owned camera scene, not the authored scene: their state survives scene replacement, authored traversals and observations see only authored nodes, and navigation stops mutating the authored scene. |
| R7 Clear colour        | Every pane uses one neutral clear colour; the per-pane diagnostic palette is removed.                                                                                                                                                           |
