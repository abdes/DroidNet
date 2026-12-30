# Oxygen.Editor roadmap

- **Purpose:** The editor's projects and their milestones: what is done, what
  comes next and what is still to decide.
- **Reviewed:** Not yet

[V0.1](#v01) · [Asset editors](#asset-editors) · [Codes](#codes) ·
[To decide](#to-decide) · [The items in full](#the-items-in-full)

The plan of each milestone has the details, and small work stays in the issues.
A project is named by its [code](#codes).

## V0.1

Everything the engine can do is authored in the editor, and no file is ever
repaired by hand. The [requirements](PRD.md) say exactly what is in it.

[🎬 The editor](#-the-editor) ·
[🤝 Sharing between projects](#-sharing-between-projects) ·
[What cannot be put off](#what-cannot-be-put-off)

### 🎬 The editor

Brings the editor up to the level of the engine.

| Milestone |     | State            | What it brings                                                                                        |
| --------- | --- | ---------------- | ----------------------------------------------------------------------------------------------------- |
| ED-M00    | ✅  | Done             | The design of the editor                                                                              |
| ED-M01    | ✅  | Done             | The Project Browser and the workspace                                                                 |
| ED-M02    | ✅  | Done             | A stable live viewport                                                                                |
| ED-M03    | ✅  | Done             | Documents, commands and undo                                                                          |
| ED-M04    | ✅  | Done             | Scene editing and the inspector                                                                       |
| ED-M05    | ✅  | Done             | Materials                                                                                             |
| ED-M06    | ✅  | Done             | Assets and the Content Browser                                                                        |
| ED-M06A   | ✅  | Done             | The standard layout of a project, and its templates                                                   |
| ED-M07    | ✅  | Done             | Importing and cooking                                                                                 |
| ED-M07A   | ✅  | Done             | Edits that stay intact, and that always reach the engine                                              |
| ED-M07B   | ✅  | Done             | Content that is published safely                                                                      |
| [ED-M08]  | 🚧  | In&nbsp;progress | The authoring workspace: viewports, gizmos, scripts, thumbnails, drag and drop                        |
| [ED-M09]  | 🚧  | In&nbsp;progress | What the editor still lacks, and what blocks its release. The engine has [its own milestones][engine] |
| [ED-M10]  | ⏩  | Next             | Input authoring                                                                                       |
| [ED-M10A] | 🚧  | In&nbsp;progress | The title bar, the History panel and the Texture Editor                                               |
| [ED-M11]  | ⬜  | Later            | The release check                                                                                     |

### 🤝 Sharing between projects

Projects can be shared, moved and used by other projects, and still cook. The
engine's part is done.

| Milestone |     | State            | What it brings                                                                                                               |
| --------- | --- | ---------------- | ---------------------------------------------------------------------------------------------------------------------------- |
| [SH-01]   | 🚧  | In&nbsp;progress | References that survive a move, libraries and paks are done. Asset packages come next, then an example with several projects |

### What cannot be put off

Do **not** defer physical-camera exposure authoring, point and spot light
authoring and rendering, either atmosphere slot's real direct
lighting/shadowing, ordinary directional fill lighting, captured-sky
diffuse/specular lighting, functional Receive Shadows, correct visibility
invalidation, all surfaces, scalar emission, Capsule and canonical primitive
defaults, finite input validation, Auto/Fixed camera framing, or orthographic
camera sync command. These are current obligations. A post-V0.1 TODO cannot
replace an implementation or validation gate for a retained V0.1 control.

## Asset editors

A material, a texture, a script or a model is edited in a place that is made for
it, with the same panels, gestures and windows everywhere. Most of what they
need serves every document, and much of it is not even about Oxygen, so it goes
into the shared projects.

The milestones are in the order of the work. What needs a change of the engine
comes last, and a placeholder stands in for it until then.

| Milestone         |     | State            | What it brings                                                        | Goes into                    |
| ----------------- | --- | ---------------- | --------------------------------------------------------------------- | ---------------------------- |
| [DK-01] ¹         | ✅  | Done             | Docking is complete: a panel can float, and leave its tab group alone | Docking, Shell               |
| [ED-LAYOUT-01] ²  | 🚧  | In&nbsp;progress | Each kind of document has its own layout, and the editor remembers it | Shell                        |
| [ED-WINDOW-01]    | ⬜  | Later            | A document in its own window has its panels too                       | Shell                        |
| [ED-PROPS-01]     | ⬜  | Later            | One Properties panel for every document                               | Shell, the editors           |
| [CT-TEXT-01] ³    | ⬜  | Later            | A small text editor for Lua, JSON, YAML, HLSL and plain text          | Controls                     |
| [CT-CANVAS-01]    | ⬜  | Later            | A drawn surface to pan, zoom, select on and change values by gestures | Controls                     |
| [CT-GRAPH-01]     | ⬜  | Later            | Graphs of nodes and wires, on that surface                            | Controls                     |
| [CT-CHOOSER-01]   | ⬜  | Later            | One way to find and choose something from many                        | Controls                     |
| [ED-THUMB-01] ⁴   | ⬜  | Later            | Every asset shows what it looks like                                  | Assets, ContentExplorer      |
| [ED-PREVIEW-01] ⁴ | ⬜  | Later            | The engine shows an asset on its own, beside the scene                | Runtime, Interop, the engine |

1. ED-LAYOUT-01 saves what docking knows, so docking must first know everything
   there is to save.
2. The Model Editor promises that opening a model changes no layout (ME-3 in
   [its design](design/asset-editors/model-editor.md)). That promise goes.
3. The [requirements](PRD.md) exclude an embedded script editor. That exclusion
   goes, and the user's own code editor stays a choice.
4. The engine draws the pictures. ED-THUMB-01 starts with placeholders and with
   textures, which need no engine. ED-M08 lists thumbnails too (M08.11).

## Codes

The [rules of codes](../../ROADMAP.md#codes) are the same in the whole
repository.

| Code                             | Project | What belongs to it                                                                              |
| -------------------------------- | ------- | ----------------------------------------------------------------------------------------------- |
| [ED](#-the-editor)               | Editor  | The editor, whatever the subject                                                                |
| [SH](#-sharing-between-projects) | Sharing | What lets projects share content: references, libraries, packages. In the engine and the editor |

The codes DK and CT are in the [root roadmap](../../ROADMAP.md#codes), because
Docking and Controls serve every application.

## To decide

Everything here is open and belongs to no milestone. Nothing is planned. For
each item the maintainer decides: a proposal, a GitHub issue, or drop it. Then
it leaves this list.

| Item                                      |     | Kind         | What it is                                                                                                                                  |
| ----------------------------------------- | --- | ------------ | ------------------------------------------------------------------------------------------------------------------------------------------- |
| [#141]                                    | 🐞  | Bug          | A cook does not flush the files it copies. A power cut can damage the content just published                                                |
| [#142]                                    | 🐞  | Bug          | Pasting, duplicating and deleting an asset have no Undo. Ctrl+Z skips them and undoes what came before. A drop with Ctrl held does not copy |
| [#143]                                    | 🐞  | Bug          | A model that uses a project material of its own mount fails to import, and loses it when the material moves                                 |
| [Deleting a folder deletes its objects]   | 🐞  | Fault        | The menu says "Remove folder (keep objects)".                                                                                               |
| [Designs that describe what is gone]      | 🐞  | Fault        | Three designs do not match the code.                                                                                                        |
| [Scene instances have no recorded checks] | 🔍  | Unproven     | The three lists of checks have no result.                                                                                                   |
| [Three projects without a README]         | 🐞  | Fault        | LivePreview, Materials and Scenes.                                                                                                          |
| [Physics authoring]                       | 💤  | Put&nbsp;off | After V0.1, as decided.                                                                                                                     |
| [Moving many objects at once]             | 💤  | Put&nbsp;off | One update for a large selection.                                                                                                           |
| [Ideas for editor views]                  | 💤  | Put&nbsp;off | Templates, pools, groups, filters, capture.                                                                                                 |

### Deleting a folder deletes its objects

The menu says "Remove folder (keep objects)", and the
[Scene Explorer design](design/scenes/scene-explorer.md) says that no node is
deleted. The code deletes the nodes the folder holds, and its comment says so
(`SceneExplorerViewModel.ContextActions.cs`, `DeleteEdit`). Undo brings them
back.

### Designs that describe what is gone

- [Documents and commands](design/documents/documents-and-commands.md) describes
  `ISceneDocumentCommandService`. `SceneAuthoring` does its work now.
- [Viewport and tools](design/scenes/viewport-and-tools.md) says that selection,
  picking and gizmos are planned. They are built.
- The plan of ED-M10 may list as open what is delivered: IF-1, IF-4, IF-6, IF-8,
  IF-9 and IF-12. Not confirmed; check it when ED-M10 starts.

### Scene instances have no recorded checks

Scene instances (ED-M09.14) were finished with three lists of checks: G1 to G10,
SG-1 to SG-8 and MG1 to MG10. No result is recorded for them. The original text
is in Git:
`git show fd7811cd5:projects/Oxygen.Editor/plan/ED-M09.14-scene-instances.md`.

### Three projects without a README

The [project layout](PROJECT_LAYOUT.md) asks for one in
`Oxygen.Editor.LivePreview`, `Oxygen.Editor.Materials` and
`Oxygen.Editor.Scenes`.

### Physics authoring

The maintainer decided that physics is authored in the editor after V0.1. The
engine's physics and its cooked scenes are not affected. Physical cameras, fog,
local fog volumes, Sky Sphere, Sky Light and scripts are V0.1 work (ED-M08.10).

### Moving many objects at once

When a hundred objects or more move together, collect the changes and apply them
to the scene in one pass, with one undo step. The design was
`EditorModule::BeginBatchUpdate()`, which holds back the updates, and
`EndBatchUpdate()`, which applies them. It waits for a measurement that shows a
need.

### Ideas for editor views

Ideas of December 2025, when the engine side of the views was written again.
Some may be covered by later work.

- **Ways to render a view:** ready-made graphs for solid, wireframe, unlit,
  normals, texture coordinates and shadow maps, with parameters, and combined
  with each other.
- **Templates:** create a view from a named setup.
- **Pool:** hide a view and use it again, instead of destroying it.
- **Groups:** show, hide, change or destroy several views together.
- **Composition:** place a view in a region with an opacity and a blend mode,
  with a custom compositor, or in several passes.
- **Cameras:** share one camera between views, move smoothly from one camera to
  another.
- **Filters:** render only a layer or a tag of the scene in a view.
- **Numbers for each view:** frame time, draws, triangles, memory.
- **Asynchronous creation** of a view with a large scene.
- **Capture:** read the image of a view, for a thumbnail or a screenshot.

The original has a sketch of the code of each:
`git show fd7811cd5:projects/Oxygen.Editor.Interop/design/editor-module-refactor-extensibility.md`.
The interface is in `editor-module-refactor-api.md` beside it.

## The items in full

What each one must make possible. Those of the shared projects are in the
[root roadmap](../../ROADMAP.md#the-items-in-full). How it is done is for its
design, and in what steps is for its plan.

### ED-LAYOUT-01

**The editor remembers, and the workspace follows the document.** People should
find the editor as they left it. A scene needs its hierarchy. A material needs
its graph, a preview and Properties. Nobody should rearrange panels when they
switch between the two.

What it must make possible:

- The author closes the editor and opens the project again. Every panel is as
  they left it: docked, minimized, floating on the second display, or closed.
- Their documents are open again, also those in windows of their own, and each
  panel is inside as they left it: its view, its widths, its open sections.
- The author activates a material, and the panels for materials are there, in
  their places. They go back to the scene, and it is as they left it.
- They move Properties to the left in one material. It is on the left in every
  material, also after a restart, and in no scene.
- A panel that was closed for one kind of document stays closed for it.
- They return to the first layout of a kind with one command.
- A new kind of document brings its own first layout, and nothing else has to
  change.
- A saved layout that names a panel which no longer exists still opens.

It includes [#89] and needs DK-01.
[Its plan](plan/ED-LAYOUT-01-workspace-layouts.md) lists what is forgotten
today, and has six slices. How a layout is named, kept and restored is decided
in
[the design of the shell](design/application/editor-shell.md#54-layout-and-routing).

### ED-WINDOW-01

**A torn-out document is as good as one in the main window.** Tearing out works,
and Aura leaves it to the editor what the new window shows. Today that is the
document alone.

What it must make possible:

- The author drags a material's tab to the second display. Its window has the
  graph, the preview and Properties, laid out for materials.
- They edit a material there and a scene in the main window, and each has its
  own Properties.
- A panel that belongs to the project, such as the Content Explorer, still
  exists once, and can be moved to that window.
- They drag the tab back, and nothing is lost: selection, history and unsaved
  changes.
- After a restart the window is where it was, with its document.

The rule that a panel exists only once
([editor shell](design/application/editor-shell.md#53-parts)) has to tell apart
the panels of the project from those of a document. It includes [#88] and [#90].

### ED-PROPS-01

**What is selected in the active document is what Properties shows,** whatever
the document is. Scenes and models work so today. The material has a page of its
own instead.

What it must make possible:

- The author selects a node of a graph, a mesh of a model or a light in a scene,
  and looks at the same place for its values.
- With nothing selected, it shows the document itself: a material's
  transparency, parameters and sampling.
- A click on a value in the graph or in Problems leads to its field, ready to
  type.
- A new kind of document adds its pages from the fields that exist.

### ED-THUMB-01

**One maker of thumbnails, with clear rules.**

What it must make possible:

- The author recognizes a texture, a material or a mesh in the Content Explorer
  and in every picker without reading its name.
- A folder with a thousand assets opens at once. Placeholders show first, and
  only what is visible is made.
- They save, import again or cook, and the picture follows. It follows too when
  something it uses changes, such as a texture of the material. It does not
  change while they edit.
- A picture that cannot be made leaves the placeholder, and nothing else fails.
- They delete the cache or take the project from Git without it, and it comes
  back by itself.

One service decides when a thumbnail is stale, where it is kept and what is made
first. Each kind of asset has its own maker, so textures can start without the
engine, and materials, geometry and scenes follow. Draft:
[asset thumbnails](design/proposals/asset-thumbnails/README.md).

### ED-PREVIEW-01

**An asset is looked at on its own, while the scene stays as it is.**

What it must make possible:

- The author edits a material and sees it on a sphere, in the light they choose,
  as the engine draws it.
- They select a node of its graph and see the result of this node.
- They look at a model, a texture or a sky in the same way.
- Two materials are open. Only the one they work in is drawn, and the other
  keeps its last picture.
- The scene in its viewport neither changes nor gets slower.
- The preview fails, and the editor says why and goes on.

The editor's module in the engine holds one scene today, and the loader of the
graphics backend allows one engine in a process. Whether a second scene or a
second engine draws the preview is the first question of its design. Thumbnails
use the same answer.

[DK-01]: ../../ROADMAP.md#dk-01
[ED-LAYOUT-01]: #ed-layout-01
[ED-WINDOW-01]: #ed-window-01
[ED-PROPS-01]: #ed-props-01
[CT-TEXT-01]: ../../ROADMAP.md#ct-text-01
[CT-CANVAS-01]: ../../ROADMAP.md#ct-canvas-01
[CT-GRAPH-01]: ../../ROADMAP.md#ct-graph-01
[CT-CHOOSER-01]: ../../ROADMAP.md#ct-chooser-01
[ED-THUMB-01]: #ed-thumb-01
[ED-PREVIEW-01]: #ed-preview-01
[#88]: https://github.com/abdes/DroidNet/issues/88
[#89]: https://github.com/abdes/DroidNet/issues/89
[#90]: https://github.com/abdes/DroidNet/issues/90
[ED-M08]: plan/ED-M08-runtime-parity-and-standalone-validation.md
[ED-M09]: plan/ED-M09-v01-gaps-and-blocking-issues.md
[ED-M10]: plan/ED-M10-input-authoring.md
[ED-M10A]: plan/ED-M10A-workspace-chrome-history-textures.md
[ED-M11]: plan/ED-M11-v01-release-qualification.md
[#141]: https://github.com/abdes/DroidNet/issues/141
[#142]: https://github.com/abdes/DroidNet/issues/142
[#143]: https://github.com/abdes/DroidNet/issues/143
[Deleting a folder deletes its objects]: #deleting-a-folder-deletes-its-objects
[Designs that describe what is gone]: #designs-that-describe-what-is-gone
[Scene instances have no recorded checks]:
  #scene-instances-have-no-recorded-checks
[Three projects without a README]: #three-projects-without-a-readme
[Physics authoring]: #physics-authoring
[Moving many objects at once]: #moving-many-objects-at-once
[Ideas for editor views]: #ideas-for-editor-views
[engine]: ../Oxygen.Engine/ROADMAP.md#v01
[SH-01]: plan/SH-01-portable-references.md
