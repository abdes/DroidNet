# Oxygen.Editor roadmap

- **Purpose:** The editor's projects and their milestones: what is done, what
  comes next and what is still to decide.
- **Reviewed:** Not yet

[V0.1](#v01) · [Codes](#codes) · [To decide](#to-decide)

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
| [ED-M10A] | ⬜  | Later            | The title bar, the History panel and the Texture Editor                                               |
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

## Codes

The [rules of codes](../../ROADMAP.md#codes) are the same in the whole
repository.

| Code                             | Project | What belongs to it                                                                              |
| -------------------------------- | ------- | ----------------------------------------------------------------------------------------------- |
| [ED](#-the-editor)               | Editor  | The editor, whatever the subject                                                                |
| [SH](#-sharing-between-projects) | Sharing | What lets projects share content: references, libraries, packages. In the engine and the editor |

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
| [Angular diameter shows the wrong unit]   | 🐞  | Fault        | A directional light shows degrees and says "rad".                                                                                           |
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

### Angular diameter shows the wrong unit

`DirectionalLightView.xaml:64`. The same field of the atmosphere says "°".

### Designs that describe what is gone

- [Documents and commands](design/documents/documents-and-commands.md) describes
  `ISceneDocumentCommandService`. `SceneAuthoring` does its work now.
- [Viewport and tools](design/scenes/viewport-and-tools.md) says that selection,
  picking and gizmos are planned. They are built.
- [Input authoring](design/asset-editors/input-authoring.md) names the linked
  action `chord_action` in one place and `linked_action` in another. The schema
  says `linked_action`.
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

[ED-M08]: plan/ED-M08-runtime-parity-and-standalone-validation.md
[ED-M09]: plan/ED-M09-v01-gaps-and-blocking-issues.md
[ED-M10]: plan/ED-M10-input-authoring.md
[ED-M10A]: plan/ED-M10A-workspace-chrome-history-textures.md
[ED-M11]: plan/ED-M11-v01-release-qualification.md
[#141]: https://github.com/abdes/DroidNet/issues/141
[#142]: https://github.com/abdes/DroidNet/issues/142
[#143]: https://github.com/abdes/DroidNet/issues/143
[Deleting a folder deletes its objects]: #deleting-a-folder-deletes-its-objects
[Angular diameter shows the wrong unit]: #angular-diameter-shows-the-wrong-unit
[Designs that describe what is gone]: #designs-that-describe-what-is-gone
[Scene instances have no recorded checks]:
  #scene-instances-have-no-recorded-checks
[Three projects without a README]: #three-projects-without-a-readme
[Physics authoring]: #physics-authoring
[Moving many objects at once]: #moving-many-objects-at-once
[Ideas for editor views]: #ideas-for-editor-views
[engine]: ../Oxygen.Engine/ROADMAP.md#v01
[SH-01]: plan/SH-01-portable-references.md
