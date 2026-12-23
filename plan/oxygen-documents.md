# Oxygen documents that can be relied on

- **Purpose:** Bring every Oxygen document to the maintainer's bar: placed where
  it should be, named well, and containing what it should.
- **Status:** Active on `docs/design-discipline`. S6 is next.
- **Reviewed:** Not yet

At the end, the maintainer opens any Oxygen document and finds it where they
look for it, under a name that says what it is, with a date that says when it
was last made sure of. Only then are the roadmaps reviewed as a planning tool,
because they stand on these documents.

## The bar

Each step makes one line of the bar true for every document, and the next step
starts when the maintainer agrees that it is.

| Step     | What the maintainer expects                                              | Where we are                            |
| -------- | ------------------------------------------------------------------------ | --------------------------------------- |
| S1 to S3 | The projects are visible, and nothing obsolete is left                   | Reached                                 |
| S4       | **Placed**: every document is where a reader looks for it                | Reached                                 |
| S5       | **Named**: every name says the subject, and nothing else                 | Reached                                 |
| S6       | **Contains what it should**: it is right, complete, and says it once     | No design has a review date             |
| S7       | **Planned**: the roadmaps and plans say what is true and what comes next | Their form is agreed, not what they say |

## Not included

- **The other DroidNet projects**. They change when Oxygen needs them.
- **Changes to the code.** A document that shows a fault in the code reports it,
  in the [roadmap](../ROADMAP.md) of its project.

## Slices

One slice for each line of the bar, because only the maintainer can say that a
line is reached. Places come before names, so that a document is renamed once,
in its final folder. Content comes after both, so that the links it adds stay
true. S6 does not fit in one session, so it has one part for each subject, and
the maintainer judges each part before the next one starts.

What could change this is S6: a subject may show that a document belongs
somewhere else. It is then moved in that part, and S4 is not opened again.

| Slice             | Result                                                | Needs | Size                       | State       | Proof                                                                                                                                                                                                                                                                                                                                                                                                                                                                      |
| ----------------- | ----------------------------------------------------- | ----- | -------------------------- | ----------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1                | Three roadmaps show the projects and their milestones | -     | 1 session                  | Done        | The maintainer agreed with the roadmaps; document checks pass, no dead link                                                                                                                                                                                                                                                                                                                                                                                                |
| S2                | Every engine and editor document is in its own place  | S1    | 1 session                  | Done        | 302 files moved; no dead link; no text lost; boundary tests 6/6                                                                                                                                                                                                                                                                                                                                                                                                            |
| S3                | Only documents that are still useful are left         | S2    | 2 sessions                 | Done        | 168 documents deleted, 2 moved to the proposals; no dead link; no code names a deleted document; document checks pass                                                                                                                                                                                                                                                                                                                                                      |
| S4                | Placed: every document is where a reader looks for it | S3    | 2 sessions                 | Done        | Every named document is linked, no plan holds a general rule. Random issues followed blind: 4 of 10 fully, then, after the corrections, 7 of 10 new ones. The other 3 have no design, and nothing said so; the roadmap and the plan say it now. Questions of the maintainer: two rounds of new agents, each with "what's next?" for the engine and the editor and ten questions on facts. All twenty facts right; the faults they met are corrected or listed in S6 and S7 |
| S5                | Named: every name says the subject                    | S4    | 1 session                  | Done        | 94 documents renamed or moved, 2 of them split; 180 titles corrected; no new dead link; the nine open issues that named an old path name the new one; every document reached from an index or a README; document checks pass; boundary tests pass                                                                                                                                                                                                                          |
| S6                | Contains what it should, one subject at a time        | S5    | 1 session for each subject | Not started | -                                                                                                                                                                                                                                                                                                                                                                                                                                                                          |
| S7                | Planned: the roadmaps and plans are reviewed          | S6    | Not sized                  | Not started | -                                                                                                                                                                                                                                                                                                                                                                                                                                                                          |
| Full verification | Everything, on the branch                             | S7    | -                          | Not started | -                                                                                                                                                                                                                                                                                                                                                                                                                                                                          |

## S1: three roadmaps

### What changes in S1

- `ROADMAP.md` at the root of the repository, in `projects/Oxygen.Engine/` and
  in `projects/Oxygen.Editor/`. A roadmap lists projects, not tasks. A project
  is a large piece of work with one goal and a code name, such as VX for the
  move to Vortex, ED for the editor or R for the content pipeline.
- The root lists the projects of each version. The engine's and the editor's
  list the milestones of their projects, each linked to its plan.
- Issues and slices are not in a roadmap. They stay in GitHub and in the plans.
- The three READMEs link to the roadmaps.

### What S1 deletes

- The lists of what is next in the five documents above. Their milestone
  outcomes, rules and evidence stay.
- `design/oxygen/`, the working papers of this job, once the maintainer has seen
  what each one held and where it went. Its inventory of documents and its
  findings are kept in `plan/`. The crash recovery design and its mockup become
  a proposal of the editor, with its known faults listed.

**Tests:** none. No code changes.

### S1 is done when

- The root roadmap has one row for each project, Engine V0.1 and Editor V0.1,
  and each of their roadmaps has its own projects and codes.
- No other document says which project or milestone comes next.
- The maintainer recognizes their projects in the three roadmaps.

## S2: every document in its place

### What changes in the editor

`design/editor/` moves to `projects/Oxygen.Editor/`:

| Today, in `design/editor/`            | In `projects/Oxygen.Editor/`                                          |
| ------------------------------------- | --------------------------------------------------------------------- |
| `ARCHITECTURE.md`, `PRD.md`           | The root                                                              |
| `PROJECT-LAYOUT.md`                   | The root, as `PROJECT_LAYOUT.md`                                      |
| `README.md` and `lld/README.md`       | `design/README.md`, one map of the designs                            |
| `DESIGN.md`                           | `design/`                                                             |
| `PLAN.md`, `IMPLEMENTATION_STATUS.md` | `plan/`                                                               |
| `plan/`                               | `plan/`                                                               |
| `lld/`, by subject                    | `design/<subject>/`, as below                                         |
| `lld/mockups/`                        | `mockups/` beside the designs that use them                           |
| `ui/`                                 | Its two designs go to `design/scenes/`, its progress notes to `plan/` |

| Subject          | Its designs                                                                                                                                                                                                                                           |
| ---------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `application/`   | `application-density`, `diagnostics-operation-results`, `editor-module-architecture`, `editor-shell`, `project-layout-and-templates`, `project-services`, `project-workspace-shell`, `scope-topology`, `settings-architecture`, `workspace-title-bar` |
| `documents/`     | `document-identity`, `document-kinds`, `documents-and-commands`, `editor-documents`, `history-panel`                                                                                                                                                  |
| `scenes/`        | `environment-authoring`, `property-inspector`, `property-pipeline`, `scene-authoring-model`, `scene-edits`, `scene-explorer`, `scene-instances`, `scenes-module`, `viewport-and-tools`                                                                |
| `assets/`        | `asset-family-modules`, `asset-identity`, `asset-primitives`, `assets-module`, `content-cooking-workflows`, `content-explorer-asset-identity`, `content-pipeline`, `cooking-panel`                                                                    |
| `asset-editors/` | `input-authoring`, `material-editor`, `model-editor`, `script-authoring`, `texture-editor`                                                                                                                                                            |
| `preview/`       | `live-engine-sync`, `live-preview`, `runtime-integration`, `standalone-runtime-validation`                                                                                                                                                            |

### What changes in the engine

| Today, in `projects/Oxygen.Engine/`                                  | Goes to                                                             |
| -------------------------------------------------------------------- | ------------------------------------------------------------------- |
| `src/Oxygen/ARCHITECTURE.md`, `design/PROJECT_LAYOUT.md`             | The root                                                            |
| `design/vortex/lld/`, `design/renderer-core/`                        | `design/vortex/`, and what is replaced to `design/vortex/replaced/` |
| Camera-relative rendering and temporal resolve, in `vortex/lld/`     | `design/proposals/`: they are accepted and not built                |
| `design/renderer-modular/`, `-multiview/` and `-shadows/`            | `design/vortex/replaced/`                                           |
| `design/content-pipeline/`, `design/runtime-core/`                   | `design/content/`, `design/runtime/`                                |
| `design/vortex/milestones/`, `PLAN.md`, `STATUS.md`, `OPEN_ITEMS.md` | Open plans to `plan/`, open items to `ROADMAP.md`                   |

### What must follow the files

- Every link to a moved document, in the 47 Markdown files outside
  `design/editor/` that name it and in the moved files themselves.
- `tools/vortex/CheckDocumentation.py` and the Vortex capture scripts, the path
  of the evidence files in `.gitattributes` and `.pre-commit-config.yaml`, and
  `tooling/tests/test_editor_module_boundaries.py`.
- Comments in twelve engine source files that name a moved document. Some are
  widely used headers, so the build of the full verification is a large one.

**What it deletes:** `design/editor/`, `design/vortex/lld/` and the other
emptied folders. The two `lld/README.md` indexes are joined into the README of
their project's designs or of Vortex, with nothing lost. No other document is
deleted, and no other text is changed except paths.

**Tests:** none added. `test_editor_module_boundaries.py` and the Vortex
document check follow the new paths.

### S2 is done when

- Git shows each document as a rename, except the indexes and those that the
  formatter also wrapped again.
- A search for the old folders finds nothing outside the evidence files.
- No link that worked before is dead.
- The maintainer finds three documents of their choice without searching.

## S3: delete what is obsolete

Every plan, record and replaced design was read and compared with the code. The
maintainer saw the list on 2026-12-23 and approved it.

- What is worth nothing any more is deleted, with the links to it.
- What holds a reason, a rule or a measurement that is nowhere else is deleted
  after that part has moved to the document that owns the subject. The passage
  is compared with the code first.
- What was never built moves to the proposals.

**Tests:** none. The document checks run at the end.

### S3 is done when

- No plan of finished work is left, except the record of the editor's
  milestones.
- No link is dead, and no code comment names a deleted document.

## S4: placed

**What the maintainer sees first:** one table, with every document that moves,
its new place, and why.

- **The built proposals** left `design/proposals/`: source mounts, cooked
  sources, cooked content builders and the examples project. What they name was
  compared with the code. How it behaves is compared in S6.
- **The designs that are not built** went into `design/proposals/`: three of the
  engine and five of the editor. Their readers took them for things that exist.
- **The documents that lay among the source files** are in the `Docs/` of their
  module.
- **Every subject has one home.** The cooking of each kind of asset, for
  example, was told in two folders. The texts are joined in S6, when they are
  read.
- **Every design is listed** in the `design/README.md` of its project.

**Tests:** none. The document checks run at the end.

### S4 is done when

- Every document is in the place that the
  [rules for designs](../rules/designs.md#status-place-name) or for
  [root documents](../rules/documentation.md#root-documents) say.
- `design/proposals/` holds only what is not built.
- Every document with a name of its own is linked, from an index or from the
  README of its module. A README is found by its place.
- No plan holds a rule that is true beyond it, and none holds a design. Nothing
  but plans is in `plan/`, and the working papers of this one, in
  `oxygen-designs/`, which end with S6.
- Every document that an open issue of GitHub names exists on this branch, at
  that path.
- Agents who know nothing answer the maintainer's questions correctly from the
  repository, "what's next?" for the engine and for the editor included. Every
  answer is checked against the documents and the code. What made one wrong is
  corrected when it is a true defect; a document is never worded to make an
  agent pass. New questions then go to new agents. A recommendation may differ
  from the maintainer's; the facts under it may not be wrong.

## S5: named

**What the maintainer sees first:** one table, with the old name and the new one
of every document that changes. Nothing is renamed before the maintainer
approves it.

- A name is the subject, in lowercase with hyphens. No version, date, milestone
  or kind of document: `async_import_pipeline_v2.md` has underscores and a
  version.
- The title of the document says the same as its name.
- Links, code comments and tools that name a document follow it.
- **The indexes become lists of subjects**, as the
  [rule for indexes](../rules/documentation.md#indexes) asks, because names that
  say the subject make their questions and descriptions useless. A description
  that says more than its document moves into the document, as its purpose.
- **Eleven designs leave the source tree** for `design/`, because a reader who
  never touches their module needs them to understand the engine: how a frame
  runs (two), the scene graph, the content model, virtual paths, loose cooked
  content, the pak format, patch resolution, and three on physics.
- **Two documents are split**, because each held two subjects, and no name fits
  both. Their text is not changed. The settings of the editor: who owns, stores
  and changes one, and what each one does. Portable references: how a reference
  finds its target, with the engine's part, and the editor's part, which moves
  to the editor's designs.

**Tests:** none. The document checks run at the end.

### S5 is done when

- Every name and title follows the
  [rules for designs](../rules/designs.md#status-place-name).
- No link is dead, and no code comment names a document that is gone. The open
  issues of GitHub name the new paths too, in the same step.
- No index describes a document.

## S6: contains what it should

One subject at a time,
[read whole with its code](oxygen-designs/README.md#one-set-at-a-time). For each
one:

1. All its documents are read, with the READMEs of its modules and the code they
   describe.
2. The maintainer sees what is wrong, what is missing, what is told twice, and
   what is proposed for each document.
3. The maintainer decides.
4. The documents are corrected, and
   [start as the rules ask](../rules/documentation.md#how-a-document-starts).
   Their review date is the day the maintainer agrees that they are right.

Design thinking is never cut. A design that speaks of a finished milestone as if
it were to come, such as EX07 in the Vortex designs, is corrected. The table is
in the order of the work, and the subjects that others stand on come first.

| Part  | Subject                                                              | Documents | Reviewed |
| ----- | -------------------------------------------------------------------- | --------- | -------- |
| S6.1  | Paks, source mounts, references and loading                          | 22        | -        |
| S6.2  | Importing and cooking                                                | 16        | -        |
| S6.3  | Runtime and profiling                                                | 10        | -        |
| S6.4  | Scene                                                                | 5         | -        |
| S6.5  | Physics                                                              | 4         | -        |
| S6.6  | Input                                                                | 13        | -        |
| S6.7  | Scripting                                                            | 6         | -        |
| S6.8  | Foundations: base, coroutines, files, composition, resource registry | 19        | -        |
| S6.9  | Vortex: the frame and its geometry                                   | 10        | -        |
| S6.10 | Vortex: light and shadow                                             | 14        | -        |
| S6.11 | Vortex: sky and light from it                                        | 5         | -        |
| S6.12 | Vortex: the image and the views                                      | 7         | -        |
| S6.13 | Vortex: data on the GPU, and diagnostics                             | 7         | -        |
| S6.14 | Proposals that are not built                                         | 29        | -        |
| S6.15 | Editor: application and documents                                    | 13        | -        |
| S6.16 | Editor: scenes and preview                                           | 14        | -        |
| S6.17 | Editor: assets and their editors                                     | 13        | -        |
| S6.18 | What is left beside the code and the tools                           | 15        | -        |
| S6.19 | The documents at the roots, and the rules                            | All       | -        |

The roots come last, because they sum up the rest. A plan is read with its
subject, and its design is right before the plan is.

**Tests:** none. The document checks run after each part.

### What is already known

The questions and readings of S4 found these. Each was seen in the documents and
the code on 2026-12-23, unless it says "not checked". Start each part from its
list. The list is not complete, and does not replace the reading. A line leaves
when the document is right, or when the maintainer decided otherwise. "Code"
marks a fault in the code: the maintainer decides what happens to it.

#### S6.1: paks, source mounts, references and loading

- [Root publication](../projects/Oxygen.Engine/design/content/cooked-sources/root-publication.md)
  promises that every listed file is flushed before the index. Its own step 5
  flushes only what the session wrote.
- Code: an editor cook copies files of the previous generation and does not
  flush them (`CookRootImage.cs:81`). A power cut just after the publication
  could damage the current content. Read in the code, not tested.
- [Asynchronous IO](../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/async-io.md)
  says that a load starts its dependencies together. Physics descriptors are
  still read one after the other:
  [CL-01](../projects/Oxygen.Engine/plan/CL-01-parallel-loading.md).

#### S6.2: importing and cooking

- [Texture cooking](../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/texture-cooking.md)
  gives `TextureResourceDesc` 40 bytes in `PakFormat_render.h` in one place, and
  63 bytes in `PakFormat_core.h` in another. The code has the second.
- No design says how bumps become normals
  ([#117](https://github.com/abdes/DroidNet/issues/117)), and nothing in Texture
  cooking says that it is missing.
  [CP-01](../projects/Oxygen.Engine/plan/CP-01-content-formats.md) links no
  design for its S1.
- CP-01 S1 starts from `TextureCooker.cpp`. Texture cooking does not name that
  file.
- [Physics cooking](../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/physics-cooking.md)
  calls itself the source contract.
  [the engine's roadmap](../projects/Oxygen.Engine/ROADMAP.md) says it describes
  a schema that does not exist.
- [Scene cooking](../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/scene-pipeline.md)
  lists volumetric clouds among what it supports. The schema of a scene has no
  clouds.

#### S6.3: runtime and profiling

- [Time management](../projects/Oxygen.Engine/design/runtime/time-management.md)
  says it is approved for Oxygen 1.0. It holds a migration plan and a checklist
  of work. Two of its clocks, `DeterministicClock` and `TimelineClock`, are not
  in the code.
- [The README of the engine loop](../projects/Oxygen.Engine/src/Oxygen/Engine/README.md)
  is titled as an example, gathers a discussion, and opens with a list of work.
  It is what the index gives for the engine loop.
- [Runtime host](../projects/Oxygen.Engine/design/runtime/runtime-host.md) lists
  borderless windows as missing. The launch file has them.
- Runtime host and the design of remote commands speak of milestones of the
  editor. The engine knows nothing of the editor.
- No document says how a game is shipped: which files, in which layout.
  [#78](https://github.com/abdes/DroidNet/issues/78) is part of it.

#### S6.4: scene

- [Scene](../projects/Oxygen.Engine/design/runtime/scene-graph.md) has a table
  of states that is out of date: it calls lights work in progress.
- Code: the comment of `VisibleFilter` (`Scene/Types/Traversal.h:164`) says it
  blocks everything below a hidden node. It skips the node only.
- Code: the header of `SceneComponents.yaml` says that the build of Scene
  generates the code. The build of Data does.
- Nothing says what the public API of Scene should be. The SDK installs its
  internal headers ([#103](https://github.com/abdes/DroidNet/issues/103)).
- [SN-01](../projects/Oxygen.Engine/plan/SN-01-double-precision-world.md) links
  no design for positions in double precision in the scene and in physics.

#### S6.5: physics

- [Physics data](../projects/Oxygen.Engine/design/physics/physics.md) lists the
  hydrator of the physics sidecar as a part of the runtime.
  [Phase contracts](../projects/Oxygen.Engine/design/physics/phases.md) says it
  is not built, and only the DemoShell has one.
- The index of the engine answers how physics works, and never says who creates
  the bodies of a cooked scene.
- Nothing says plainly that a PhysX backend
  ([#133](https://github.com/abdes/DroidNet/issues/133)) has no design.

#### S6.6: input

- [The README of input](../projects/Oxygen.Engine/src/Oxygen/Input/README.md)
  explains again what `Input/Docs` explains: relative values, fixed steps,
  several bindings, activation, priority and consumption. It also lists what is
  delivered and what is missing, which
  [the engine's roadmap](../projects/Oxygen.Engine/ROADMAP.md) holds.

#### S6.7: scripting

- [Scene script hosting](../projects/Oxygen.Engine/design/scripting/scene-script-hosting.md)
  says that the order of script slots is cooked and never read. The engine reads
  it. Its status is out of date too, and a plan of the editor schedules it.
- [The scene scripting API](../projects/Oxygen.Engine/design/scripting/scene-scripting-api.md)
  offers `env:ensure_clouds()` and does not say that nothing draws clouds. The
  Showcase calls it, in `day-night.lua`.
- Not checked: saving a helper script that no slot names seems to reload nothing
  in a running game. No document says it.

#### S6.8: foundations: base, coroutines, files, composition, resource registry

- [Filesystem paths](../projects/Oxygen.Engine/src/Oxygen/Base/Docs/filesystem.md)
  holds two rules for the whole engine: ordinary paths in asset identities, and
  no path conversion in rendering or in identifiers.
  [The C++ rules](../projects/Oxygen.Engine/rules/cpp.md) do not have them.
- [Slot reuse](../projects/Oxygen.Engine/src/Oxygen/Nexus/Docs/bindless-slot-reuse.md)
  describes two ways to reuse a slot, by frame and by fence. Nothing outside
  Nexus uses them. The renderer follows
  [descriptor lifetime](../projects/Oxygen.Engine/src/Oxygen/Graphics/Common/README.md).

#### S6.9: Vortex: the frame and its geometry

- [Stages and services](../projects/Oxygen.Engine/design/vortex/stages-and-services.md)
  and
  [the Vortex architecture](../projects/Oxygen.Engine/design/vortex/architecture.md)
  both say what a stage and a service are. The first also holds rules for
  shaders, beside
  [Shader contracts](../projects/Oxygen.Engine/design/vortex/shader-contracts.md),
  and a second index of the designs.
- [Motion producers](../projects/Oxygen.Engine/design/vortex/runtime-motion-producers.md)
  has the status `ready` and mixes what is built and what is not. Soft bodies
  ([#138](https://github.com/abdes/DroidNet/issues/138)) are one sentence, and
  nothing says whether the choice made for skinned meshes binds them.
- [Editor rendering](../projects/Oxygen.Engine/design/vortex/editor-rendering.md)
  is a design of the engine named after the editor.

#### S6.12: Vortex: the image and the views

- MSAA of the scene ([#46](https://github.com/abdes/DroidNet/issues/46)) has no
  design. VX-AA-01 and VX-OVERLAY-01 both claim the target kept for the editor's
  primitives.
- Depth of field, motion blur, colour tables, lens effects and film grain
  ([#47](https://github.com/abdes/DroidNet/issues/47)) have no design. The
  roadmap leads to
  [Post-processing](../projects/Oxygen.Engine/design/vortex/post-process-service.md),
  which says nothing of them.

#### S6.13: Vortex: data on the GPU, and diagnostics

- [Diagnostics](../projects/Oxygen.Engine/design/vortex/diagnostics-service.md)
  still has the status, the validation, the closure and the replan of M05A, a
  finished milestone. It also holds a rejected proposal, work to do, coding
  rules, rules for scripts that the README of the Vortex tools has, and the
  design of a panel of the DemoShell.
- Diagnostics forbids a second list of debug views. The editor has its own, in
  `ViewportViewModel.Hud.cs`.
- Code: a comment in `ViewModeCatalog.cpp:32` says the editor offers the same
  views. It offers two more.
- No document says how to add a debug view, in the engine and in the editor.

#### S6.14: proposals that are not built

- Four proposals do not start as the rules ask:
  [pak compression](../projects/Oxygen.Engine/design/proposals/pak-compression/README.md),
  [pak signing](../projects/Oxygen.Engine/design/proposals/pak-signing/README.md),
  [direct upload](../projects/Oxygen.Engine/design/proposals/vortex-direct-upload/README.md)
  and
  [virtual geometry](../projects/Oxygen.Engine/design/proposals/virtual-geometry/README.md).
- [Camera-relative rendering](../projects/Oxygen.Engine/design/proposals/camera-relative-rendering/README.md)
  and
  [temporal resolve](../projects/Oxygen.Engine/design/proposals/temporal-resolve/README.md)
  have the status `planned`, which is not a status of a design.
- [Animation](../projects/Oxygen.Engine/design/proposals/animation/README.md)
  names `PakFormat.h` as its file. The code has `PakFormat_animation.h`.
- [Virtual shadow maps](../projects/Oxygen.Engine/design/proposals/virtual-shadow-maps/README.md)
  is accepted, and its plan still waits for the maintainer to review it (S0).
- [VX-VIEW-03](../projects/Oxygen.Engine/plan/VX-VIEW-03-camera-relative-rendering.md),
  [VX-POST-02](../projects/Oxygen.Engine/plan/VX-POST-02-temporal-resolve.md)
  and
  [VX-SHADOW-01](../projects/Oxygen.Engine/plan/VX-SHADOW-01-virtual-shadow-maps.md)
  use states that are not those of a plan, and name a document `PLAN` that is
  gone. VX-SHADOW-01 has a table of decisions.
- VX-FOG-02 brings fog without flicker and without temporal anti-aliasing.
  VX-POST-02 says the missing temporal anti-aliasing is the cause of the same
  issue, [#20](https://github.com/abdes/DroidNet/issues/20).

#### S6.15: editor: application and documents

- [Editor workflows](../projects/Oxygen.Editor/design/editor-workflows.md) and
  section 8 of
  [the editor's architecture](../projects/Oxygen.Editor/ARCHITECTURE.md)
  describe most of the same workflows. The first also holds a second index of
  the designs, and rules for writing them.
- [Documents and commands](../projects/Oxygen.Editor/design/documents/documents-and-commands.md)
  says a second editor is rejected.
  [Editor documents](../projects/Oxygen.Editor/design/documents/editor-documents.md),
  agreed later, says the editor holds no lock, and the code holds none.
- Documents and commands describes `ISceneDocumentCommandService`, which is
  gone.
- [Operation results](../projects/Oxygen.Editor/design/application/diagnostics-operation-results.md)
  says that no shared contract exists. It does. It also groups its codes by
  milestone, says when ED-M01 is complete, and explains the cooking panel again.
- [Editor shell](../projects/Oxygen.Editor/design/application/editor-shell.md)
  lists Rename, Duplicate and the look of the active part as not built, and does
  not design them ([#86](https://github.com/abdes/DroidNet/issues/86)). It also
  decides how notifications look, and so does Operation results.
- [Content folders](../projects/Oxygen.Editor.ContentExplorer/docs/content-folders.md)
  says that the case of a mount name counts.
  [Project layout](../projects/Oxygen.Editor/design/application/project-layout-and-templates.md)
  and the code ignore case.
- Code: the project file is compared only with what was read just before the
  save, so of two editors the last one wins
  (`ProjectManagerService.Metadata.cs`).
- Not checked: `ProjectSceneFiles.Write` writes a scene without comparing it
  with the one on disk. Find who calls it.

#### S6.16: editor: scenes and preview

- [Viewport and tools](../projects/Oxygen.Editor/design/scenes/viewport-and-tools.md)
  says that selection, picking and gizmos are planned. They are built.
- Its list of what redraws a pane lacks what the code has: the pointer entering
  or leaving a gizmo, the settings of gizmos and helpers, a new size or swap
  chain, and a pane not shown yet.
- Not checked: a console variable changed outside a command seems to redraw
  nothing.
- [The scene model](../projects/Oxygen.Editor/design/scenes/scene-authoring-model.md)
  says a new property is one entry in the schema. Files of the engine and of the
  editor also change by hand, and no document lists them.
- Code: the Scene Explorer takes the icon of a node from its name: a camera when
  it ends in `1`, else a calculator (`ThumbnailGenerator.cs:57`).
  `GenerateRandomImage` in the same file has no caller.

#### S6.17: editor: assets and their editors

- [Asset identity](../projects/Oxygen.Editor/design/assets/asset-identity.md)
  applies no naming convention, and says no option does.
  [#79](https://github.com/abdes/DroidNet/issues/79) asks for a command that
  does. The decisions on renaming a product are only in
  [#79](https://github.com/abdes/DroidNet/issues/79) and
  [#80](https://github.com/abdes/DroidNet/issues/80).
- [#79](https://github.com/abdes/DroidNet/issues/79) names section 1.2 of Asset
  identity, which is not there; the rule is in 5.3.
  [#79](https://github.com/abdes/DroidNet/issues/79) and
  [#80](https://github.com/abdes/DroidNet/issues/80) count on slices of a plan
  that is gone, whose numbers now mean something else in
  [ED-M09](../projects/Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md).
- Asset identity lists [#81](https://github.com/abdes/DroidNet/issues/81) as
  open.
  [ED-M09](../projects/Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md)
  has it done.
- [The assets module](../projects/Oxygen.Editor/design/assets/assets-module.md)
  decides that `AssetEntry` carries only data, and lists its badge as one of its
  properties.
  [Content Explorer](../projects/Oxygen.Editor/design/assets/content-explorer-asset-identity.md)
  relies on that badge ([#93](https://github.com/abdes/DroidNet/issues/93)).
- [The Model Editor](../projects/Oxygen.Editor/design/asset-editors/model-editor.md)
  waits for a review by its status.
  [ED-M09](../projects/Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md)
  has it done.
- [Content pipeline](../projects/Oxygen.Editor/design/assets/content-pipeline.md)
  drops what a source holds and the engine lacks, with a warning.
  [the editor's PRD](../projects/Oxygen.Editor/PRD.md) (REQ-040) wants a visible
  failure before publication. The status of Content pipeline names ED-M08, and
  its work is in ED-M09.
- [the editor's PRD](../projects/Oxygen.Editor/PRD.md) says that a rename
  updates every reference.
  [Portable references](../projects/Oxygen.Engine/design/content/portable-references/README.md)
  (R9) says that other projects are not updated.
- [Input authoring](../projects/Oxygen.Editor/design/asset-editors/input-authoring.md)
  says `chord_action` in one place and `linked_action` in another. The schema
  has the second.
- Code: a comment in `ContentExplorerViewModel.Commands.cs:12` says that Undo
  covers the deletes of assets. `AssetRelocationWorkflow.cs` does not record
  them.
- No short document says how two projects share a folder of assets. The answer
  is spread over three designs.

#### S6.18: what is left beside the code and the tools

- [The README of the Project Explorer](../projects/Oxygen.Editor.ProjectExplorer/README.md)
  holds file trees, the setup and the build of the repository, coding, testing
  and contributing rules, and configuration that the README of its `src` has
  too.
- [The README of Pickers](../projects/Oxygen.Editor.Pickers/README.md) lists
  types and members, which the code documents.
- [The README of Aura](../projects/Aura/README.md) and the root README promise
  notifications of the operating system, and never describe them.

#### S6.19: the documents at the roots, and the rules

- [the editor's PRD](../projects/Oxygen.Editor/PRD.md) puts point and spot
  lights and the physical camera outside V0.1 (REQ-009, section 8).
  [the editor's roadmap](../projects/Oxygen.Editor/ROADMAP.md) says not to defer
  them, and they are built.
- [The root roadmap](../ROADMAP.md) says that the engine loads a scene in a
  game. Its physics is loaded only by the demos.
- [The Git rules](../rules/git.md) say to commit each step when it is done. Read
  alone, that skips the approval that [AGENTS.md](../AGENTS.md) asks for.
- No rule says where the design of one module of Vortex lives. By
  [the rules for designs](../rules/designs.md) it would be in the `Docs/` of the
  module, and all of them are in `design/vortex/`.

### S6 is done when

- Nothing is left under [what is already known](#what-is-already-known).
- Every document except the READMEs has a review date.
- No subject is explained in two places.
- `plan/oxygen-designs/` is deleted, because nothing is left in it to do.

## S7: planned

The maintainer reviews the three roadmaps, then the open plans, against
documents that are now right: what is done, what comes next, what is not worth
doing, and what happens to each item under "To decide".

What is already known of the plans, seen on 2026-12-23:

- [ED-M11](../projects/Oxygen.Editor/plan/ED-M11-v01-release-qualification.md),
  the release check, stops at REQ-045 and waits for ED-M07A, 07B, 08 and 09. The
  PRD goes on to REQ-049, and the roadmap puts ED-M10 and ED-M10A before the
  release too. Section 10 of the PRD does not name ED-M10A.
- [ED-M09](../projects/Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md)
  says in two places that its tables are in the order of the work, and they
  differ: [#97](https://github.com/abdes/DroidNet/issues/97) is item 43 in one
  and seventh in the other.
- [ED-M10](../projects/Oxygen.Editor/plan/ED-M10-input-authoring.md) lists IF-1
  as a bug to fix, and as delivered in a second table. IF-4, IF-6, IF-8, IF-9
  and IF-12 may be delivered too.
- ED-M08 has the title "Remaining deliverables" over slices that are validated.
- [#119](https://github.com/abdes/DroidNet/issues/119), the choice of the GPU in
  the editor, is open and in no roadmap or plan.
- [#90](https://github.com/abdes/DroidNet/issues/90) can start before
  [#89](https://github.com/abdes/DroidNet/issues/89) by its text.
  [ED-M09](../projects/Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md)
  makes it wait.

### S7 is done when

- The three roadmaps and every open plan have a review date.
- No item is under "To decide" without the maintainer having decided to keep it
  there.

## Full verification

**This plan ends before the merge, and nothing in it waits for the merge.** On
the branch, in this order:

1. The maintainer builds the engine, because comments changed in its headers,
   and its tests and those of the editor's module boundaries pass.
2. The hooks, the Markdown check and the search for dead links pass on every
   document. Every document that an open issue of GitHub names exists at that
   path.
3. What the slices found and did not settle is in a roadmap, by the maintainer's
   decision.
4. `plan/oxygen-designs/` and this plan are deleted. Its decisions are in the
   rules by then.

Then the maintainer merges it into its parent branch,
`feature/81-source-mounts`, when they choose to.

## What was decided

The maintainer decided these on 2026-12-22.

- **The editor's documents live in `projects/Oxygen.Editor/`.** Rejected:
  keeping `design/editor/`, which leaves one project's designs at the top of the
  repository.
- **Vortex's milestones move out of its designs**, with the tool that checks
  them. Rejected: an exception for Vortex.
- **A roadmap points to plans and holds no details.** Rejected: one `PLAN.md`
  with both the order and the details.
- **A root document exists only when it has something to say.** The editor has
  no `BUILD_SYSTEM.md`, because it builds like every C# project. Rejected: the
  same set in both projects.
- **Finished work leaves no plan behind.** Its reasons go to the designs, and
  Git keeps the rest. Rejected: an archive folder, which people and agents read
  as if it were current.

On 2026-12-23:

- **The plan follows the maintainer's bar**, one outcome for each step: placed,
  named, containing what it should, planned. Rejected: finishing names and
  content together, one subject at a time, which shows no outcome for all
  documents until the very end.
- **What the documents say is part of this plan.** Rejected: names and places
  only, which leaves well-named documents that may be wrong.
- **A design that is accepted and not built stays with the proposals**, whatever
  its subject. Rejected: beside the built designs of its subject, where a reader
  takes it for something that exists.
- **An index lists subjects and says nothing about them.** The maintainer asks,
  and an agent reads what it needs and answers. Rejected: an index of questions,
  which can never be complete and goes stale with every answer; and a tool that
  copies the purposes into the index, which keeps a copy nobody needs.
- **"Architecture" goes from a name when it follows a subject**, and stays when
  it stands alone, because there it is the subject: how the parts fit together.
  Rejected: taking it for a kind of document everywhere.
- **Capitals are for the documents at the root of a project.** Those of Vortex
  get lowercase names, because it is a module. Rejected: `shared-contracts.md`
  for the two `DESIGN.md`, a name that says nothing and invites whatever has no
  place.
- **The maintainer decides, from what a document says, whether it belongs in
  `design/`.** Rejected: a rule that decides it.
- **S5 also moves and splits these documents.** Rejected: waiting for S6, which
  would change the same paths and links twice.
