# Oxygen.Editor roadmap

- **Purpose:** The editor's projects and their milestones: what is done, what
  comes next and what is still to decide.
- **Reviewed:** Not yet

[V0.1](#v01) · [After V0.1](#after-v01) · [Codes](#codes) ·
[To decide](#to-decide) · [The items in full](#the-items-in-full)

The plan of each milestone has the details, and small work stays in the issues.
A project is named by its [code](#codes).

## V0.1

Everything the engine can do is authored in the editor, and no file is ever
repaired by hand. The [requirements](PRD.md) say exactly what is in it.

[🎬 The editor](#-the-editor) · [🎨 Asset editors](#-asset-editors) ·
[🤝 Sharing between projects](#-sharing-between-projects) ·
[What cannot be put off](#what-cannot-be-put-off)

### 🎬 The editor

Brings the editor up to the level of the engine.

| Milestone      |     | State            | What it brings                                                                                                       |
| -------------- | --- | ---------------- | -------------------------------------------------------------------------------------------------------------------- |
| ED-M00         | ✅  | Done             | The design of the editor                                                                                             |
| ED-M01         | ✅  | Done             | The Project Browser and the workspace                                                                                |
| ED-M02         | ✅  | Done             | A stable live viewport                                                                                               |
| ED-M03         | ✅  | Done             | Documents, commands and undo                                                                                         |
| ED-M04         | ✅  | Done             | Scene editing and the inspector                                                                                      |
| ED-M05         | ✅  | Done             | Materials                                                                                                            |
| ED-M06         | ✅  | Done             | Assets and the Content Explorer                                                                                      |
| ED-M06A        | ✅  | Done             | The standard layout of a project, and its templates                                                                  |
| ED-M07         | ✅  | Done             | Importing and cooking                                                                                                |
| ED-M07A        | ✅  | Done             | Edits that stay intact, and that always reach the engine                                                             |
| ED-M07B        | ✅  | Done             | Content that is published safely                                                                                     |
| [ED-M08]       | 🚧  | In&nbsp;progress | The authoring workspace. Left: assets dragged into the scene, and the walk through a whole project                   |
| [ED-M09]       | 🚧  | In&nbsp;progress | What the editor still lacks, and what blocks its release. The engine has [its own milestones][engine]                |
| [ED-M10]       | ⏩  | Next             | Input authoring                                                                                                      |
| [ED-M10A]      | 🚧  | In&nbsp;progress | The title bar with the menus is begun. Left after it: the project switcher, the History panel and the Texture Editor |
| [ED-SCRIPT-01] | ⬜  | Later            | What a script declares is seen, what it names is checked, and a mistake comes with its correction                    |
| [ED-GAME-01]   | ⬜  | Later            | A game is made of scenes: things that are placed again and again, levels, and loading screens                        |
| [ED-M11]       | ⬜  | Later            | The release check                                                                                                    |

### 🎨 Asset editors

A material, a texture, a script or a model is edited in a place that is made for
it, with the same panels, gestures and windows everywhere. Most of what they
need serves every document, and much of it is not even about Oxygen, so it goes
into the shared projects.

[ED-MATERIAL-01] is the goal. The milestones below it are what it needs, in the
order of the work. What needs a change of the engine comes last, and a
placeholder stands in for it until then.

| Milestone          |     | State            | What it brings                                                                           | Goes into                    |
| ------------------ | --- | ---------------- | ---------------------------------------------------------------------------------------- | ---------------------------- |
| [DK-01]            | ✅  | Done             | Docking is complete: a panel can float, and leave its tab group alone                    | Docking, Shell               |
| [ED-LAYOUT-01] ¹   | ✅  | Done             | Each kind of document has its own layout, and the editor remembers it                    | Shell                        |
| [ED-MATERIAL-01] ² | 🚧  | In&nbsp;progress | The Material Editor: a graph, a preview and Properties, in the main window or in its own | MaterialEditor, Shell        |
| [CT-CANVAS-01]     | ⬜  | Later            | A drawn surface to pan, zoom, select on and change values by gestures                    | Controls                     |
| [CT-GRAPH-01]      | ⬜  | Later            | Graphs of nodes and wires, on that surface                                               | Controls                     |
| [CT-CHOOSER-01]    | ⬜  | Later            | One way to find and choose something from many                                           | Controls                     |
| [CT-TEXT-01] ³     | ⬜  | Later            | A small text editor for Lua, JSON, YAML, HLSL and plain text                             | Controls                     |
| [ED-PROPS-01]      | ⬜  | Later            | One Properties panel for every document                                                  | Shell, the editors           |
| [ED-PREVIEW-01] ⁴  | ⬜  | Later            | The engine shows an asset on its own, beside the scene                                   | Runtime, Interop, the engine |

1. A model has a layout of its own (ME-3 in
   [its design](design/asset-editors/model-editor.md)).
2. Its material graph needs the engine: [VX-MATERIAL-04].
3. The Code node of a material needs it. The [requirements](PRD.md) exclude an
   embedded script editor. When scripts open in it, that exclusion goes, and the
   user's own code editor stays a choice.
4. The engine draws the pictures.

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

## After V0.1

| Milestone         |     | State | What it brings                                         | Goes into                                               |
| ----------------- | --- | ----- | ------------------------------------------------------ | ------------------------------------------------------- |
| [ED-THUMB-01] ¹   | ⬜  | Later | Every asset shows what it looks like                   | Assets, ContentExplorer                                 |
| [ED-PHYSICS-01] ² | ⬜  | Later | What is seen can be made solid, and moves as it should | Physics and PhysicsEditor, both new, and SceneInspector |

1. The engine draws the pictures. It starts with placeholders and with textures,
   which need no engine.
2. It starts when the engine's `feature/script-api` is in master, and not
   before: that branch changes the physics files.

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

It includes [#89], and all of it is built:
[the plan](plan/ED-LAYOUT-01-workspace-layouts.md) says what was verified. How a
layout is named, kept and restored is in
[the design of the shell](design/application/editor-shell.md#54-layout-and-routing).

### ED-MATERIAL-01

**A material is built from nodes, and seen while it is built.** The author
connects images, patterns and masks, and a ball beside the graph shows what
comes out. When they tear the material out, its window is as good as the main
one.

What it must make possible:

- The author builds the old stone wall: stones in mortar, moss on the ledges,
  the foot of the wall wet from the rain. They write no code.
- They set the color and the strength of the light that a material emits, and
  undo it.
- They select a node, and see its values in Properties and its result in the
  preview.
- They save and cook, and the scene and the game show the material as the
  preview did.
- They drag the tab of the material to the second display. Its window has the
  graph, the preview and Properties, laid out for materials. A scene in the main
  window keeps its own Properties.
- A panel that belongs to the project, such as the Content Explorer, still
  exists once, and can be moved to that window.
- They drag the tab back, and nothing is lost: selection, history and unsaved
  changes.
- After a restart the window is where it was, with its document and its panels.

Today a material has values and texture slots, without a graph, and without
emission. A document can be torn out, and its window comes back after a restart,
but shows the document alone.

Two parts need none of the other milestones, and can start now. Emission is one,
and [CP-01] waits for it. The panels of a torn-out document ([#88]) are the
other. There, the rule that a panel exists only once
([editor shell](design/application/editor-shell.md#53-parts)) has to tell apart
the panels of the project from those of a document.

The graph still needs its design in the engine ([VX-MATERIAL-04]), and the
milestone needs a plan.

### ED-SCRIPT-01

**What scripts say to each other is seen and checked.** A script declares more
than its parameters: the state that others can read, the messages that it hears,
and those that it says. The inspector and the Content Explorer show its
parameters only. So an author who connects a bot and a tower has to read the
code of both.

What it must make possible:

- The author opens a new project in VS Code, and gets completion and checks for
  the whole `oxygen` API.
- They select a script, and read its state and its messages, with types and
  descriptions. This holds for a script of the project and for a cooked one of a
  library.
- They write `bot:tell("hti")`. Problems says that no script hears `hti`, and
  proposes `hit`.
- They write `light:set({ rnage = 1 })`. Problems points at `rnage`, and
  proposes `range`.
- They make a scene for a barrel, and pick it for a parameter of the game's
  script at once. They need not cook it first.
- They pick a scene with several root nodes for such a parameter, and it is a
  problem on the parameter: a script can place only a scene with one.

| Part                                         | Can start        | Why                                                                                                                                                                          |
| -------------------------------------------- | ---------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Completion and checks in VS Code             | Now, and first   | The definitions in master are written for the new type solver of Luau. The editor does not switch it on. What `luau-lsp` does without it has still to be looked at           |
| State and messages, corrections, wrong names | Now              | The engine finds all of it, when it is told the names of all scripts. The editor does not tell them, and the interop passes on the parameters and the text of a problem only |
| A scene that is not cooked yet, in a picker  | Now              | The picker offers what is cooked. Cooking a level already cooks the scenes that its scripts name                                                                             |
| The problem with several root nodes          | After the engine | `oxygen.scene:place`, which has this rule, is in the engine's `feature/script-api`                                                                                           |

Not in it: a code editor inside the editor ([CT-TEXT-01]), and a debugger.

**It is done when** each point above works, and the list in [#283] is done. One
decision comes first: whether Problems corrects the file itself, or opens the
code editor at the place. [#283] says what speaks for each.

It belongs to `Oxygen.Editor.Scripting`, the interop, the SceneInspector and the
ContentExplorer. Its design is
[script authoring](design/asset-editors/script-authoring.md), which has to be
extended. Requirement: `REQ-051`.

### ED-GAME-01

**A game is made of scenes.** Somebody builds a barrel in a level, and wants
forty of them. Later they have three levels, a loading screen and a last scene
with fireworks. The editor can place a scene in another one, and play the scene
that is open. For all the rest, the author builds the barrel again in a new
scene, and writes the player's launch file by hand.

What it must make possible:

- The author selects the nodes of the barrel, and makes a scene out of them. The
  barrel in the level is now an [instance](design/scenes/scene-instances.md) of
  it, at the same place, and undo brings the nodes back. This is the opposite of
  _Unpack_, which exists.
- They set up the game of the project: its first scene, the levels that follow
  in their order, and the scene that is shown while a level is loaded. They pick
  the scenes and move them up and down. A scene that is renamed or moved is
  still found.
- They play the whole game, or begin at any of its levels. Playing only the
  scene that is open stays as it is.
- A level that does not exist, or is not cooked, is told before the game starts.
- They choose whether sessions are recorded, see the recorded ones, watch one
  again, and keep or delete it.

All of it can start now. The engine in master has
[levels, loading screens and recordings](../Oxygen.Engine/design/runtime/player.md#levels),
and the editor's launch file names one scene only.

Not in it: anything that decides how a game is won, because scripts do that, and
packing a game for its players.

**It is done when** the Tower Defence example is set up in the editor, with its
two levels, its cutscenes and its loading screen, played from the first scene to
the last, and one session of it is watched again. Nobody writes a launch file.
The physics of the example stays written by hand until [ED-PHYSICS-01].

It belongs to `Oxygen.Editor.Scenes` and `Oxygen.Editor.LivePreview`. It has no
design yet, and needs one before its plan: where the game of a project is kept,
and where the author finds it. That place is for the game only: a general editor
of project settings [stays out](PRD.md#4-non-goals). Requirement: `REQ-050`.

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

### ED-PHYSICS-01

**What is seen can be made solid.** Somebody places a barrel in a level. In the
editor it is a picture. What makes it solid is written by hand in a file beside
the scene, and the editor can only refer to the cooked result.

What it must make possible:

| Feature                    | What the author does                                                                                                                                                                                         |
| -------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Something solid            | Gives a node a body, a zone that only notices, or a character, with a shape, a material, a weight and how it moves. Usual values are seen as such, and a weight can be left to be computed                   |
| Shapes                     | Makes a ball, a box, a capsule, a cylinder, a cone, a plane, a hull, triangles, a terrain or several in one, and sees the solid shape over the picture. A capsule and a cylinder can be narrower at the top  |
| Physics materials          | Makes them, and picks them for a shape and a body                                                                                                                                                            |
| Size                       | Scales a node, and the solid shape follows at once. Sees when a stretched ball becomes a hull, and why a character cannot be stretched                                                                       |
| Kinds of the game          | Edits the one list that says which kinds of things there are and which of them do not touch, as a table to tick. A kind that gets a new name is still found. Play gives the list to the game                 |
| Kind of a thing            | Picks it from this list, and never types it. A kind that is not on the list is a problem on the node                                                                                                         |
| What is broken             | Sees it purple in the viewport, with the reason on the node and in Problems                                                                                                                                  |
| In scripts                 | Picks shapes and physics materials for a parameter of a script. The pickers do not know these two types yet                                                                                                  |
| Things that are placed     | Changes single physics values of an instance, such as the weight of one cart of three, or switches its body off. What is changed is shown and taken back as [every change](design/scenes/scene-instances.md) |
| Surfaces                   | Gives each surface of a shape its own physics material                                                                                                                                                       |
| Joints, cloth and vehicles | Joins two things, and sees the axes, limits and motor of the joint. Holds a cloth at its points. Builds a cart from a chassis and wheels                                                                     |
| Physics of a model         | Decides in the import settings whether the physics of a glTF or FBX file is taken                                                                                                                            |

Each of them has undo, saving, live preview, cooking and problems, as everything
in the editor. Simulating inside the viewport is not in it: Play does that.

**What the engine has.** Its branch `feature/script-api` brings all of it: the
first nine rows first, and then the last three. Master has an older physics,
with other files: they name nodes by their position, and use layers in place of
kinds. So **nothing of this starts on master's physics.** When the branch
arrives, physics files that somebody wrote by hand have to be written anew, and
all cooked physics is cooked again.

**It is done when** the physics scene of the examples is made in the editor from
an empty scene, and plays as the one that was written by hand.

The modules are named in the [architecture](ARCHITECTURE.md):
`Oxygen.Editor.Physics` for the data, and `Oxygen.Editor.PhysicsEditor` for what
is shown. It has no design yet.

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
[ED-MATERIAL-01]: #ed-material-01
[ED-SCRIPT-01]: #ed-script-01
[ED-GAME-01]: #ed-game-01
[ED-PHYSICS-01]: #ed-physics-01
[ED-PROPS-01]: #ed-props-01
[CT-TEXT-01]: ../../ROADMAP.md#ct-text-01
[CT-CANVAS-01]: ../../ROADMAP.md#ct-canvas-01
[CT-GRAPH-01]: ../../ROADMAP.md#ct-graph-01
[CT-CHOOSER-01]: ../../ROADMAP.md#ct-chooser-01
[ED-THUMB-01]: #ed-thumb-01
[ED-PREVIEW-01]: #ed-preview-01
[#88]: https://github.com/abdes/DroidNet/issues/88
[#89]: https://github.com/abdes/DroidNet/issues/89
[#283]: https://github.com/abdes/DroidNet/issues/283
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
[Moving many objects at once]: #moving-many-objects-at-once
[Ideas for editor views]: #ideas-for-editor-views
[engine]: ../Oxygen.Engine/ROADMAP.md#v01
[VX-MATERIAL-04]: ../Oxygen.Engine/ROADMAP.md#vx-material-04
[CP-01]: ../Oxygen.Engine/plan/CP-01-content-formats.md
[SH-01]: plan/SH-01-portable-references.md
