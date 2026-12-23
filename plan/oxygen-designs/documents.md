# The documents we have

Last updated: 2026-12-22

Part of [better designs for Oxygen](README.md). This is the list of what exists,
grouped by subject, so that each set of documents can be worked on its own. **It
decides nothing.** What happens to a document is proposed after I have read it
whole, with the rest of its set and its code.

The notes are first impressions. Documents marked ◆ I read in depth, though not
always to the last line. For the others I read the opening and the structure.

Not listed one by one: the 103 records under
[Vortex milestones](../../projects/Oxygen.Engine/plan), and the short READMEs of
the editor modules, examples and tools, which are read with their subject. The
other DroidNet projects are not part of this job.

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

| Document                                                                                    | First impression                                                                                                    |
| ------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------- |
| [README.md](../../projects/Oxygen.Engine/design/vortex/README.md)                           | Starts from the reader's question. The model for the engine's front page.                                           |
| [architecture.md](../../projects/Oxygen.Engine/design/vortex/architecture.md) ◆             | Drivers, axioms, context diagrams. Long because the subject is. Its status still says initial baseline.             |
| [stages-and-services.md](../../projects/Oxygen.Engine/design/vortex/stages-and-services.md) | Cross-cutting decisions beside a map of the other designs. Check it against ARCHITECTURE for repeated explanations. |
| [requirements.md](../../projects/Oxygen.Engine/design/vortex/requirements.md)               | What the renderer is for.                                                                                           |
| [file-placement.md](../../projects/Oxygen.Engine/design/vortex/file-placement.md)           | Placement rules with a decision flowchart.                                                                          |
| [Roadmap](../../projects/Oxygen.Engine/ROADMAP.md#-vortex)                                  | Plan. Belongs to the engine.                                                                                        |
| [STATUS.md](../../projects/Oxygen.Engine/ROADMAP.md#-vortex)                                | Generated from the milestones.                                                                                      |
| [lld/README.md](../../projects/Oxygen.Engine/design/vortex/README.md)                       | Index. Could follow a frame, or a reader's question.                                                                |

## Engine: Vortex, scene and views

How a frame is prepared and which views it renders.

| Document                                                                                                          | First impression                                                                                                          |
| ----------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| [multi-view-composition.md](../../projects/Oxygen.Engine/design/vortex/multi-view-composition.md) ◆               | Strong scenario, the comparison with Unreal, view state owned by its producer. M06A slices and acceptance run through it. |
| [scene-renderer-shell.md](../../projects/Oxygen.Engine/design/vortex/scene-renderer-shell.md)                     | Began as a phase 2 contract and grew. Separate what the shell is from how it was delivered.                               |
| [scene-preparation.md](../../projects/Oxygen.Engine/design/vortex/scene-preparation.md)                           | The contract from scene to prepared frame, named after the refactor that produced it.                                     |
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
| [virtual-shadow-maps.md](../../projects/Oxygen.Engine/design/proposals/virtual-shadow-maps/README.md)       | Decided, not built.                                                                                                                                      |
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

| Document                                                                                                  | First impression                                                                 |
| --------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------- |
| [bindless-resources.md](../../projects/Oxygen.Engine/design/vortex/bindless-resources.md) ◆               | One of the best. A few references to the old renderer to correct.                |
| [bindless-rendering.md](../../projects/Oxygen.Engine/design/vortex/bindless-rendering.md)                 | The renderer's use of bindless. Read beside the architecture and against Vortex. |
| [physically-based-rendering.md](../../projects/Oxygen.Engine/design/vortex/physically-based-rendering.md) | The mathematics everything else relies on. Needs a way in for non-specialists.   |
| [lightbench.md](../../projects/Oxygen.Engine/Examples/LightBench/Docs/lightbench.md)                      | What the reference scene must show.                                              |
| [post-process-panel.md](../../projects/Oxygen.Engine/Examples/DemoShell/Docs/post-process-panel.md)       | Short. Belongs to the DemoShell's subject.                                       |

## Engine: the modular renderer

The renderer before Vortex. Its split into capability families and its harnesses
need comparing with what Vortex took.

| Document | First impression |
| -------- | ---------------- |

## Engine: multiple views, first design

The principles are the shortest statement anywhere of how Oxygen thinks about
views.

| Document | First impression |
| -------- | ---------------- |

## Engine: shadows, first design

| Document                                                                                                 | First impression                                                                                        |
| -------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| [cascaded-shadow-maps.md](../../projects/Oxygen.Engine/design/vortex/replaced/cascaded-shadow-maps.md) ◆ | Teaches cascades, sample distribution maps and caster culling. Its ideas live on in the shadow service. |

## Engine: content cooking

Four subjects are explained twice, here and beside the code. Both texts of each
pair are read together.

| Document                                                                                                         | First impression                                                 |
| ---------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------- |
| [design/cooking/geometry.md](../../projects/Oxygen.Engine/design/cooking/geometry.md)                            | How a described geometry is cooked.                              |
| [design/cooking/materials.md](../../projects/Oxygen.Engine/design/cooking/materials.md)                          | How materials are cooked.                                        |
| [design/cooking/buffers.md](../../projects/Oxygen.Engine/design/cooking/buffers.md)                              | How bytes become buffers.                                        |
| [design/cooking/textures.md](../../projects/Oxygen.Engine/design/cooking/textures.md)                            | How an image becomes a texture.                                  |
| [design/cooking/input.md](../../projects/Oxygen.Engine/design/cooking/input.md)                                  | How input is cooked.                                             |
| [design/cooking/physics.md](../../projects/Oxygen.Engine/design/cooking/physics.md)                              | How physics files are cooked.                                    |
| [shaderbake.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Direct3D12/Tools/ShaderBake/Docs/shaderbake.md) | Problem, terms, contracts. Check it against the tool's README.   |
| [pak-v7-animation-format-specification.md](../../projects/Oxygen.Engine/design/proposals/animation/README.md)    | Specified for animation. What is built must be checked and said. |
| [design/physics/physics-scene.md](../../projects/Oxygen.Engine/design/physics/physics-scene.md)                  | What the physics of a scene is.                                  |
| [pak-format-evolution-ideas.md](../../projects/Oxygen.Engine/design/proposals/pak-format-ideas/README.md)        | Ideas, none built, and it says so. Belongs with proposals.       |

## Engine: running a scene

| Document                                                                                                                  | First impression                                                                             |
| ------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| [runtime/scene-composition.md](../../projects/Oxygen.Engine/design/runtime/scene-composition.md)                          | How scenes in scenes become one.                                                             |
| [runtime/scene-instantiation.md](../../projects/Oxygen.Engine/design/runtime/scene-instantiation.md)                      | How a loaded scene becomes one that runs.                                                    |
| [runtime/live-instances.md](../../projects/Oxygen.Engine/design/runtime/live-instances.md)                                | How an instance is changed while the scene runs.                                             |
| [runtime/player.md](../../projects/Oxygen.Engine/design/runtime/player.md)                                                | The player: launch, behavior, events. Read it with the host.                                 |
| [runtime-core/runtime-host.md](../../projects/Oxygen.Engine/design/runtime/runtime-host.md) ◆                             | Host, play sessions, debug UI and player, with a review log and a build diary in the header. |
| [runtime-core/commands-and-remote-control.md](../../projects/Oxygen.Engine/design/runtime/commands-and-remote-control.md) | One idea, stated in a sentence: every interaction is a command.                              |
| [engine/README.md](../../projects/Oxygen.Engine/design/engine/README.md)                                                  | What the core is for, and where each design is.                                              |
| [engine/coroutines.md](../../projects/Oxygen.Engine/design/engine/coroutines.md)                                          | Why everything that takes time is a coroutine.                                               |
| [engine/frame.md](../../projects/Oxygen.Engine/design/engine/frame.md)                                                    | What happens in a frame, and in which order.                                                 |
| [engine/modules.md](../../projects/Oxygen.Engine/design/engine/modules.md)                                                | How a part joins the engine, and how it leaves.                                              |
| [engine/execution-model.md](../../projects/Oxygen.Engine/design/engine/execution-model.md)                                | What runs on other threads, and what waits for what.                                         |
| [engine/time.md](../../projects/Oxygen.Engine/design/engine/time.md)                                                      | Equal steps, long frames, and the clocks.                                                    |
| [engine/pause-and-sessions.md](../../projects/Oxygen.Engine/design/engine/pause-and-sessions.md)                          | Pause, single steps and play sessions.                                                       |
| [engine/start-and-stop.md](../../projects/Oxygen.Engine/design/engine/start-and-stop.md)                                  | The way up and the way down.                                                                 |
| [scripting/README.md](../../projects/Oxygen.Engine/design/scripting/README.md)                                            | What scripts are for, and where each design is.                                              |
| [scripting/script-instances.md](../../projects/Oxygen.Engine/design/scripting/script-instances.md)                        | What a script may do, and when it is called.                                                 |
| [scripting/script-parameters.md](../../projects/Oxygen.Engine/design/scripting/script-parameters.md)                      | What can be set on a script. Holds the comparison with other engines.                        |
| [scripting/starting-scripts.md](../../projects/Oxygen.Engine/design/scripting/starting-scripts.md)                        | How the scripts of a scene get ready.                                                        |
| [scripting/reloading-scripts.md](../../projects/Oxygen.Engine/design/scripting/reloading-scripts.md)                      | How a saved file reaches the game.                                                           |
| [scripting/checking-scripts.md](../../projects/Oxygen.Engine/design/scripting/checking-scripts.md)                        | How a mistake is found before the script runs.                                               |
| [scripting/script-diagnostics.md](../../projects/Oxygen.Engine/design/scripting/script-diagnostics.md)                    | Starts with what the user sees.                                                              |
| [scripting/script-api.md](../../projects/Oxygen.Engine/design/scripting/script-api.md)                                    | What all functions for scripts have in common.                                               |
| [scripting/script-events.md](../../projects/Oxygen.Engine/design/scripting/script-events.md)                              | How scripts tell each other something, and how they hear the keys.                           |
| [scripting/scene-scripting-api.md](../../projects/Oxygen.Engine/design/scripting/scene-scripting-api.md)                  | What a script can do with nodes and the sky.                                                 |
| [scripting/content-scripting-api.md](../../projects/Oxygen.Engine/design/scripting/content-scripting-api.md)              | What a script can do with materials and geometry.                                            |
| [profiling/profiling-scopes.md](../../projects/Oxygen.Engine/design/profiling/profiling-scopes.md)                        | Clear system context and diagrams.                                                           |
| [profiling/gpu-timing.md](../../projects/Oxygen.Engine/design/profiling/gpu-timing.md)                                    | Clear. Check it against the GPU work summary.                                                |
| [profiling/adding-profiling-scopes.md](../../projects/Oxygen.Engine/design/profiling/adding-profiling-scopes.md)          | A guide that begins with a mental model.                                                     |

## Engine: proposals

| Document                                                                                                                               | First impression                                                                      |
| -------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| [virtual-geometry/README.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/README.md) ◆                               | Example to learn from.                                                                |
| [virtual-geometry/geometry-compilation.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-compilation.md)     | Part of it.                                                                           |
| [virtual-geometry/geometry-format.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-format.md)               | Part of it.                                                                           |
| [virtual-geometry/geometry-rendering.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-rendering.md)         | Part of it.                                                                           |
| [virtual-geometry/geometry-resources.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-resources.md)         | Part of it.                                                                           |
| [virtual-geometry/geometry-selection.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-selection.md)         | Part of it.                                                                           |
| [virtual-geometry/geometry-streaming.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/geometry-streaming.md)         | Part of it.                                                                           |
| [virtual-geometry/page-residency.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/page-residency.md)                 | Part of it.                                                                           |
| [virtual-geometry/paged-resource-backing.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/paged-resource-backing.md) | Part of it.                                                                           |
| [virtual-geometry/references.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/references.md)                         | Part of it. Good practice: says what a reference proves.                              |
| [virtual-geometry/terrain.md](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/terrain.md)                               | Part of it.                                                                           |
| [pak-compression/README.md](../../projects/Oxygen.Engine/design/proposals/pak-compression/README.md)                                   | Open proposal.                                                                        |
| [pak-signing/README.md](../../projects/Oxygen.Engine/design/proposals/pak-signing/README.md)                                           | Open proposal.                                                                        |
| [vortex-direct-upload/README.md](../../projects/Oxygen.Engine/design/proposals/vortex-direct-upload/README.md)                         | Open proposal. Mentions an alignment bug to check.                                    |
| [portable-references/README.md](../../projects/Oxygen.Engine/design/content/portable-references/README.md)                             | In progress. Opens with a studio and its needs. Example to learn from.                |
| [portable-references/reference-resolution.md](../../projects/Oxygen.Engine/design/content/portable-references/reference-resolution.md) | In progress. Covers engine and editor; the boundary needs a decision at checkpoint 5. |
| [portable-references/plan.md](../../projects/Oxygen.Editor/plan/SH-01-portable-references.md)                                          | Live plan. Not touched while the work runs.                                           |
| [source-mounts/README.md](../../projects/Oxygen.Engine/design/content/source-mounts.md)                                                | Built. Becomes the design, scenarios included.                                        |
| [cooked-sources/README.md](../../projects/Oxygen.Engine/design/cooking/cooked-sources/README.md)                                       | Built. Becomes the design.                                                            |
| [cooked-sources/root-publication.md](../../projects/Oxygen.Engine/design/cooking/cooked-sources/root-publication.md)                   | Built. A protocol told through its readers and writers.                               |
| [cooked-content-builders/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Docs/cooked-content-builders.md)                    | Built. Becomes the design of the test builders.                                       |
| [examples-project/README.md](../../projects/Oxygen.Engine/Examples/Docs/examples-project.md)                                           | Built. Already says which section describes the past.                                 |

## Engine: base modules

Beside their code, and staying there.

| Document                                                                                                                               | First impression                                           |
| -------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------- |
| [Base/Docs/filesystem.md](../../projects/Oxygen.Engine/src/Oxygen/Base/Docs/filesystem.md)                                             | Short.                                                     |
| [Base/Docs/hashing.md](../../projects/Oxygen.Engine/src/Oxygen/Base/Docs/hashing.md)                                                   | Short.                                                     |
| [Base/Docs/logging.md](../../projects/Oxygen.Engine/src/Oxygen/Base/Docs/logging.md)                                                   | Guide.                                                     |
| [Base/Docs/state-machine.md](../../projects/Oxygen.Engine/src/Oxygen/Base/Docs/state-machine.md)                                       | Guide with examples.                                       |
| [Clap/README.md](../../projects/Oxygen.Engine/src/Oxygen/Clap/README.md)                                                               | Guide.                                                     |
| [Commands/README.md](../../projects/Oxygen.Engine/src/Oxygen/Commands/README.md)                                                       | Points to its design.                                      |
| [Control/README.md](../../projects/Oxygen.Engine/src/Oxygen/Control/README.md)                                                         | Points to its design.                                      |
| [Console/README.md](../../projects/Oxygen.Engine/src/Oxygen/Console/README.md)                                                         | Goals, model, policy.                                      |
| [Composition/README.md](../../projects/Oxygen.Engine/src/Oxygen/Composition/README.md)                                                 | Status first, then a good account of hybrid storage.       |
| [Composition/truly-global-objects.md](../../projects/Oxygen.Engine/src/Oxygen/Composition/Docs/truly-global-objects.md)                | A real problem, then its solution.                         |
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
| [OxCo/Docs/async-io.md](../../projects/Oxygen.Engine/src/Oxygen/OxCo/Docs/async-io.md) ◆                                               | Clear, with decisions.                                     |
| [OxCo/Docs/live-objects.md](../../projects/Oxygen.Engine/src/Oxygen/OxCo/Docs/live-objects.md)                                         | Teaches the idea by building up to it.                     |
| [OxCo/Docs/thread-pool.md](../../projects/Oxygen.Engine/src/Oxygen/OxCo/Docs/thread-pool.md)                                           | Same.                                                      |
| [Serio/README.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/README.md)                                                             | The Serio set shows how a module can explain itself.       |
| [Serio/Docs/architecture.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/architecture.md)                                       | Principles and decisions.                                  |
| [Serio/Docs/async-io.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/async-io.md) ◆                                             | Example to learn from.                                     |
| [Serio/Docs/devices.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/devices.md)                                                 |                                                            |
| [Serio/Docs/extending.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/extending.md)                                             |                                                            |
| [Serio/Docs/integrity.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/integrity.md)                                             |                                                            |
| [Serio/Docs/io-boundary.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/io-boundary.md)                                         |                                                            |
| [Serio/Docs/publication.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/publication.md)                                         |                                                            |
| [Serio/Docs/serialization.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/serialization.md)                                     |                                                            |
| [Serio/Docs/testing.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/testing.md)                                                 |                                                            |
| [Serio/test/README.md](../../projects/Oxygen.Engine/src/Oxygen/Serio/test/README.md)                                                   |                                                            |

## Engine: loop, graphics, Nexus

| Document                                                                                                                                 | First impression                                                                     |
| ---------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------ |
| [Engine/README.md](../../projects/Oxygen.Engine/src/Oxygen/Engine/README.md)                                                             | How to write a module, and where the designs are.                                    |
| [Graphics/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/README.md)                                                         | Component overview. Its claims need checking against the code.                       |
| [Graphics/Common/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Common/README.md)                                           | What a backend must provide.                                                         |
| [Graphics/Direct3D12/Shaders/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Direct3D12/Shaders/README.md)                   | Layout.                                                                              |
| [Graphics/Direct3D12/Tools/ShaderBake/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Direct3D12/Tools/ShaderBake/README.md) | Tool guide.                                                                          |
| [Graphics/External/RenderDoc/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/External/RenderDoc/README.md)                   | Policy.                                                                              |
| [Graphics/Headless/README.md](../../projects/Oxygen.Engine/src/Oxygen/Graphics/Headless/README.md)                                       | Purpose and work planning together.                                                  |
| [Nexus/Docs/bindless-slot-reuse.md](../../projects/Oxygen.Engine/src/Oxygen/Nexus/Docs/bindless-slot-reuse.md) ◆                         | States the problem of slot reuse well, compares two strategies. Ends in a checklist. |
| [Nexus/Docs/slot-retirement.md](../../projects/Oxygen.Engine/src/Oxygen/Nexus/Docs/slot-retirement.md)                                   | Separates retirement from reuse. Marks what is planned.                              |
| [Vortex/Benchmarks/README.md](../../projects/Oxygen.Engine/src/Oxygen/Vortex/Benchmarks/README.md)                                       | Guide.                                                                               |
| [Vortex/test/Exposure/README.md](../../projects/Oxygen.Engine/src/Oxygen/Vortex/test/Exposure/README.md)                                 | Guide.                                                                               |

## Engine: content and data

| Document                                                                                                                                 | First impression                                                                             |
| ---------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| [Content/README.md](../../projects/Oxygen.Engine/src/Oxygen/Content/README.md)                                                           | Invariants, a refactoring checklist, open work and a guide.                                  |
| [Content/Docs/content-model.md](../../projects/Oxygen.Engine/design/content/content-model.md)                                            | The conceptual model, with diagrams.                                                         |
| [design/content/asset-loader.md](../../projects/Oxygen.Engine/design/content/asset-loader.md)                                            | Architecture as shipped.                                                                     |
| [Content/Docs/identity-ownership-and-caching.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/identity-ownership-and-caching.md) | Identities, ownership, release.                                                              |
| [Content/Docs/eviction-and-residency.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Docs/eviction-and-residency.md)                 | Requirements. A timeline would help.                                                         |
| [Content/Docs/loose-cooked-content.md](../../projects/Oxygen.Engine/design/content/loose-cooked-content.md)                              | Published generations, layout and integrity.                                                 |
| [Content/Docs/patch-resolution.md](../../projects/Oxygen.Engine/design/content/patch-resolution.md)                                      | Short contract. The licence header shows as text.                                            |
| [Content/Docs/pak-format.md](../../projects/Oxygen.Engine/design/content/pak-format.md)                                                  | Pak layout and alignment. Check against the current format.                                  |
| [Content/Docs/virtual-paths.md](../../projects/Oxygen.Engine/design/content/virtual-paths.md)                                            | Rules, beginning with why.                                                                   |
| [design/content/scene-asset.md](../../projects/Oxygen.Engine/design/content/scene-asset.md)                                              | Problem and concept. Check against scene composition.                                        |
| [design/content/script-asset.md](../../projects/Oxygen.Engine/design/content/script-asset.md)                                            | What a cooked script is.                                                                     |
| [Content/Docs/asset_database_and_ddc.md](../../projects/Oxygen.Engine/design/proposals/asset-database-and-derived-data/README.md)        | An idea for tools. What is built must be said.                                               |
| [Content/Docs/tooling_and_diagnostics.md](../../projects/Oxygen.Engine/design/proposals/content-tooling-and-diagnostics/README.md)       | Same.                                                                                        |
| [Content/Tools/UnicodeCodeGen/README.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Tools/UnicodeCodeGen/README.md)                 |                                                                                              |
| [Content/Unicode/README.md](../../projects/Oxygen.Engine/src/Oxygen/Content/Unicode/README.md)                                           |                                                                                              |
| [Data/README.md](../../projects/Oxygen.Engine/src/Oxygen/Data/README.md)                                                                 | Guide to the module. Its examples need checking.                                             |
| [design/physics/physics-authoring.md](../../projects/Oxygen.Engine/design/physics/physics-authoring.md) ◆                                | The mental model of identity and versioning reaches far beyond physics. Status notes inside. |
| [design/content/material-asset.md](../../projects/Oxygen.Engine/design/content/material-asset.md)                                        | Focused.                                                                                     |
| [design/content/buffer.md](../../projects/Oxygen.Engine/design/content/buffer.md)                                                        | What a cooked buffer is.                                                                     |
| [design/content/geometry-asset.md](../../projects/Oxygen.Engine/design/content/geometry-asset.md)                                        | What a cooked geometry is.                                                                   |
| [design/content/input-assets.md](../../projects/Oxygen.Engine/design/content/input-assets.md)                                            | What cooked input is.                                                                        |
| [design/content/texture.md](../../projects/Oxygen.Engine/design/content/texture.md)                                                      | What a cooked texture is.                                                                    |
| [design/content/binary-packing.md](../../projects/Oxygen.Engine/design/content/binary-packing.md)                                        | Rules, and one feature's format that may belong elsewhere.                                   |
| [Data/Tools/SceneSchemaCodeGen/README.md](../../projects/Oxygen.Engine/src/Oxygen/Data/Tools/SceneSchemaCodeGen/README.md)               |                                                                                              |

## Engine: cooker

| Document                                                                                                                                  | First impression                                    |
| ----------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------- |
| [design/cooking/README.md](../../projects/Oxygen.Engine/design/cooking/README.md)                                                         | The introduction to all of cooking.                 |
| [design/cooking/importing/README.md](../../projects/Oxygen.Engine/design/cooking/importing/README.md)                                     | The introduction to the five below.                 |
| [design/cooking/importing/import-jobs.md](../../projects/Oxygen.Engine/design/cooking/importing/import-jobs.md)                           | When a job runs and how it ends.                    |
| [design/cooking/importing/reading-sources.md](../../projects/Oxygen.Engine/design/cooking/importing/reading-sources.md)                   | What was read, and whether it is still true.        |
| [design/cooking/importing/cooking-a-model.md](../../projects/Oxygen.Engine/design/cooking/importing/cooking-a-model.md)                   | The order inside one model.                         |
| [design/cooking/importing/publishing-results.md](../../projects/Oxygen.Engine/design/cooking/importing/publishing-results.md)             | Many jobs, one index.                               |
| [design/cooking/importing/model-imports.md](../../projects/Oxygen.Engine/design/cooking/importing/model-imports.md)                       | What stays the same when a model is imported again. |
| [design/cooking/model-meshes.md](../../projects/Oxygen.Engine/design/cooking/model-meshes.md)                                             | How meshes of models are built.                     |
| [design/cooking/scenes.md](../../projects/Oxygen.Engine/design/cooking/scenes.md)                                                         | How a described scene is cooked.                    |
| [design/cooking/model-scenes.md](../../projects/Oxygen.Engine/design/cooking/model-scenes.md)                                             | How the scene of a model is made.                   |
| [design/cooking/scripts.md](../../projects/Oxygen.Engine/design/cooking/scripts.md)                                                       | How a script is cooked.                             |
| [design/cooking/scene-scripts.md](../../projects/Oxygen.Engine/design/cooking/scene-scripts.md)                                           | How a scene gets its scripts.                       |
| [design/cooking/packaging/README.md](../../projects/Oxygen.Engine/design/cooking/packaging/README.md)                                     | The introduction to the three below.                |
| [design/cooking/packaging/building-a-pak.md](../../projects/Oxygen.Engine/design/cooking/packaging/building-a-pak.md)                     | From cooked sources to the bytes of one pak.        |
| [design/cooking/packaging/patches-and-dependencies.md](../../projects/Oxygen.Engine/design/cooking/packaging/patches-and-dependencies.md) | What a pak may leave to those below it.             |
| [design/cooking/packaging/releasing.md](../../projects/Oxygen.Engine/design/cooking/packaging/releasing.md)                               | What the tool does around the library.              |
| [Tools/Common/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/Common/README.md)                                           |                                                     |
| [Tools/ImportTool/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/ImportTool/README.md)                                   | User guide and manifest reference.                  |
| [Tools/Inspector/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/Inspector/README.md)                                     |                                                     |
| [Tools/PakDump/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/PakDump/README.md)                                         |                                                     |
| [Tools/PakTool/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/Tools/PakTool/README.md)                                         |                                                     |
| [test/README.md](../../projects/Oxygen.Engine/src/Oxygen/Cooker/test/README.md)                                                           | One wrong folder name.                              |

## Engine: input

Checkpoint 1.

| Document                                                                                                               | First impression                                                              |
| ---------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------- |
| [README.md](../../projects/Oxygen.Engine/src/Oxygen/Input/README.md) ◆                                                 | Starts with the questions gameplay asks. Counts nine triggers; there are ten. |
| [Docs/actions.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/actions.md) ◆                                     | Value, level and edge.                                                        |
| [Docs/mappings.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/mappings.md) ◆                                   | From event to action, drawn.                                                  |
| [Docs/input-snapshot.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/input-snapshot.md) ◆                       | Edge against level, precisely.                                                |
| [Docs/Triggers/pressed.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/pressed.md) ◆                   | State and threshold wording to correct.                                       |
| [Docs/Triggers/released.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/released.md) ◆                 | Threshold.                                                                    |
| [Docs/Triggers/down.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/down.md) ◆                         | Threshold.                                                                    |
| [Docs/Triggers/hold.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/hold.md) ◆                         |                                                                               |
| [Docs/Triggers/hold-and-release.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/hold-and-release.md) ◆ |                                                                               |
| [Docs/Triggers/pulse.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/pulse.md) ◆                       | Says what happens in an overdue frame, and why.                               |
| [Docs/Triggers/tap.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/tap.md) ◆                           |                                                                               |
| [Docs/Triggers/chain.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/chain.md) ◆                       |                                                                               |
| [Docs/Triggers/chord.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/chord.md) ◆                       |                                                                               |
| [Docs/Triggers/combo.md](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/combo.md) ◆                       |                                                                               |

## Engine: scene, physics, scripting

| Document                                                                                                                     | First impression                                                                   |
| ---------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------- |
| [Scene/Docs/scene-graph.md](../../projects/Oxygen.Engine/design/runtime/scene-graph.md) ◆                                    | Handles, storage and traversal, under a completion table that aged.                |
| [Scene/Docs/node-names.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Docs/node-names.md)                                 | A question, how others answer it, a recommendation. Check whether it was adopted.  |
| [Scene/Docs/renderable-component.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Docs/renderable-component.md)             | Overrides and levels of detail, with 2025 checklists.                              |
| [Scene/Docs/light-component.md](../../projects/Oxygen.Engine/design/vortex/replaced/light-component.md)                      | The first sketch of lights.                                                        |
| [Scene/Light/light-deisgn.md](../../projects/Oxygen.Engine/design/vortex/replaced/scene-lights.md)                           | The light model and resolved decisions. The file name has a typo.                  |
| [Scene/Environment/README.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Environment/README.md)                           | Who owns what. Its pass order is for the old renderer.                             |
| [Scene/scene-query.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Docs/scene-query.md)                                    | Guide, internals and reference in one.                                             |
| [Scene/Detail/path-matcher.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/Docs/path-matcher.md)                           | Design and 2025 status.                                                            |
| [Scene/test/Helpers/README.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/test/Helpers/README.md)                         |                                                                                    |
| [Scene/test/Helpers/test-scene-factory.md](../../projects/Oxygen.Engine/src/Oxygen/Scene/test/Helpers/test-scene-factory.md) |                                                                                    |
| [design/physics/physics-backends.md](../../projects/Oxygen.Engine/design/physics/physics-backends.md)                        | With the four old contracts: phases, domain separation, aggregate mapping, shapes. |
| [design/physics/scene-and-simulation.md](../../projects/Oxygen.Engine/design/physics/scene-and-simulation.md)                |                                                                                    |
| [design/physics/contact-and-queries.md](../../projects/Oxygen.Engine/design/physics/contact-and-queries.md)                  |                                                                                    |
| [Physics/README.md](../../projects/Oxygen.Engine/src/Oxygen/Physics/README.md)                                               | Introduction to physics in Oxygen.                                                 |
| [Scripting/Bindings/README.md](../../projects/Oxygen.Engine/src/Oxygen/Scripting/Bindings/README.md)                         | Rules for contributors.                                                            |
| [scripting/physics-scripting-api.md](../../projects/Oxygen.Engine/design/scripting/physics-scripting-api.md)                 | What a script can do with bodies, joints and shapes.                               |

## Editor: the top

| Document                                                                                                         | First impression                                                   |
| ---------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| [README.md](../../projects/Oxygen.Editor/design/README.md)                                                       | Says what the editor is meant to be. Gains a reading path.         |
| [ARCHITECTURE.md](../../projects/Oxygen.Editor/ARCHITECTURE.md)                                                  | Ten diagrams. Later decisions were appended as sections 18 and 19. |
| [editor-workflows.md](../../projects/Oxygen.Editor/design/editor-workflows.md)                                   | Cross-cutting contracts beside rules for writing designs.          |
| [PRD.md](../../projects/Oxygen.Editor/PRD.md)                                                                    | What the editor is for.                                            |
| [PROJECT_LAYOUT.md](../../projects/Oxygen.Editor/PROJECT_LAYOUT.md)                                              | Three questions decide where code goes. Very good.                 |
| [lld/README.md](../../projects/Oxygen.Editor/design/README.md)                                                   | Index, and the home of the fifteen sections. Checkpoint 4.         |
| [ui/PROPERTY_EDITING.md](../../projects/Oxygen.Editor/design/scenes/property-editing.md)                         | How numbers are edited. Behaviour, with verification notes.        |
| [ui/instance-overrides-inspector.md](../../projects/Oxygen.Editor/design/scenes/instance-overrides-inspector.md) | Scenarios and mockups.                                             |

## Editor: the application

| Document                                                                                                             | First impression                                                                             |
| -------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| [editor-modules.md](../../projects/Oxygen.Editor/design/application/editor-modules.md)                               | Which modules exist and why logic may not live in UI.                                        |
| [editor-shell.md](../../projects/Oxygen.Editor/design/application/editor-shell.md)                                   | One rule carries it: features never touch windowing. The workbench deserves a picture first. |
| [scope-topology.md](../../projects/Oxygen.Editor/design/application/scope-topology.md)                               | Lifetimes of services. Has diagrams; needs its situation.                                    |
| [project-workspace-shell.md](../../projects/Oxygen.Editor/design/application/project-workspace-shell.md)             | From the project explorer to a workspace. Written for ED-M01.                                |
| [project-services.md](../../projects/Oxygen.Editor/design/application/project-services.md)                           | Project facts and policy.                                                                    |
| [project-layout-and-templates.md](../../projects/Oxygen.Editor/design/application/project-layout-and-templates.md)   | The on-disk layout and mounts.                                                               |
| [settings-scopes.md](../../projects/Oxygen.Editor/design/application/settings-scopes.md)                             | Where each setting lives.                                                                    |
| [diagnostics-operation-results.md](../../projects/Oxygen.Editor/design/application/diagnostics-operation-results.md) | What the user learns when something fails. Begin there.                                      |
| [workspace-title-bar.md](../../projects/Oxygen.Editor/design/proposals/workspace-title-bar/README.md)                | Scenarios and mockups. Outside the template, and better for it.                              |
| [application-density.md](../../projects/Oxygen.Editor/design/proposals/application-density/README.md)                | Designed, not built.                                                                         |

## Editor: documents and history

Four designs share this subject; their boundaries are stated, but a newcomer
needs the path between them.

| Document                                                                                             | First impression                                            |
| ---------------------------------------------------------------------------------------------------- | ----------------------------------------------------------- |
| [documents-and-commands.md](../../projects/Oxygen.Editor/design/documents/documents-and-commands.md) | The ED-M03 foundation. Later designs took over parts of it. |
| [editor-documents.md](../../projects/Oxygen.Editor/design/documents/editor-documents.md)             | One owner, one history, and how saving meets cooking.       |
| [document-kinds.md](../../projects/Oxygen.Editor/design/documents/document-kinds.md)                 | What every document has in common.                          |
| [document-identity.md](../../projects/Oxygen.Editor/design/documents/document-identity.md)           | One identity, one tab, one registry.                        |
| [history-panel.md](../../projects/Oxygen.Editor/design/proposals/history-panel/README.md)            | Scenarios first.                                            |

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

| Document                                                                                                                  | First impression                                                                       |
| ------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| [runtime-integration.md](../../projects/Oxygen.Editor/design/preview/runtime-integration.md)                              | Lifecycle, surfaces, views, threads, with an ED-M02 baseline and additions at the end. |
| [live-engine-sync.md](../../projects/Oxygen.Editor/design/preview/live-engine-sync.md)                                    | How edits reach the engine. Read with live preview.                                    |
| [live-preview.md](../../projects/Oxygen.Editor/design/preview/live-preview.md)                                            | The preview session, the scene's preview and Play.                                     |
| [standalone-runtime-validation.md](../../projects/Oxygen.Editor/design/proposals/standalone-runtime-validation/README.md) | Retired from V0.1, deferred. Its thinking on evidence stays.                           |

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
| [texture-editor.md](../../projects/Oxygen.Editor/design/proposals/texture-editor/README.md)  | Scenarios, decisions, mockups.                                                 |
| [input-authoring.md](../../projects/Oxygen.Editor/design/asset-editors/input-authoring.md)   | Sources as containers. Mentions of the linked action need your chord decision. |
| [script-authoring.md](../../projects/Oxygen.Editor/design/asset-editors/script-authoring.md) | Scenarios first.                                                               |

## Editor: plans

Untouched. Several hold decisions or explanations that must reach a design
before anyone considers removing them.

| Document                                                                                                                                   | First impression |
| ------------------------------------------------------------------------------------------------------------------------------------------ | ---------------- |
| [ED-M08-runtime-parity-and-standalone-validation.md](../../projects/Oxygen.Editor/plan/ED-M08-runtime-parity-and-standalone-validation.md) | Live.            |
| [ED-M09-v01-gaps-and-blocking-issues.md](../../projects/Oxygen.Editor/plan/ED-M09-v01-gaps-and-blocking-issues.md)                         | Live.            |
| [ED-M10-input-authoring.md](../../projects/Oxygen.Editor/plan/ED-M10-input-authoring.md)                                                   |                  |
| [ED-M10A-workspace-chrome-history-textures.md](../../projects/Oxygen.Editor/plan/ED-M10A-workspace-chrome-history-textures.md)             |                  |
| [ED-M11-v01-release-qualification.md](../../projects/Oxygen.Editor/plan/ED-M11-v01-release-qualification.md)                               | Live.            |

## Editor: beside the code

| Document                                                                                                                      | First impression                                                                      |
| ----------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| [Oxygen.Editor.Interop/docs/input-accumulator.md](../../projects/Oxygen.Editor.Interop/docs/input-accumulator.md)             |                                                                                       |
| [Oxygen.Editor.ContentExplorer/docs/content-folders.md](../../projects/Oxygen.Editor.ContentExplorer/docs/content-folders.md) | The folders pane and its refactoring tasks.                                           |
| [Oxygen.Editor.ContentExplorer/docs/import-dialog.md](../../projects/Oxygen.Editor.ContentExplorer/docs/import-dialog.md)     | The import dialog as a state machine. Check it against the texture and model editors. |
| [Oxygen.Editor.Data/docs/settings-management.md](../../projects/Oxygen.Editor.Data/docs/settings-management.md)               |                                                                                       |
| [Oxygen.Editor.Data/docs/batching.md](../../projects/Oxygen.Editor.Data/docs/batching.md)                                     |                                                                                       |
| [Oxygen.Editor.Data/docs/data-model.md](../../projects/Oxygen.Editor.Data/docs/data-model.md)                                 |                                                                                       |
| [Oxygen.Editor.Data/docs/database-maintenance.md](../../projects/Oxygen.Editor.Data/docs/database-maintenance.md)             |                                                                                       |
| [Oxygen.Editor.Data/docs/settings-source-generator.md](../../projects/Oxygen.Editor.Data/docs/settings-source-generator.md)   |                                                                                       |
