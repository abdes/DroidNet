# One place for each Oxygen document

| Status | Last updated | Delivers                                                                                                                                        | Branch                         |
| ------ | ------------ | ----------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------ |
| Active | 2026-12-22   | The places set by the rules for [designs](../rules/designs.md#status-place-name) and [root documents](../rules/documentation.md#root-documents) | Same: `docs/design-discipline` |

At the end, one roadmap shows the projects of each version, and the engine and
the editor each have one with their milestones. The engine and the editor each
hold their own documents, in the same places. Today the order of work is in five
documents, and the editor's documents are outside the editor.

## Not included

- **What the designs say.** Checking them against the code, joining the ones
  that overlap and writing a better architecture document is a job of its own.
  [Its working papers](oxygen-designs/README.md) are kept.
- **New names for designs.** A document gets its final name when it is worked
  on.
- **The other DroidNet projects**. They change when Oxygen needs them.
- **Any change to the rules**, except the path `design/editor/` in `AGENTS.md`
  and `rules/designs.md`, which stops existing.

## Slices

Two slices. Only the maintainer can judge the roadmaps of S1. S2 moves files, so
tools can check it. The slicing is final.

| Slice             | Result                                                | Needs | Size      | State                      | Proof                                                                       |
| ----------------- | ----------------------------------------------------- | ----- | --------- | -------------------------- | --------------------------------------------------------------------------- |
| S1                | Three roadmaps show the projects and their milestones | -     | 1 session | Done                       | The maintainer agreed with the roadmaps; document checks pass, no dead link |
| S2                | Every engine and editor document is in its own place  | S1    | 1 session | Done                       | 302 files moved; no dead link; no text lost; boundary tests 6/6             |
| Full verification | Once, for the whole feature                           | S2    | -         | Waiting for the maintainer | -                                                                           |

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

- The root roadmap shows every project of version 0.1 on one screen.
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
| `design/vortex/milestones/`, `PLAN.md`, `STATUS.md`, `OPEN_ITEMS.md` | `plan/vortex/`                                                      |

### What must follow the files

- Every link to a moved document, in the 47 Markdown files outside
  `design/editor/` that name it and in the moved files themselves.
- `tools/vortex/CheckDocumentation.py` and the Vortex capture scripts, the path
  of the evidence files in `.gitattributes` and `.pre-commit-config.yaml`, and
  `tooling/tests/test_editor_module_boundaries.py`.
- Comments in twelve engine source files that name a moved document. Some are
  widely used headers, so the next engine build is a large one. The engine has
  to be built for this branch anyway: its `CMakeLists.txt` changed and was not
  built since.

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
