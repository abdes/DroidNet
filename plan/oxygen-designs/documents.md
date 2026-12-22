# The documents we have

Last updated: 2026-12-22

Part of [better designs for Oxygen](README.md). This is the list of what exists,
grouped by subject, so that each set of documents can be worked on its own. **It
decides nothing.** What happens to a document is proposed after I have read it
whole, with the rest of its set and its code.

The notes are first impressions. Documents marked ◆ I read in depth, though not
always to the last line. For the others I read the opening and the structure.

Not listed one by one: the 103 records under
[Vortex milestones](../../projects/Oxygen.Engine/plan/vortex), and the short
READMEs of the editor modules, examples and tools, which are read with their
subject. The other DroidNet projects are not part of this job.

## Engine: the top

Where a newcomer lands.

| Document                                                                | First impression                                                                                 |
| ----------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------ |
| [README.md](../../projects/Oxygen.Engine/README.md)                     | The way in to the project.                                                                       |
| [ARCHITECTURE.md](../../projects/Oxygen.Engine/ARCHITECTURE.md)         | A module map and overview, already meant as the starting point. The front page should lead here. |
| [BUILD_SYSTEM.md](../../projects/Oxygen.Engine/BUILD_SYSTEM.md)         | Three users, then thirteen principles. Reads very well.                                          |
| [PROJECT_LAYOUT.md](../../projects/Oxygen.Engine/PROJECT_LAYOUT.md)     | Short and clear.                                                                                 |
| [cmake/README.md](../../projects/Oxygen.Engine/cmake/README.md)         | Helper reference.                                                                                |
| [cmake/SDK_README.md](../../projects/Oxygen.Engine/cmake/SDK_README.md) | For users of the installed SDK.                                                                  |

## Engine: Vortex, the whole

The renderer's own front door is good; I would leave its shape.

| Document                                                                          | First impression                                                                                                    |
| --------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------- |
| [README.md](../../projects/Oxygen.Engine/design/vortex/README.md)                 | Starts from the reader's question. The model for the engine's front page.                                           |
| [ARCHITECTURE.md](../../projects/Oxygen.Engine/design/vortex/ARCHITECTURE.md) ◆   | Drivers, axioms, context diagrams. Long because the subject is. Its status still says initial baseline.             |
| [DESIGN.md](../../projects/Oxygen.Engine/design/vortex/DESIGN.md)                 | Cross-cutting decisions beside a map of the other designs. Check it against ARCHITECTURE for repeated explanations. |
| [PRD.md](../../projects/Oxygen.Engine/design/vortex/PRD.md)                       | What the renderer is for.                                                                                           |
| [PROJECT-LAYOUT.md](../../projects/Oxygen.Engine/design/vortex/PROJECT-LAYOUT.md) | Placement rules with a decision flowchart.                                                                          |
| [PLAN.md](../../projects/Oxygen.Engine/plan/vortex/PLAN.md)                       | Plan. Belongs to the engine.                                                                                        |
| [STATUS.md](../../projects/Oxygen.Engine/plan/vortex/STATUS.md)                   | Generated from the milestones.                                                                                      |
| [OPEN_ITEMS.md](../../projects/Oxygen.Engine/plan/vortex/OPEN_ITEMS.md)           | The list of unfinished work.                                                                                        |
| [lld/README.md](../../projects/Oxygen.Engine/design/vortex/README.md)             | Index. Could follow a frame, or a reader's question.                                                                |

## Engine: Vortex, scene and views

How a frame is prepared and which views it renders.

| Document                                                                                                          | First impression                                                                                                          |
| ----------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| [multi-view-composition.md](../../projects/Oxygen.Engine/design/vortex/multi-view-composition.md) ◆               | Strong scenario, the comparison with Unreal, view state owned by its producer. M06A slices and acceptance run through it. |
| [scene-renderer-shell.md](../../projects/Oxygen.Engine/design/vortex/scene-renderer-shell.md)                     | Began as a phase 2 contract and grew. Separate what the shell is from how it was delivered.                               |
| [sceneprep-refactor.md](../../projects/Oxygen.Engine/design/vortex/sceneprep-refactor.md)                         | The contract from scene to prepared frame, named after the refactor that produced it.                                     |
| [init-views.md](../../projects/Oxygen.Engine/design/vortex/init-views.md)                                         | Its overlap with scene preparation needs a careful read.                                                                  |
| [scene-textures.md](../../projects/Oxygen.Engine/design/vortex/scene-textures.md)                                 | The four-part contract is the idea. A format migration checklist comes before it.                                         |
| [runtime-motion-producers.md](../../projects/Oxygen.Engine/design/vortex/runtime-motion-producers.md)             | Who produces motion, and when. Needs a timeline.                                                                          |
| [offscreen-rendering.md](../../projects/Oxygen.Engine/design/vortex/offscreen-rendering.md)                       | Implementation notes come before the design.                                                                              |
| [editor-rendering.md](../../projects/Oxygen.Engine/design/vortex/editor-rendering.md)                             | Engine capabilities named after the editor. Each belongs with the engine subject it extends.                              |
| [camera-relative-rendering.md](../../projects/Oxygen.Engine/design/proposals/camera-relative-rendering/README.md) | Decided, not built. States the numeric idea at once.                                                                      |

## Engine: Vortex, geometry and visibility

From depth to what is drawn.

| Document                                                                        | First impression                                                            |
| ------------------------------------------------------------------------------- | --------------------------------------------------------------------------- |
| [depth-prepass.md](../../projects/Oxygen.Engine/design/vortex/depth-prepass.md) | Short. Phase header, otherwise focused.                                     |
| [occlusion.md](../../projects/Oxygen.Engine/design/vortex/occlusion.md) ◆       | One of the best. Used as an example to learn from.                          |
| [hzb.md](../../projects/Oxygen.Engine/design/vortex/hzb.md)                     | Focused, with the pyramid's geometry and conventions. Stale header.         |
| [base-pass.md](../../projects/Oxygen.Engine/design/vortex/base-pass.md)         | "Seams required before stage 9" was a delivery concern; the rest is design. |
| [translucency.md](../../projects/Oxygen.Engine/design/vortex/translucency.md)   | Scoped as a milestone.                                                      |
| [gpu-feedback.md](../../projects/Oxygen.Engine/design/vortex/gpu-feedback.md)   | Short contract.                                                             |
| [upload.md](../../projects/Oxygen.Engine/design/vortex/upload.md)               | Good rules; who needs them and why comes late.                              |

## Engine: Vortex, light, shadow and sky

The largest family. The reader needs to know which of these to open first.

| Document                                                                                                    | First impression                                                                                                                                         |
| ----------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| [lighting-service.md](../../projects/Oxygen.Engine/design/vortex/lighting-service.md)                       | Data, execution, failure. Needs the way in for the four documents around it.                                                                             |
| [lighting-decisions.md](../../projects/Oxygen.Engine/design/vortex/lighting-decisions.md)                   | Six decisions with their evidence. Precious; link each from the place it governs.                                                                        |
| [lighting-gpu-abi.md](../../projects/Oxygen.Engine/design/vortex/lighting-gpu-abi.md)                       | Reference already apart from the design, which is what I would do elsewhere.                                                                             |
| [lighting-properties.md](../../projects/Oxygen.Engine/design/vortex/lighting-properties.md)                 | Reference, with migration notes.                                                                                                                         |
| [deferred-lighting.md](../../projects/Oxygen.Engine/design/vortex/deferred-lighting.md)                     | Exposure delivery notes before the scope.                                                                                                                |
| [shadow-service.md](../../projects/Oxygen.Engine/design/vortex/shadow-service.md) ◆                         | Phase 4C and M05D history around the design. Receives links to the reasoning in the older shadow design.                                                 |
| [shadow-local-lights.md](../../projects/Oxygen.Engine/design/vortex/shadow-local-lights.md)                 | Two deliveries layered on each other.                                                                                                                    |
| [point-shadow-filtering.md](../../projects/Oxygen.Engine/design/vortex/point-shadow-filtering.md)           | A decision, its evidence and its follow-up.                                                                                                              |
| [conventional-shadow-sharing.md](../../projects/Oxygen.Engine/design/vortex/conventional-shadow-sharing.md) | States its result first. 783 lines need a picture of who shares what.                                                                                    |
| [virtual-shadow-maps.md](../../projects/Oxygen.Engine/design/vortex/virtual-shadow-maps.md)                 | Decided, not built.                                                                                                                                      |
| [indirect-lighting-service.md](../../projects/Oxygen.Engine/design/vortex/indirect-lighting-service.md)     | Short and focused.                                                                                                                                       |
| [captured-sky-ibl.md](../../projects/Oxygen.Engine/design/vortex/captured-sky-ibl.md)                       | States purpose and gives reading paths.                                                                                                                  |
| [cubemap-processing.md](../../projects/Oxygen.Engine/design/vortex/cubemap-processing.md)                   | Focused. Check its boundary with captured sky.                                                                                                           |
| [skybox-static-skylight.md](../../projects/Oxygen.Engine/design/vortex/skybox-static-skylight.md)           | Opens with the distinction people miss.                                                                                                                  |
| [environment-service.md](../../projects/Oxygen.Engine/design/vortex/environment-service.md)                 | Atmosphere, fog, authoring, serialization, a demo panel and the renderer's translation, with status in between. Needs a full read before I cut anything. |

## Engine: Vortex, image and measurement

| Document                                                                                        | First impression                                                                  |
| ----------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------- |
| [post-process-service.md](../../projects/Oxygen.Engine/design/vortex/post-process-service.md) ◆ | The hardest and most telling. Checkpoints 2 and 3.                                |
| [exposure.md](../../projects/Oxygen.Engine/design/vortex/exposure.md)                           | Equations and metering. Read together with post-processing, which owns the state. |
| [temporal-resolve.md](../../projects/Oxygen.Engine/design/proposals/temporal-resolve/README.md) | Decided, not built.                                                               |
| [diagnostics-service.md](../../projects/Oxygen.Engine/design/vortex/diagnostics-service.md)     | Ledger, debug modes, timeline and captures, inside a milestone's closure.         |
| [gpu-work-summary.md](../../projects/Oxygen.Engine/design/vortex/gpu-work-summary.md)           | Says what it is for and who uses it.                                              |
| [shader-contracts.md](../../projects/Oxygen.Engine/design/vortex/shader-contracts.md)           | Rules every shader follows, and reference for particular ones.                    |

## Engine: renderer foundations

Subjects that outlived the renderer they were written for, and some that did
not.

| Document                                                                                                                   | First impression                                                                                                         |
| -------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| [bindless-architecture.md](../../projects/Oxygen.Engine/design/vortex/bindless-architecture.md) ◆                          | One of the best. A few references to the old renderer to correct.                                                        |
| [bindless-rendering-design.md](../../projects/Oxygen.Engine/design/vortex/bindless-rendering-design.md)                    | The renderer's use of bindless. Read beside the architecture and against Vortex.                                         |
| [bindless-root-signature-design.md](../../projects/Oxygen.Engine/design/vortex/replaced/bindless-root-signature-design.md) | The original guide (2025). Shows where the current model came from.                                                      |
| [physically-based-rendering.md](../../projects/Oxygen.Engine/design/vortex/physically-based-rendering.md)                  | The mathematics everything else relies on. Needs a way in for non-specialists.                                           |
| [anti-aliasing-strategy.md](../../projects/Oxygen.Engine/design/vortex/replaced/anti-aliasing-strategy.md)                 | Recommended MSAA for a forward renderer. Vortex rejects it, with reasons, in temporal resolve. The pair tells the story. |
| [forward-pipeline-design.md](../../projects/Oxygen.Engine/design/vortex/replaced/forward-pipeline-design.md)               | Defines render graphs as coroutines, interception and composition. The pipeline is gone; check which ideas Vortex kept.  |
| [physical-lighting-roadmap.md](../../projects/Oxygen.Engine/design/vortex/replaced/physical-lighting-roadmap.md)           | A historical roadmap with principles and a glossary worth keeping within reach.                                          |
| [lightbench.md](../../projects/Oxygen.Engine/design/vortex/lightbench.md)                                                  | What the reference scene must show.                                                                                      |
| [post-process-panel-design.md](../../projects/Oxygen.Engine/design/vortex/post-process-panel-design.md)                    | Short. Belongs to the DemoShell's subject.                                                                               |

## Engine: the modular renderer

The renderer before Vortex. Its split into capability families and its harnesses
need comparing with what Vortex took.

| Document                                                                                                                                   | First impression                                             |
| ------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------ |
| [modular-renderer-prd.md](../../projects/Oxygen.Engine/design/vortex/replaced/modular-renderer-prd.md)                                     | Scenarios, including single-pass and render-graph harnesses. |
| [modular-renderer-architecture.md](../../projects/Oxygen.Engine/design/vortex/replaced/modular-renderer-architecture.md)                   | Layers, ownership and boundary heuristics.                   |
| [modular-renderer-design.md](../../projects/Oxygen.Engine/design/vortex/replaced/modular-renderer-design.md)                               | The scenario factory model and the service extraction guide. |
| [modular-renderer-implementation-plan.md](../../projects/Oxygen.Engine/design/vortex/replaced/modular-renderer-implementation-plan.md)     | Completed plan.                                              |
| [modular-renderer-implementation-status.md](../../projects/Oxygen.Engine/design/vortex/replaced/modular-renderer-implementation-status.md) | Final status.                                                |

## Engine: multiple views, first design

The principles are the shortest statement anywhere of how Oxygen thinks about
views.

| Document                                                                                                                               | First impression                                                                             |
| -------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| [multiview-architecture-principles.md](../../projects/Oxygen.Engine/design/vortex/replaced/multiview-architecture-principles.md) ◆     | Ten principles. I would check each against Vortex: still true, changed, or dropped, and why. |
| [multiview-rendering-design.md](../../projects/Oxygen.Engine/design/vortex/replaced/multiview-rendering-design.md) ◆                   | The view as the single source of truth.                                                      |
| [multiview-per-view-culling.md](../../projects/Oxygen.Engine/design/vortex/replaced/multiview-per-view-culling.md) ◆                   | Why upload is per frame and culling per view.                                                |
| [multiview-sparse-transform-uploads.md](../../projects/Oxygen.Engine/design/vortex/replaced/multiview-sparse-transform-uploads.md) ◆   | Atlas against transient buffer, with the comparison.                                         |
| [multiview-basic-types.md](../../projects/Oxygen.Engine/design/vortex/replaced/multiview-basic-types.md) ◆                             | Vocabulary of that design.                                                                   |
| [multiview-flow-diagrams.md](../../projects/Oxygen.Engine/design/vortex/replaced/multiview-flow-diagrams.md) ◆                         | The frame flow, drawn.                                                                       |
| [multiview-legacy-implementation-plan.md](../../projects/Oxygen.Engine/design/vortex/replaced/multiview-legacy-implementation-plan.md) | Superseded plan. It records the options weighed; read for those first.                       |

## Engine: shadows, first design

| Document                                                                                                                                 | First impression                                                                                        |
| ---------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| [conventional-shadow-map-architecture.md](../../projects/Oxygen.Engine/design/vortex/replaced/conventional-shadow-map-architecture.md) ◆ | Teaches cascades, sample distribution maps and caster culling. Its ideas live on in the shadow service. |
| [depth-prepass-remediation-plan.md](../../projects/Oxygen.Engine/design/vortex/replaced/depth-prepass-remediation-plan.md)               | Plan. Holds the comparison with Unreal; read for reasoning before anything else.                        |
| [light-culling-remediation-plan.md](../../projects/Oxygen.Engine/design/vortex/replaced/light-culling-remediation-plan.md)               | Retired plan. Same caution.                                                                             |

## Engine: content cooking

Four subjects are explained twice, here and beside the code. Both texts of each
pair are read together.

| Document                                                                                                                                   | First impression                                                                                  |
| ------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------- |
| [geometry-cooking-architecture.md](../../projects/Oxygen.Engine/design/content/geometry-cooking-architecture.md)                           | With `geometry_work_pipeline_v2`. Opens with twelve status items.                                 |
| [material-cooking-architecture.md](../../projects/Oxygen.Engine/design/content/material-cooking-architecture.md)                           | With `material_work_pipeline_v2`.                                                                 |
| [buffer-cooking-architecture.md](../../projects/Oxygen.Engine/design/content/buffer-cooking-architecture.md)                               | With `buffer_work_pipeline_v2`.                                                                   |
| [texture-cooking-architecture.md](../../projects/Oxygen.Engine/design/content/texture-cooking-architecture.md)                             | With `texture_work_pipeline_v2`.                                                                  |
| [input-cooking-architecture.md](../../projects/Oxygen.Engine/design/content/input-cooking-architecture.md) ◆                               | One known wrong statement, a removed field and a contradiction to settle.                         |
| [physics-cooking-architecture.md](../../projects/Oxygen.Engine/design/content/physics-cooking-architecture.md)                             | Descriptor domains, authoring reference and binary contracts. The soft body table is out of date. |
| [scene-scripting-cooking-design.md](../../projects/Oxygen.Engine/design/content/scene-scripting-cooking-design.md)                         | With `scripting_pipelines`, which is newer.                                                       |
| [pak-builder-api-specification.md](../../projects/Oxygen.Engine/design/content/pak-builder-api-specification.md)                           | With `paktool_design`. The two share the packaging contract.                                      |
| [pakgen-supersession-architecture.md](../../projects/Oxygen.Engine/design/content/pakgen-supersession-architecture.md)                     | Why descriptors became native. PakGen is gone; the reasoning explains today's shape.              |
| [shaderbake-vnext-design.md](../../projects/Oxygen.Engine/design/content/shaderbake-vnext-design.md)                                       | Problem, terms, contracts. Check it against the tool's README.                                    |
| [pak-v7-animation-format-specification.md](../../projects/Oxygen.Engine/design/content/pak-v7-animation-format-specification.md)           | Specified for animation. What is built must be checked and said.                                  |
| [pak-v7-physics-format-specification.md](../../projects/Oxygen.Engine/design/content/pak-v7-physics-format-specification.md)               | With the physics cooking design and `physics.md`.                                                 |
| [pak-format-evolution-ideas.md](../../projects/Oxygen.Engine/design/content/pak-format-evolution-ideas.md)                                 | Ideas, none built, and it says so. Belongs with proposals.                                        |
| [pak-v7-input-format-historical-reference.md](../../projects/Oxygen.Engine/design/content/pak-v7-input-format-historical-reference.md)     | The earlier input format.                                                                         |
| [scripting-pak-format-phase-2-legacy-design.md](../../projects/Oxygen.Engine/design/content/scripting-pak-format-phase-2-legacy-design.md) | The earlier scripting format, with thirty code examples.                                          |
| [json-schema-usage-inventory.md](../../projects/Oxygen.Engine/design/content/json-schema-usage-inventory.md)                               | An audit snapshot that calls itself outdated.                                                     |
| [cooker-test-suite-plan.md](../../projects/Oxygen.Engine/design/content/cooker-test-suite-plan.md)                                         | Plan with the rationale of the test tiers. That rationale should find a home.                     |
| [engine-review-sets.md](../../projects/Oxygen.Engine/design/content/engine-review-sets.md)                                                 | Review working paper.                                                                             |
| [input-cooking-implementation-plan.md](../../projects/Oxygen.Engine/design/content/input-cooking-implementation-plan.md)                   | Historical ledger.                                                                                |
| [pak-builder-execution-plan.md](../../projects/Oxygen.Engine/design/content/pak-builder-execution-plan.md)                                 | Historical ledger.                                                                                |
| [pakgen-supersession-implementation-plan.md](../../projects/Oxygen.Engine/design/content/pakgen-supersession-implementation-plan.md)       | Historical ledger.                                                                                |
| [physics-cooking-implementation-plan.md](../../projects/Oxygen.Engine/design/content/physics-cooking-implementation-plan.md)               | Historical ledger.                                                                                |

## Engine: running a scene

| Document                                                                                                                           | First impression                                                                             |
| ---------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| [runtime-core/scene-composition.md](../../projects/Oxygen.Engine/design/runtime/scene-composition.md) ◆                            | Receives the engine half of the editor's scene instances. Checkpoint 5.                      |
| [runtime-core/scene-instantiation-and-player.md](../../projects/Oxygen.Engine/design/runtime/scene-instantiation-and-player.md)    | Built. Speaks of today's code as it was before.                                              |
| [runtime-core/runtime-host.md](../../projects/Oxygen.Engine/design/runtime/runtime-host.md) ◆                                      | Host, play sessions, debug UI and player, with a review log and a build diary in the header. |
| [runtime-core/commands-and-remote-control.md](../../projects/Oxygen.Engine/design/runtime/commands-and-remote-control.md)          | One idea, stated in a sentence: every interaction is a command.                              |
| [runtime-core/time-management-system-design.md](../../projects/Oxygen.Engine/design/runtime/time-management-system-design.md) ◆    | The clock domains are excellent. Migration and checklists surround them.                     |
| [scripting/scene-script-hosting.md](../../projects/Oxygen.Engine/design/scripting/scene-script-hosting.md)                         | Good summary and model; baseline and delivery to separate.                                   |
| [scripting/script-parameter-declarations.md](../../projects/Oxygen.Engine/design/scripting/script-parameter-declarations.md)       | A question, how others answer it, options, decision. An example to learn from.               |
| [scripting/script-diagnostics.md](../../projects/Oxygen.Engine/design/scripting/script-diagnostics.md)                             | Starts with what the user sees.                                                              |
| [scripting/scene-scripting-api-v1.md](../../projects/Oxygen.Engine/design/scripting/scene-scripting-api-v1.md)                     | API reference with goals and readiness tables.                                               |
| [scripting/content-scripting-api-v7.md](../../projects/Oxygen.Engine/design/scripting/content-scripting-api-v7.md)                 | Same.                                                                                        |
| [profiling/unified-profiling-architecture.md](../../projects/Oxygen.Engine/design/profiling/unified-profiling-architecture.md)     | Clear system context and diagrams.                                                           |
| [profiling/built-in-gpu-timing-architecture.md](../../projects/Oxygen.Engine/design/profiling/built-in-gpu-timing-architecture.md) | Clear. Check it against the GPU work summary.                                                |
| [profiling/profiling-developer-guide.md](../../projects/Oxygen.Engine/design/profiling/profiling-developer-guide.md)               | A guide that begins with a mental model.                                                     |
| [physics/softbody-vehicle-remediation-plan.md](../../projects/Oxygen.Engine/design/physics/softbody-vehicle-remediation-plan.md)   | Plan. Its transform-space contract is design and must not be lost.                           |

## Engine: proposals

| Document                                                                                                                               | First impression                                                                                |
| -------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------- |
| [virtual-geometry/README.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/README.md) ◆                               | Example to learn from.                                                                          |
| [virtual-geometry/geometry-compilation.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-compilation.md)     | Part of it.                                                                                     |
| [virtual-geometry/geometry-format.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-format.md)               | Part of it.                                                                                     |
| [virtual-geometry/geometry-rendering.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-rendering.md)         | Part of it.                                                                                     |
| [virtual-geometry/geometry-resources.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-resources.md)         | Part of it.                                                                                     |
| [virtual-geometry/geometry-selection.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-selection.md)         | Part of it.                                                                                     |
| [virtual-geometry/geometry-streaming.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-streaming.md)         | Part of it.                                                                                     |
| [virtual-geometry/page-residency.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/page-residency.md)                 | Part of it.                                                                                     |
| [virtual-geometry/paged-resource-backing.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/paged-resource-backing.md) | Part of it.                                                                                     |
| [virtual-geometry/references.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/references.md)                         | Part of it. Good practice: says what a reference proves.                                        |
| [virtual-geometry/terrain.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/terrain.md)                               | Part of it.                                                                                     |
| [pak-compression/README.md](../../projects/Oxygen.Engine/design/proposals/pak-compression/README.md)                                   | Open proposal.                                                                                  |
| [pak-signing/README.md](../../projects/Oxygen.Engine/design/proposals/pak-signing/README.md)                                           | Open proposal.                                                                                  |
| [vortex-direct-upload/README.md](../../projects/Oxygen.Engine/design/proposals/vortex-direct-upload/README.md)                         | Open proposal. Mentions an alignment bug to check.                                              |
| [portable-references/README.md](../../projects/Oxygen.Engine/design/proposals/portable-references/README.md)                           | In progress. Opens with a studio and its needs. Example to learn from.                          |
| [portable-references/design.md](../../projects/Oxygen.Engine/design/proposals/portable-references/design.md)                           | In progress. Covers engine and editor; the boundary needs a decision at checkpoint 5.           |
| [portable-references/plan.md](../../projects/Oxygen.Engine/design/proposals/portable-references/plan.md)                               | Live plan. Not touched while the work runs.                                                     |
| [source-mounts/README.md](../../projects/Oxygen.Engine/design/proposals/source-mounts/README.md)                                       | Built. Becomes the design, scenarios included.                                                  |
| [cooked-sources/README.md](../../projects/Oxygen.Engine/design/proposals/cooked-sources/README.md)                                     | Built. Becomes the design.                                                                      |
| [cooked-sources/root-publication.md](../../projects/Oxygen.Engine/design/proposals/cooked-sources/root-publication.md)                 | Built. A protocol told through its readers and writers.                                         |
| [cooked-content-builders/README.md](../../projects/Oxygen.Engine/design/proposals/cooked-content-builders/README.md)                   | Built. Becomes the design of the test builders.                                                 |
| [examples-project/README.md](../../projects/Oxygen.Engine/design/proposals/examples-project/README.md)                                 | Built. Already says which section describes the past.                                           |
| [texture-slots/plan.md](../../projects/Oxygen.Engine/design/proposals/texture-slots/plan.md)                                           | Finished plan that also holds the feature's decisions. They need a home in the material design. |

## Engine: base modules

Beside their code, and staying there.

| Document                                                                                                                               | First impression                                           |
| -------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------- |
| [Base/Docs/Filesystem.md](../../projects/Oxygen.Engine/src/Oxygen/Base/Docs/Filesystem.md)                                             | Short.                                                     |
| [Base/Docs/Hashing.md](../../projects/Oxygen.Engine/src/Oxygen/Base/Docs/Hashing.md)                                                   | Short.                                                     |
| [Base/Docs/Logging.md](../../projects/Oxygen.Engine/src/Oxygen/Base/Docs/Logging.md)                                                   | Guide.                                                     |
| [Base/Docs/StateMachine.md](../../projects/Oxygen.Engine/src/Oxygen/Base/Docs/StateMachine.md)                                         | Guide with examples.                                       |
| [Clap/README.md](../../projects/Oxygen.Engine/src/Oxygen/Clap/README.md)                                                               | Guide.                                                     |
| [Commands/README.md](../../projects/Oxygen.Engine/src/Oxygen/Commands/README.md)                                                       | Points to its design.                                      |
| [Control/README.md](../../projects/Oxygen.Engine/src/Oxygen/Control/README.md)                                                         | Points to its design.                                      |
| [Console/README.md](../../projects/Oxygen.Engine/src/Oxygen/Console/README.md)                                                         | Goals, model, policy.                                      |
| [Composition/README.md](../../projects/Oxygen.Engine/src/Oxygen/Composition/README.md)                                                 | Status first, then a good account of hybrid storage.       |
| [Composition/TRULY_GLOBAL_OBJECTS.md](../../projects/Oxygen.Engine/src/Oxygen/Composition/TRULY_GLOBAL_OBJECTS.md)                     | A real problem, then its solution.                         |
| [Core/README.md](../../projects/Oxygen.Engine/src/Oxygen/Core/README.md)                                                               | Describes one validation pattern; its title should say so. |
| [Core/Types/README.md](../../projects/Oxygen.Engine/src/Oxygen/Core/Types/README.md)                                                   | Short.                                                     |
| [Core/Tools/README.md](../../projects/Oxygen.Engine/src/Oxygen/Core/Tools/README.md)                                                   | Short.                                                     |
| [Core/Tools/BindlessCodeGen/README.md](../../projects/Oxygen.Engine/src/Oxygen/Core/Tools/BindlessCodeGen/README.md)                   | Tool guide.                                                |
| [Core/Tools/BindlessCodeGen/examples/README.md](../../projects/Oxygen.Engine/src/Oxygen/Core/Tools/BindlessCodeGen/examples/README.md) | Examples.                                                  |
| [Loader/README.md](../../projects/Oxygen.Engine/src/Oxygen/Loader/README.md)                                                           | Two modes and why.                                         |
| [TextWrap/README.md](../../projects/Oxygen.Engine/src/Oxygen/TextWrap/README.md)                                                       | Guide.                                                     |
| [ImGui/README.md](../../projects/Oxygen.Engine/src/Oxygen/ImGui/README.md)                                                             | Starts with why it exists.                                 |
| [ImGui/Icons/README.md](../../projects/Oxygen.Engine/src/Oxygen/ImGui/Icons/README.md)                                                 | Guide.                                                     |
| [OxCo/README.md](../../projects/Oxygen.Engine/src/Oxygen/OxCo/README.md)                                                               | Purpose and a motivating example.                          |
| [OxCo/Docs/AsyncIO.md](../../projects/Oxygen.Engine/src/Oxygen/OxCo/Docs/AsyncIO.md) ◆                                                 | Clear, with decisions.                                     |
| [OxCo/Docs/Live_Objects.md](../../projects/Oxygen.Engine/src/Oxygen/OxCo/Docs/Live_Objects.md)                                         | Teaches the idea by building up to it.                     |
| [OxCo/Docs/ThreadPool.md](../../projects/Oxygen.Engine/src/Oxygen/OxCo/Docs/ThreadPool.md)                                             | Same.                                                      |
| [Serio/README.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/README.md)                                                             | The Serio set shows how a module can explain itself.       |
| [Serio/Docs/architecture.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/architecture.md)                                       | Principles and decisions.                                  |
| [Serio/Docs/async_io.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/async_io.md) ◆                                             | Example to learn from.                                     |
| [Serio/Docs/devices.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/devices.md)                                                 |                                                            |
| [Serio/Docs/extending.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/extending.md)                                             |                                                            |
| [Serio/Docs/integrity.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/integrity.md)                                             |                                                            |
| [Serio/Docs/io_boundary.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/io_boundary.md)                                         |                                                            |
| [Serio/Docs/publication.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/publication.md)                                         |                                                            |
| [Serio/Docs/serialization.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/serialization.md)                                     |                                                            |
| [Serio/Docs/testing.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/testing.md)                                                 |                                                            |
| [Serio/test/README.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/test/README.md)                                                   |                                                            |

## Engine: loop, graphics, Nexus

| Document                                                                                                                                 | First impression                                                                            |
| ---------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------- |
| [Engine/README.md](../../projects/Oxygen.Engine/src/Oxygen/Engine/README.md)                                                             | The thinking on task classes, barriers and snapshots, with an audit list and a build guide. |
| [Engine/Docs/execution_model.md](../../projects/Oxygen.Engine/src/Oxygen/Engine/Docs/execution_model.md)                                 | The same categories, by pattern. Read with the README.                                      |
| [Engine/Docs/phase-summary.md](../../projects/Oxygen.Engine/src/Oxygen/Engine/Docs/phase-summary.md)                                     | The same categories, by phase.                                                              |
| [Graphics/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/README.md)                                                         | Component overview. Its claims need checking against the code.                              |
| [Graphics/Common/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Common/README.md)                                           | What a backend must provide.                                                                |
| [Graphics/Common/render_integration_plan.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Common/render_integration_plan.md)         | Old migration checklist with a few design decisions.                                        |
| [Graphics/Direct3D12/Shaders/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Direct3D12/Shaders/README.md)                   | Layout.                                                                                     |
| [Graphics/Direct3D12/Tools/ShaderBake/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Direct3D12/Tools/ShaderBake/README.md) | Tool guide.                                                                                 |
| [Graphics/External/RenderDoc/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/External/RenderDoc/README.md)                   | Policy.                                                                                     |
| [Graphics/Headless/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Headless/README.md)                                       | Purpose and work planning together.                                                         |
| [Nexus/Docs/design.md](../../projects/Oxygen.Engine/src/Oxygen/Nexus/Docs/design.md) ◆                                                   | States the problem of slot reuse well, compares two strategies. Ends in a checklist.        |
| [Nexus/Docs/slot-retirement.md](../../projects/Oxygen.Engine/src/Oxygen/Nexus/Docs/slot-retirement.md)                                   | Separates retirement from reuse. Marks what is planned.                                     |
| [Vortex/Benchmarks/README.md](../../projects/Oxygen.Engine/src/Oxygen/Vortex/Benchmarks/README.md)                                       | Guide.                                                                                      |
| [Vortex/test/Exposure/README.md](../../projects/Oxygen.Engine/src/Oxygen/Vortex/test/Exposure/README.md)                                 | Guide.                                                                                      |

## Engine: content and data

| Document                                                                                                                       | First impression                                                                             |
| ------------------------------------------------------------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------- |
| [Content/README.md](../../projects/Oxygen.Engine/src/Oxygen/Content/README.md)                                                 | Invariants, a refactoring checklist, open work and a guide.                                  |
| [Content/Docs/overview.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/overview.md)                                   | The conceptual model, with diagrams.                                                         |
| [Content/Docs/truly-async-asset-loader.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/truly-async-asset-loader.md)   | Architecture as shipped.                                                                     |
| [Content/Docs/deps_and_cache.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/deps_and_cache.md)                       | Identities, ownership, release.                                                              |
| [Content/Docs/eviction_and_residency.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/eviction_and_residency.md)       | Requirements. A timeline would help.                                                         |
| [Content/Docs/loose_cooked_content.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/loose_cooked_content.md)           | Published generations, layout and integrity.                                                 |
| [Content/Docs/patch_resolution_contract.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/patch_resolution_contract.md) | Short contract. The licence header shows as text.                                            |
| [Content/Docs/chunking.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/chunking.md)                                   | Pak layout and alignment. Check against the current format.                                  |
| [Content/Docs/virtual_paths.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/virtual_paths.md)                         | Rules, beginning with why.                                                                   |
| [Content/Docs/scenes_and_levels.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/scenes_and_levels.md)                 | Problem and concept. Check against scene composition.                                        |
| [Content/Docs/asset_database_and_ddc.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/asset_database_and_ddc.md)       | An idea for tools. What is built must be said.                                               |
| [Content/Docs/tooling_and_diagnostics.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/tooling_and_diagnostics.md)     | Same.                                                                                        |
| [Content/Tools/UnicodeCodeGen/README.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Tools/UnicodeCodeGen/README.md)       |                                                                                              |
| [Content/Unicode/README.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Unicode/README.md)                                 |                                                                                              |
| [Data/README.md](../../projects/Oxygen.Engine/src/Oxygen/Data/README.md)                                                       | Guide to the module. Its examples need checking.                                             |
| [Data/Docs/physics.md](../../projects/Oxygen.Engine/src/Oxygen/Data/Docs/physics.md) ◆                                         | The mental model of identity and versioning reaches far beyond physics. Status notes inside. |
| [Data/Docs/material_system.md](../../projects/Oxygen.Engine/src/Oxygen/Data/Docs/material_system.md)                           | Focused.                                                                                     |
| [Data/Docs/binary_packing_discipline.md](../../projects/Oxygen.Engine/src/Oxygen/Data/Docs/binary_packing_discipline.md)       | Rules, and one feature's format that may belong elsewhere.                                   |
| [Data/Tools/SceneSchemaCodeGen/README.md](../../projects/Oxygen.Engine/src/Oxygen/Data/Tools/SceneSchemaCodeGen/README.md)     |                                                                                              |

## Engine: cooker

| Document                                                                                                                            | First impression                                                    |
| ----------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------- |
| [Docs/Import/async_import_pipeline_v2.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/async_import_pipeline_v2.md)   | The overview the others hang from.                                  |
| [Docs/Import/async_import_planner.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/async_import_planner.md)           | Focused.                                                            |
| [Docs/Import/async_file_io.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/async_file_io.md)                         | Focused.                                                            |
| [Docs/Import/geometry_work_pipeline_v2.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/geometry_work_pipeline_v2.md) | See content cooking. Three later notes come before the overview.    |
| [Docs/Import/material_work_pipeline_v2.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/material_work_pipeline_v2.md) | See content cooking.                                                |
| [Docs/Import/buffer_work_pipeline_v2.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/buffer_work_pipeline_v2.md)     | See content cooking.                                                |
| [Docs/Import/texture_work_pipeline_v2.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/texture_work_pipeline_v2.md)   | See content cooking. Promises parity with an importer that is gone. |
| [Docs/Import/scene_work_pipeline_v2.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/scene_work_pipeline_v2.md)       | Open items first, then a full design.                               |
| [Docs/Import/scripting_pipelines.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Import/scripting_pipelines.md)             | With the scripting cooking design.                                  |
| [Docs/Pak/paktool_design.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Pak/paktool_design.md)                             | With the pak builder specification.                                 |
| [Docs/Pak/paktool_impl_plan.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/Pak/paktool_impl_plan.md)                       | Plan.                                                               |
| [Tools/Common/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/Common/README.md)                                     |                                                                     |
| [Tools/ImportTool/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/ImportTool/README.md)                             | User guide and manifest reference.                                  |
| [Tools/Inspector/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/Inspector/README.md)                               |                                                                     |
| [Tools/PakDump/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/PakDump/README.md)                                   |                                                                     |
| [Tools/PakTool/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/PakTool/README.md)                                   |                                                                     |
| [test/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/test/README.md)                                                     | One wrong folder name.                                              |

## Engine: input

Checkpoint 1.

| Document                                                                                                           | First impression                                                              |
| ------------------------------------------------------------------------------------------------------------------ | ----------------------------------------------------------------------------- |
| [README.md](../../projects/Oxygen.Engine/src/Oxygen/Input/README.md) ◆                                             | Starts with the questions gameplay asks. Counts nine triggers; there are ten. |
| [Docs/Actions.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Actions.md) ◆                                 | Value, level and edge.                                                        |
| [Docs/Mappings.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Mappings.md) ◆                               | From event to action, drawn.                                                  |
| [Docs/InputSnapshot.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/InputSnapshot.md) ◆                     | Edge against level, precisely.                                                |
| [Docs/Triggers/Pressed.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Pressed.md) ◆               | State and threshold wording to correct.                                       |
| [Docs/Triggers/Released.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Released.md) ◆             | Threshold.                                                                    |
| [Docs/Triggers/Down.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Down.md) ◆                     | Threshold.                                                                    |
| [Docs/Triggers/Hold.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Hold.md) ◆                     |                                                                               |
| [Docs/Triggers/HoldAndRelease.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/HoldAndRelease.md) ◆ |                                                                               |
| [Docs/Triggers/Pulse.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Pulse.md) ◆                   | Says what happens in an overdue frame, and why.                               |
| [Docs/Triggers/Tap.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Tap.md) ◆                       |                                                                               |
| [Docs/Triggers/Chain.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Chain.md) ◆                   |                                                                               |
| [Docs/Triggers/Chord.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Chord.md) ◆                   |                                                                               |
| [Docs/Triggers/Combo.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Combo.md) ◆                   |                                                                               |

## Engine: scene, physics, scripting

| Document                                                                                                                         | First impression                                                                  |
| -------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------- |
| [Scene/Docs/design.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Docs/design.md) ◆                                           | Handles, storage and traversal, under a completion table that aged.               |
| [Scene/Docs/node_name_uniqueness.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Docs/node_name_uniqueness.md)                 | A question, how others answer it, a recommendation. Check whether it was adopted. |
| [Scene/Docs/renderable_component.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Docs/renderable_component.md)                 | Overrides and levels of detail, with 2025 checklists.                             |
| [Scene/Docs/light_component.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Docs/light_component.md)                           | The first sketch of lights.                                                       |
| [Scene/Light/light-deisgn.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Light/light-deisgn.md)                               | The light model and resolved decisions. The file name has a typo.                 |
| [Scene/Environment/README.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Environment/README.md)                               | Who owns what. Its pass order is for the old renderer.                            |
| [Scene/SceneQuery.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/SceneQuery.md)                                               | Guide, internals and reference in one.                                            |
| [Scene/Detail/PathMatcher.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Detail/PathMatcher.md)                               | Design and 2025 status.                                                           |
| [Scene/test/Helpers/README.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/test/Helpers/README.md)                             |                                                                                   |
| [Scene/test/Helpers/README.Factory.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/test/Helpers/README.Factory.md)             |                                                                                   |
| [Physics/AggregateMappingModel.md](../../projects/Oxygen.Engine/src/Oxygen/Physics/AggregateMappingModel.md)                     | Contract for things that are more than one body.                                  |
| [Physics/System/DomainSeparationContract.md](../../projects/Oxygen.Engine/src/Oxygen/Physics/System/DomainSeparationContract.md) | Short contract.                                                                   |
| [Physics/Shape/design.md](../../projects/Oxygen.Engine/src/Oxygen/Physics/Shape/design.md)                                       | Shapes and compatibility. What is built must be said.                             |
| [Physics/Material/design.md](../../projects/Oxygen.Engine/src/Oxygen/Physics/Material/design.md)                                 | A placeholder. You decide.                                                        |
| [Physics/review_report.md](../../projects/Oxygen.Engine/src/Oxygen/Physics/review_report.md)                                     | A review from February.                                                           |
| [PhysicsModule/PhaseContracts.md](../../projects/Oxygen.Engine/src/Oxygen/PhysicsModule/PhaseContracts.md)                       | Who may write what, and when. A timeline would help.                              |
| [Scripting/Bindings/README.md](../../projects/Oxygen.Engine/src/Oxygen/Scripting/Bindings/README.md)                             | Rules for contributors.                                                           |
| [Scripting/Bindings/Packs/Physics/design.md](../../projects/Oxygen.Engine/src/Oxygen/Scripting/Bindings/Packs/Physics/design.md) | Goals, policy and API.                                                            |

## Editor: the top

| Document                                                                                                         | First impression                                                   |
| ---------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| [README.md](../../projects/Oxygen.Editor/design/README.md)                                                       | Says what the editor is meant to be. Gains a reading path.         |
| [ARCHITECTURE.md](../../projects/Oxygen.Editor/ARCHITECTURE.md)                                                  | Ten diagrams. Later decisions were appended as sections 18 and 19. |
| [DESIGN.md](../../projects/Oxygen.Editor/design/DESIGN.md)                                                       | Cross-cutting contracts beside rules for writing designs.          |
| [PRD.md](../../projects/Oxygen.Editor/PRD.md)                                                                    | What the editor is for.                                            |
| [PROJECT-LAYOUT.md](../../projects/Oxygen.Editor/PROJECT_LAYOUT.md)                                              | Three questions decide where code goes. Very good.                 |
| [PLAN.md](../../projects/Oxygen.Editor/plan/PLAN.md)                                                             | Plan.                                                              |
| [IMPLEMENTATION_STATUS.md](../../projects/Oxygen.Editor/plan/IMPLEMENTATION_STATUS.md)                           | Ledger.                                                            |
| [lld/README.md](../../projects/Oxygen.Editor/design/README.md)                                                   | Index, and the home of the fifteen sections. Checkpoint 4.         |
| [ui/PROPERTY_EDITING.md](../../projects/Oxygen.Editor/design/scenes/property-editing.md)                         | How numbers are edited. Behaviour, with verification notes.        |
| [ui/instance-overrides-inspector.md](../../projects/Oxygen.Editor/design/scenes/instance-overrides-inspector.md) | Scenarios and mockups.                                             |
| [ui/PROGRESS.md](../../projects/Oxygen.Editor/plan/numeric-editing-progress.md)                                  | Progress notes.                                                    |

## Editor: the application

| Document                                                                                                             | First impression                                                                             |
| -------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| [editor-module-architecture.md](../../projects/Oxygen.Editor/design/application/editor-module-architecture.md)       | Which modules exist and why logic may not live in UI.                                        |
| [editor-shell.md](../../projects/Oxygen.Editor/design/application/editor-shell.md)                                   | One rule carries it: features never touch windowing. The workbench deserves a picture first. |
| [scope-topology.md](../../projects/Oxygen.Editor/design/application/scope-topology.md)                               | Lifetimes of services. Has diagrams; needs its situation.                                    |
| [project-workspace-shell.md](../../projects/Oxygen.Editor/design/application/project-workspace-shell.md)             | From the project explorer to a workspace. Written for ED-M01.                                |
| [project-services.md](../../projects/Oxygen.Editor/design/application/project-services.md)                           | Project facts and policy.                                                                    |
| [project-layout-and-templates.md](../../projects/Oxygen.Editor/design/application/project-layout-and-templates.md)   | The on-disk layout and mounts.                                                               |
| [settings-architecture.md](../../projects/Oxygen.Editor/design/application/settings-architecture.md)                 | Where each setting lives.                                                                    |
| [diagnostics-operation-results.md](../../projects/Oxygen.Editor/design/application/diagnostics-operation-results.md) | What the user learns when something fails. Begin there.                                      |
| [workspace-title-bar.md](../../projects/Oxygen.Editor/design/application/workspace-title-bar.md)                     | Scenarios and mockups. Outside the template, and better for it.                              |
| [application-density.md](../../projects/Oxygen.Editor/design/application/application-density.md)                     | Designed, not built.                                                                         |

## Editor: documents and history

Four designs share this subject; their boundaries are stated, but a newcomer
needs the path between them.

| Document                                                                                             | First impression                                            |
| ---------------------------------------------------------------------------------------------------- | ----------------------------------------------------------- |
| [documents-and-commands.md](../../projects/Oxygen.Editor/design/documents/documents-and-commands.md) | The ED-M03 foundation. Later designs took over parts of it. |
| [editor-documents.md](../../projects/Oxygen.Editor/design/documents/editor-documents.md)             | One owner, one history, and how saving meets cooking.       |
| [document-kinds.md](../../projects/Oxygen.Editor/design/documents/document-kinds.md)                 | What every document has in common.                          |
| [document-identity.md](../../projects/Oxygen.Editor/design/documents/document-identity.md)           | One identity, one tab, one registry.                        |
| [history-panel.md](../../projects/Oxygen.Editor/design/documents/history-panel.md)                   | Scenarios first.                                            |

## Editor: scenes

| Document                                                                                        | First impression                                                                |
| ----------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------- |
| [scene-instances.md](../../projects/Oxygen.Editor/design/scenes/scene-instances.md) ◆           | One of the best. The engine half goes home to the engine, whole. Checkpoint 5.  |
| [scene-authoring-model.md](../../projects/Oxygen.Editor/design/scenes/scene-authoring-model.md) | What a scene is to its author.                                                  |
| [scenes-module.md](../../projects/Oxygen.Editor/design/scenes/scenes-module.md)                 | The module.                                                                     |
| [scene-edits.md](../../projects/Oxygen.Editor/design/scenes/scene-edits.md)                     | Every change is an edit record. A worked edit from click to undo would open it. |
| [scene-explorer.md](../../projects/Oxygen.Editor/design/scenes/scene-explorer.md)               | ED-M03. The code contradicts it on deleting folders.                            |
| [property-inspector.md](../../projects/Oxygen.Editor/design/scenes/property-inspector.md)       | Field contracts per component.                                                  |
| [property-pipeline.md](../../projects/Oxygen.Editor/design/scenes/property-pipeline.md)         | The path of one value. Tell it as one value's journey.                          |
| [environment-authoring.md](../../projects/Oxygen.Editor/design/scenes/environment-authoring.md) | Fields, defaults and their effect.                                              |
| [viewport-and-tools.md](../../projects/Oxygen.Editor/design/scenes/viewport-and-tools.md) ◆     | Checkpoint 4.                                                                   |

## Editor: engine and preview

| Document                                                                                                         | First impression                                                                       |
| ---------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| [runtime-integration.md](../../projects/Oxygen.Editor/design/preview/runtime-integration.md)                     | Lifecycle, surfaces, views, threads, with an ED-M02 baseline and additions at the end. |
| [live-engine-sync.md](../../projects/Oxygen.Editor/design/preview/live-engine-sync.md)                           | How edits reach the engine. Read with live preview.                                    |
| [live-preview.md](../../projects/Oxygen.Editor/design/preview/live-preview.md)                                   | The preview session, the scene's preview and Play.                                     |
| [standalone-runtime-validation.md](../../projects/Oxygen.Editor/design/preview/standalone-runtime-validation.md) | Retired from V0.1, deferred. Its thinking on evidence stays.                           |

## Editor: assets and content

| Document                                                                                                            | First impression                                                                            |
| ------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------- |
| [asset-identity.md](../../projects/Oxygen.Editor/design/assets/asset-identity.md) ◆                                 | Starts with the user's questions and a diagram. Little to do.                               |
| [asset-primitives.md](../../projects/Oxygen.Editor/design/assets/asset-primitives.md)                               | Overlaps identity and the assets module. Read the three together.                           |
| [assets-module.md](../../projects/Oxygen.Editor/design/assets/assets-module.md)                                     | One question it answers for every feature; it says so.                                      |
| [asset-family-modules.md](../../projects/Oxygen.Editor/design/assets/asset-family-modules.md)                       | Why each family has one owner.                                                              |
| [content-explorer-asset-identity.md](../../projects/Oxygen.Editor/design/assets/content-explorer-asset-identity.md) | The explorer's experience, written for ED-M06.                                              |
| [content-cooking-workflows.md](../../projects/Oxygen.Editor/design/assets/content-cooking-workflows.md)             | One asset before and after cooking.                                                         |
| [content-pipeline.md](../../projects/Oxygen.Editor/design/assets/content-pipeline.md) ◆                             | Twenty-four sections: cooking, publication, workers, surfaces, analysis, input. No picture. |
| [cooking-panel.md](../../projects/Oxygen.Editor/design/assets/cooking-panel.md)                                     | What the user follows.                                                                      |

## Editor: asset editors

| Document                                                                                     | First impression                                                               |
| -------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------ |
| [material-editor.md](../../projects/Oxygen.Editor/design/asset-editors/material-editor.md)   | Save, preview and history rules were added around it.                          |
| [model-editor.md](../../projects/Oxygen.Editor/design/asset-editors/model-editor.md)         | Purpose, scenarios, decisions.                                                 |
| [texture-editor.md](../../projects/Oxygen.Editor/design/asset-editors/texture-editor.md)     | Scenarios, decisions, mockups.                                                 |
| [input-authoring.md](../../projects/Oxygen.Editor/design/asset-editors/input-authoring.md)   | Sources as containers. Mentions of the linked action need your chord decision. |
| [script-authoring.md](../../projects/Oxygen.Editor/design/asset-editors/script-authoring.md) | Scenarios first.                                                               |

## Editor: plans

Untouched. Several hold decisions or explanations that must reach a design
before anyone considers removing them.

| Document                                                                                                                                                     | First impression                                      |
| ------------------------------------------------------------------------------------------------------------------------------------------------------------ | ----------------------------------------------------- |
| [README.md](../../projects/Oxygen.Editor/plan/README.md)                                                                                                     |                                                       |
| [v01-recovery-plan.md](../../projects/Oxygen.Editor/plan/v01-recovery-plan.md)                                                                               | Live. The order of work.                              |
| [ED-M01-project-browser-workspace-activation.md](../../projects/Oxygen.Editor/plan/ED-M01-project-browser-workspace-activation.md)                           |                                                       |
| [ED-M02-live-viewport-stabilization.md](../../projects/Oxygen.Editor/plan/ED-M02-live-viewport-stabilization.md)                                             |                                                       |
| [ED-M03-authoring-foundation.md](../../projects/Oxygen.Editor/plan/ED-M03-authoring-foundation.md)                                                           |                                                       |
| [ED-M04-scene-editing-ux-component-inspectors.md](../../projects/Oxygen.Editor/plan/ED-M04-scene-editing-ux-component-inspectors.md)                         |                                                       |
| [ED-M05-scalar-material-authoring.md](../../projects/Oxygen.Editor/plan/ED-M05-scalar-material-authoring.md)                                                 |                                                       |
| [ED-M06-asset-identity-content-browser.md](../../projects/Oxygen.Editor/plan/ED-M06-asset-identity-content-browser.md)                                       |                                                       |
| [ED-M06A-game-project-layout-and-template-standardization.md](../../projects/Oxygen.Editor/plan/ED-M06A-game-project-layout-and-template-standardization.md) |                                                       |
| [ED-M07-content-pipeline-and-cooking.md](../../projects/Oxygen.Editor/plan/ED-M07-content-pipeline-and-cooking.md)                                           |                                                       |
| [ED-M07A-authoring-integrity-and-runtime-convergence.md](../../projects/Oxygen.Editor/plan/ED-M07A-authoring-integrity-and-runtime-convergence.md)           |                                                       |
| [ED-M07B-safe-content-publication-and-compatibility.md](../../projects/Oxygen.Editor/plan/ED-M07B-safe-content-publication-and-compatibility.md)             |                                                       |
| [ED-M08-runtime-parity-and-standalone-validation.md](../../projects/Oxygen.Editor/plan/ED-M08-runtime-parity-and-standalone-validation.md)                   | Live.                                                 |
| [ED-M08.F1-descriptor-local-references.md](../../projects/Oxygen.Editor/plan/ED-M08.F1-descriptor-local-references.md)                                       |                                                       |
| [ED-M09-v01-gaps-and-blocking-issues.md](../../projects/Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md)                                           | Live.                                                 |
| [ED-M09.14-scene-instances.md](../../projects/Oxygen.Editor/plan/ED-M09.14-scene-instances.md)                                                               |                                                       |
| [ED-M10-input-authoring.md](../../projects/Oxygen.Editor/plan/ED-M10-input-authoring.md)                                                                     |                                                       |
| [ED-M10A-workspace-chrome-history-textures.md](../../projects/Oxygen.Editor/plan/ED-M10A-workspace-chrome-history-textures.md)                               |                                                       |
| [ED-M11-v01-release-qualification.md](../../projects/Oxygen.Editor/plan/ED-M11-v01-release-qualification.md)                                                 | Live.                                                 |
| [asset-identity-debt-elimination.md](../../projects/Oxygen.Editor/plan/asset-identity-debt-elimination.md)                                                   |                                                       |
| [inspector-refactoring.md](../../projects/Oxygen.Editor/plan/inspector-refactoring.md)                                                                       | Holds the visual and interaction contract.            |
| [issue-003-runtime-shutdown.md](../../projects/Oxygen.Editor/plan/issue-003-runtime-shutdown.md)                                                             | Explains when an exception helps a caller.            |
| [issue-004-save-revisions.md](../../projects/Oxygen.Editor/plan/issue-004-save-revisions.md)                                                                 |                                                       |
| [issue-005-asset-request-generations.md](../../projects/Oxygen.Editor/plan/issue-005-asset-request-generations.md)                                           |                                                       |
| [scene-explorer-dynamictree-design.md](../../projects/Oxygen.Editor/plan/scene-explorer-dynamictree-design.md)                                               | A 2,000-line design of the explorer, filed as a plan. |

## Editor: beside the code

| Document                                                                                                                                                      | First impression                                                                      |
| ------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| [Oxygen.Editor.Interop/design/editor-module-refactor-architecture.md](../../projects/Oxygen.Editor.Interop/design/editor-module-refactor-architecture.md) ◆   | Views, surfaces and lifecycle. Check what still stands.                               |
| [Oxygen.Editor.Interop/design/editor-module-refactor-flows.md](../../projects/Oxygen.Editor.Interop/design/editor-module-refactor-flows.md) ◆                 | Thirteen diagrams of it at work.                                                      |
| [Oxygen.Editor.Interop/design/editor-module-refactor-api.md](../../projects/Oxygen.Editor.Interop/design/editor-module-refactor-api.md) ◆                     |                                                                                       |
| [Oxygen.Editor.Interop/design/editor-module-refactor-extensibility.md](../../projects/Oxygen.Editor.Interop/design/editor-module-refactor-extensibility.md) ◆ |                                                                                       |
| [Oxygen.Editor.Interop/design/editor-module-refactor-tasks.md](../../projects/Oxygen.Editor.Interop/design/editor-module-refactor-tasks.md) ◆                 |                                                                                       |
| [Oxygen.Editor.Interop/docs/InputAccumulator.md](../../projects/Oxygen.Editor.Interop/docs/InputAccumulator.md)                                               |                                                                                       |
| [Oxygen.Editor.ContentExplorer/docs/content-folders-ui.md](../../projects/Oxygen.Editor.ContentExplorer/docs/content-folders-ui.md)                           | The folders pane and its refactoring tasks.                                           |
| [Oxygen.Editor.ContentExplorer/docs/import-ui.md](../../projects/Oxygen.Editor.ContentExplorer/docs/import-ui.md)                                             | The import dialog as a state machine. Check it against the texture and model editors. |
| [Oxygen.Editor.Data/docs/settings-management.md](../../projects/Oxygen.Editor.Data/docs/settings-management.md)                                               |                                                                                       |
| [Oxygen.Editor.Data/docs/batching.md](../../projects/Oxygen.Editor.Data/docs/batching.md)                                                                     |                                                                                       |
| [Oxygen.Editor.Data/docs/data-model.md](../../projects/Oxygen.Editor.Data/docs/data-model.md)                                                                 |                                                                                       |
| [Oxygen.Editor.Data/docs/db-maintenance.md](../../projects/Oxygen.Editor.Data/docs/db-maintenance.md)                                                         |                                                                                       |
| [Oxygen.Editor.Data/docs/source-generator.md](../../projects/Oxygen.Editor.Data/docs/source-generator.md)                                                     |                                                                                       |
