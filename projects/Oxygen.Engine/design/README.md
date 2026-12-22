# The engine's designs

Start with the question you have. A design that is planned or replaced says so
here. The rules for writing one are in [designs](../../../rules/designs.md).

[A frame](#how-does-a-frame-run) · [Rendering](#how-does-it-render) ·
[Scenes](#how-does-a-scene-work) · [Input](#how-does-input-reach-the-game) ·
[Scripts](#how-do-scripts-work) · [Physics](#how-does-physics-work) ·
[Cooking](#how-does-content-get-cooked) ·
[Loading](#how-does-content-get-loaded) ·
[Foundations](#what-is-everything-built-on) · [Measuring](#how-do-i-measure-it)
· [Proposals](#what-are-we-thinking-about) ·
[Earlier designs](#how-did-we-get-here)

## How does a frame run?

| Question                                                          | Design                                                                                                            |
| ----------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| Which kinds of work does a frame have, and what may run together? | [Engine loop](../src/Oxygen/Engine/README.md), [execution patterns](../src/Oxygen/Engine/Docs/execution_model.md) |
| What does each phase allow?                                       | [Phases](../src/Oxygen/Engine/Docs/phase-summary.md)                                                              |
| Which clock do I use?                                             | [Time](runtime-core/time-management-system-design.md)                                                             |
| Who owns the window, pause, stepping and the console?             | [Runtime host](runtime-core/runtime-host.md)                                                                      |
| How is anything done from a button, a key or another program?     | [Commands and remote control](runtime-core/commands-and-remote-control.md)                                        |

## How does it render?

| Question                                       | Design                                                                                                                              |
| ---------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------- |
| How is the renderer organized, stage by stage? | [Vortex](vortex/README.md), and [its designs](vortex/lld/README.md)                                                                 |
| How do shaders reach resources?                | [Bindless architecture](renderer-core/bindless-architecture.md), [its use in rendering](renderer-core/bindless-rendering-design.md) |
| What are the units and equations of light?     | [Physically based rendering](renderer-core/physically-based-rendering.md)                                                           |
| How do we know the lighting is right?          | [LightBench](renderer-core/lightbench.md), [its post-process panel](renderer-core/post-process-panel-design.md)                     |
| What must a graphics backend provide?          | [Graphics](../src/Oxygen/Graphics/README.md), [backend contract](../src/Oxygen/Graphics/Common/README.md)                           |
| When can a descriptor slot be used again?      | [Slot reuse](../src/Oxygen/Nexus/Docs/design.md), [retirement](../src/Oxygen/Nexus/Docs/slot-retirement.md)                         |
| How are shaders compiled and packed?           | [ShaderBake](content-pipeline/shaderbake-vnext-design.md)                                                                           |

## How does a scene work?

| Question                                      | Design                                                                                                                                                                                                                      |
| --------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| What are nodes, handles and components?       | [Scene](../src/Oxygen/Scene/Docs/design.md), [renderables](../src/Oxygen/Scene/Docs/renderable_component.md), [lights](../src/Oxygen/Scene/Light/light-deisgn.md), [environment](../src/Oxygen/Scene/Environment/README.md) |
| Must node names be unique?                    | [Node names](../src/Oxygen/Scene/Docs/node_name_uniqueness.md)                                                                                                                                                              |
| How do I find nodes?                          | [Queries](../src/Oxygen/Scene/SceneQuery.md), [path matching](../src/Oxygen/Scene/Detail/PathMatcher.md)                                                                                                                    |
| How does a cooked scene become a running one? | [Instantiation and the player](runtime-core/scene-instantiation-and-player.md)                                                                                                                                              |
| How does one scene contain another?           | [Scene composition](runtime-core/scene-composition.md)                                                                                                                                                                      |

## How does input reach the game?

[Input](../src/Oxygen/Input/README.md) leads to
[actions](../src/Oxygen/Input/Docs/Actions.md),
[mappings](../src/Oxygen/Input/Docs/Mappings.md),
[the frame's snapshot](../src/Oxygen/Input/Docs/InputSnapshot.md) and
[each trigger](../src/Oxygen/Input/Docs/Triggers).

## How do scripts work?

| Question                                                    | Design                                                                                                                                                                          |
| ----------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| How does a script attach to a node and run?                 | [Scene script hosting](scripting/scene-script-hosting.md)                                                                                                                       |
| How does a script declare its parameters, and why that way? | [Parameter declarations](scripting/script-parameter-declarations.md)                                                                                                            |
| What does a script error look like?                         | [Diagnostics](scripting/script-diagnostics.md)                                                                                                                                  |
| What can a script do?                                       | [Scene API](scripting/scene-scripting-api-v1.md), [content API](scripting/content-scripting-api-v7.md), [physics API](../src/Oxygen/Scripting/Bindings/Packs/Physics/design.md) |
| How do I add a binding?                                     | [Bindings](../src/Oxygen/Scripting/Bindings/README.md)                                                                                                                          |

## How does physics work?

| Question                                                | Design                                                                                                 |
| ------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| How do identity, versions and cooked data fit together? | [Physics data](../src/Oxygen/Data/Docs/physics.md)                                                     |
| What does each phase do, and who may write a transform? | [Phase contracts](../src/Oxygen/PhysicsModule/PhaseContracts.md)                                       |
| How do vehicles, ragdolls and soft bodies map to nodes? | [Aggregates](../src/Oxygen/Physics/AggregateMappingModel.md)                                           |
| What keeps scenes out of the physics API?               | [Domain separation](../src/Oxygen/Physics/System/DomainSeparationContract.md)                          |
| Which shapes exist?                                     | [Shapes](../src/Oxygen/Physics/Shape/design.md), [materials](../src/Oxygen/Physics/Material/design.md) |

## How does content get cooked?

| Question                                                 | Design                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                               |
| -------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| How does an import run, from request to published files? | [Asynchronous import](../src/Oxygen/Cooker/Docs/Import/async_import_pipeline_v2.md), [planner](../src/Oxygen/Cooker/Docs/Import/async_import_planner.md), [file access](../src/Oxygen/Cooker/Docs/Import/async_file_io.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           |
| How is each kind of asset cooked?                        | [Geometry](content-pipeline/geometry-cooking-architecture.md) and [its pipeline](../src/Oxygen/Cooker/Docs/Import/geometry_work_pipeline_v2.md); [materials](content-pipeline/material-cooking-architecture.md) and [theirs](../src/Oxygen/Cooker/Docs/Import/material_work_pipeline_v2.md); [textures](content-pipeline/texture-cooking-architecture.md) and [theirs](../src/Oxygen/Cooker/Docs/Import/texture_work_pipeline_v2.md); [buffers](content-pipeline/buffer-cooking-architecture.md) and [theirs](../src/Oxygen/Cooker/Docs/Import/buffer_work_pipeline_v2.md); [scenes](../src/Oxygen/Cooker/Docs/Import/scene_work_pipeline_v2.md); [input](content-pipeline/input-cooking-architecture.md); [physics](content-pipeline/physics-cooking-architecture.md); [scripts](content-pipeline/scene-scripting-cooking-design.md) and [their pipelines](../src/Oxygen/Cooker/Docs/Import/scripting_pipelines.md) |
| What are the binary formats?                             | [Packing rules](../src/Oxygen/Data/Docs/binary_packing_discipline.md), [materials](../src/Oxygen/Data/Docs/material_system.md), [physics](content-pipeline/pak-v7-physics-format-specification.md), [animation](content-pipeline/pak-v7-animation-format-specification.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           |
| How is a pak built and patched?                          | [PakTool](../src/Oxygen/Cooker/Docs/Pak/paktool_design.md), [pak builder](content-pipeline/pak-builder-api-specification.md), [pak layout](../src/Oxygen/Content/Docs/chunking.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   |
| How does the cooker read what is already cooked?         | [Cooked sources](proposals/cooked-sources/README.md), [publishing a root](proposals/cooked-sources/root-publication.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              |
| Where does source content live, and how is it named?     | [Source mounts](proposals/source-mounts/README.md), [the examples project](proposals/examples-project/README.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     |
| How do tests get cooked content?                         | [Content builders](proposals/cooked-content-builders/README.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      |

## How does content get loaded?

| Question                                            | Design                                                                                                                                                        |
| --------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| How do loading, assets and resources fit together?  | [Content](../src/Oxygen/Content/Docs/overview.md), [the asynchronous loader](../src/Oxygen/Content/Docs/truly-async-asset-loader.md)                          |
| How are assets named?                               | [Virtual paths](../src/Oxygen/Content/Docs/virtual_paths.md)                                                                                                  |
| What owns a loaded asset, and when does it go away? | [Dependencies and cache](../src/Oxygen/Content/Docs/deps_and_cache.md), [eviction and residency](../src/Oxygen/Content/Docs/eviction_and_residency.md)        |
| How do loose files, paks and patches combine?       | [Loose cooked content](../src/Oxygen/Content/Docs/loose_cooked_content.md), [patch resolution](../src/Oxygen/Content/Docs/patch_resolution_contract.md)       |
| What is a scene asset?                              | [Scenes and levels](../src/Oxygen/Content/Docs/scenes_and_levels.md)                                                                                          |
| What tools could be built on this?                  | [Asset database and derived data](../src/Oxygen/Content/Docs/asset_database_and_ddc.md), [diagnostics](../src/Oxygen/Content/Docs/tooling_and_diagnostics.md) |

## What is everything built on?

| Question                                   | Design                                                                                                                                                                                                       |
| ------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| How are objects made of components?        | [Composition](../src/Oxygen/Composition/README.md), [objects unique across DLLs](../src/Oxygen/Composition/TRULY_GLOBAL_OBJECTS.md)                                                                          |
| How do coroutines live, wait and stop?     | [OxCo](../src/Oxygen/OxCo/README.md), [live objects](../src/Oxygen/OxCo/Docs/Live_Objects.md), [asynchronous IO](../src/Oxygen/OxCo/Docs/AsyncIO.md), [thread pool](../src/Oxygen/OxCo/Docs/ThreadPool.md)   |
| How are files read, written and published? | [Serio](../src/Oxygen/Serio/README.md)                                                                                                                                                                       |
| How do settings and the console work?      | [Console](../src/Oxygen/Console/README.md), [commands](../src/Oxygen/Commands/README.md), [control](../src/Oxygen/Control/README.md)                                                                         |
| What does Base offer?                      | [Logging](../src/Oxygen/Base/Docs/Logging.md), [state machines](../src/Oxygen/Base/Docs/StateMachine.md), [hashing](../src/Oxygen/Base/Docs/Hashing.md), [file paths](../src/Oxygen/Base/Docs/Filesystem.md) |

## How do I measure it?

[Profiling](profiling/unified-profiling-architecture.md) explains the whole,
[GPU timing](profiling/built-in-gpu-timing-architecture.md) the engine's own
timeline, and the [developer guide](profiling/profiling-developer-guide.md) how
to use them.

## What are we thinking about?

| Proposal                                                                                                                  | In one line                                                           |
| ------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------- |
| [Virtual geometry](proposals/virtual-geometry/README.md)                                                                  | Render very dense meshes from pages of small clusters                 |
| [Portable references](proposals/portable-references/README.md), [its components](proposals/portable-references/design.md) | Content that still resolves after it is moved or shared. In progress. |
| [Direct upload](proposals/vortex-direct-upload/README.md)                                                                 | Read texture data straight into upload memory                         |
| [Pak compression](proposals/pak-compression/README.md)                                                                    | Smaller paks that the GPU can decompress                              |
| [Pak signing](proposals/pak-signing/README.md)                                                                            | Prove who built a pak and that it is intact                           |
| [Pak format ideas](content-pipeline/pak-format-evolution-ideas.md)                                                        | Loose ideas, none accepted                                            |

Decided but not built yet:
[camera-relative rendering](vortex/lld/camera-relative-rendering.md),
[temporal resolve](vortex/lld/temporal-resolve.md) and
[virtual shadow maps](vortex/lld/virtual-shadow-maps.md).

## How did we get here?

Designs of what we have replaced. Their reasoning often still holds.

| Subject                   | Designs                                                                                                                                                                                                                                                                                                                                                                                    |
| ------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Cascaded shadows          | [Conventional shadow maps](renderer-shadows/conventional-shadow-map-architecture.md): the theory behind today's receiver fitting                                                                                                                                                                                                                                                           |
| Several views at once     | [Principles](renderer-multiview/multiview-architecture-principles.md), [design](renderer-multiview/multiview-rendering-design.md), [flow](renderer-multiview/multiview-flow-diagrams.md), [types](renderer-multiview/multiview-basic-types.md), [culling](renderer-multiview/multiview-per-view-culling.md), [transform uploads](renderer-multiview/multiview-sparse-transform-uploads.md) |
| The modular renderer      | [Requirements](renderer-modular/modular-renderer-prd.md), [architecture](renderer-modular/modular-renderer-architecture.md), [design](renderer-modular/modular-renderer-design.md)                                                                                                                                                                                                         |
| The forward pipeline      | [Pipeline](renderer-core/forward-pipeline-design.md), [anti-aliasing](renderer-core/anti-aliasing-strategy.md), [physical lighting](renderer-core/physical-lighting-roadmap.md)                                                                                                                                                                                                            |
| The first bindless guide  | [Root signature](renderer-core/bindless-root-signature-design.md)                                                                                                                                                                                                                                                                                                                          |
| Cooked formats and PakGen | [From PakGen to native cooking](content-pipeline/pakgen-supersession-architecture.md), [scripting format](content-pipeline/scripting-pak-format-phase-2-legacy-design.md), [input format](content-pipeline/pak-v7-input-format-historical-reference.md)                                                                                                                                    |
| The first light sketch    | [Light component](../src/Oxygen/Scene/Docs/light_component.md)                                                                                                                                                                                                                                                                                                                             |
