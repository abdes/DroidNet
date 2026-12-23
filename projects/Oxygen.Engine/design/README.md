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
| Which clock do I use?                                             | [Time](runtime/time-management-system-design.md)                                                                  |
| Who owns the window, pause, stepping and the console?             | [Runtime host](runtime/runtime-host.md)                                                                           |
| How is anything done from a button, a key or another program?     | [Commands and remote control](runtime/commands-and-remote-control.md)                                             |

## How does it render?

| Question                                       | Design                                                                                                                                                                                                      |
| ---------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| How is the renderer organized, stage by stage? | [Vortex](vortex/README.md)                                                                                                                                                                                  |
| How do shaders reach resources?                | [Bindless architecture](vortex/bindless-architecture.md), [its use in rendering](vortex/bindless-rendering-design.md)                                                                                       |
| What are the units and equations of light?     | [Physically based rendering](vortex/physically-based-rendering.md)                                                                                                                                          |
| How do shadows work?                           | [Shadow service](vortex/shadow-service.md), [local lights](vortex/shadow-local-lights.md), [memory](vortex/shadow-memory.md). Not built yet: [virtual shadow maps](proposals/virtual-shadow-maps/README.md) |
| How do we know the lighting is right?          | [LightBench](../Examples/LightBench/Docs/lightbench.md), [its post-process panel](../Examples/DemoShell/Docs/post-process-panel-design.md)                                                                  |
| What must a graphics backend provide?          | [Graphics](../src/Oxygen/Graphics/README.md), [backend contract](../src/Oxygen/Graphics/Common/README.md)                                                                                                   |
| When can a descriptor slot be used again?      | [Descriptor lifetime](../src/Oxygen/Graphics/Common/README.md#descriptor-lifetime), [slot reuse](../src/Oxygen/Nexus/Docs/design.md), [retirement](../src/Oxygen/Nexus/Docs/slot-retirement.md)             |
| How are shaders compiled and packed?           | [ShaderBake](../src/Oxygen/Graphics/Direct3D12/Tools/ShaderBake/Docs/shaderbake-vnext-design.md)                                                                                                            |

## How does a scene work?

| Question                                      | Design                                                                                                                                                                                                          |
| --------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| What are nodes, handles and components?       | [Scene](../src/Oxygen/Scene/Docs/design.md), [renderables](../src/Oxygen/Scene/Docs/renderable_component.md), [lights](vortex/lighting-properties.md), [environment](../src/Oxygen/Scene/Environment/README.md) |
| Must node names be unique?                    | [Node names](../src/Oxygen/Scene/Docs/node_name_uniqueness.md)                                                                                                                                                  |
| How do I find nodes?                          | [Queries](../src/Oxygen/Scene/Docs/SceneQuery.md), [path matching](../src/Oxygen/Scene/Docs/PathMatcher.md)                                                                                                     |
| How does a cooked scene become a running one? | [Instantiation and the player](runtime/scene-instantiation-and-player.md)                                                                                                                                       |
| How does one scene contain another?           | [Scene composition](runtime/scene-composition.md)                                                                                                                                                               |

## How does input reach the game?

[Input](../src/Oxygen/Input/README.md) leads to
[actions](../src/Oxygen/Input/Docs/Actions.md),
[mappings](../src/Oxygen/Input/Docs/Mappings.md),
[the frame's snapshot](../src/Oxygen/Input/Docs/InputSnapshot.md) and
[each trigger](../src/Oxygen/Input/Docs/Triggers).

## How do scripts work?

| Question                                                    | Design                                                                                                                                                    |
| ----------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------- |
| How does a script attach to a node and run?                 | [Scene script hosting](scripting/scene-script-hosting.md)                                                                                                 |
| How does a script declare its parameters, and why that way? | [Parameter declarations](scripting/script-parameter-declarations.md)                                                                                      |
| What does a script error look like?                         | [Diagnostics](scripting/script-diagnostics.md)                                                                                                            |
| What can a script do?                                       | [Scene API](scripting/scene-scripting-api-v1.md), [content API](scripting/content-scripting-api-v7.md), [physics API](scripting/physics-scripting-api.md) |
| How do I add a binding?                                     | [Bindings](../src/Oxygen/Scripting/Bindings/README.md)                                                                                                    |

## How does physics work?

| Question                                                | Design                                                                      |
| ------------------------------------------------------- | --------------------------------------------------------------------------- |
| How do identity, versions and cooked data fit together? | [Physics data](../src/Oxygen/Data/Docs/physics.md)                          |
| What does each phase do, and who may write a transform? | [Phase contracts](../src/Oxygen/PhysicsModule/Docs/PhaseContracts.md)       |
| How do vehicles, ragdolls and soft bodies map to nodes? | [Aggregates](../src/Oxygen/Physics/Docs/AggregateMappingModel.md)           |
| What keeps scenes out of the physics API?               | [Domain separation](../src/Oxygen/Physics/Docs/DomainSeparationContract.md) |
| Which shapes exist?                                     | [Shapes](../src/Oxygen/Physics/Docs/shapes.md)                              |

## How does content get cooked?

| Question                                                          | Design                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     |
| ----------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| How does an import run, from request to published files?          | [Asynchronous import](../src/Oxygen/Cooker/Docs/Import/async_import_pipeline_v2.md), [planner](../src/Oxygen/Cooker/Docs/Import/async_import_planner.md), [file access](../src/Oxygen/Cooker/Docs/Import/async_file_io.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 |
| How is each kind of asset cooked?                                 | [Geometry](../src/Oxygen/Cooker/Docs/Import/geometry-cooking-architecture.md) and [its pipeline](../src/Oxygen/Cooker/Docs/Import/geometry_work_pipeline_v2.md); [materials](../src/Oxygen/Cooker/Docs/Import/material-cooking-architecture.md) and [theirs](../src/Oxygen/Cooker/Docs/Import/material_work_pipeline_v2.md); [textures](../src/Oxygen/Cooker/Docs/Import/texture-cooking-architecture.md) and [theirs](../src/Oxygen/Cooker/Docs/Import/texture_work_pipeline_v2.md); [buffers](../src/Oxygen/Cooker/Docs/Import/buffer-cooking-architecture.md) and [theirs](../src/Oxygen/Cooker/Docs/Import/buffer_work_pipeline_v2.md); [scenes](../src/Oxygen/Cooker/Docs/Import/scene_work_pipeline_v2.md); [input](../src/Oxygen/Cooker/Docs/Import/input-cooking-architecture.md); [physics](../src/Oxygen/Cooker/Docs/Import/physics-cooking-architecture.md); [scripts](../src/Oxygen/Cooker/Docs/Import/scripting_pipelines.md) |
| What are the binary formats?                                      | [Packing rules](../src/Oxygen/Data/Docs/binary_packing_discipline.md), [materials](../src/Oxygen/Data/Docs/material_system.md), [physics](../src/Oxygen/Data/Docs/pak-v7-physics-format-specification.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  |
| How is a pak built and patched?                                   | [PakTool](../src/Oxygen/Cooker/Docs/Pak/paktool_design.md), [pak builder](../src/Oxygen/Cooker/Docs/Pak/pak-builder-api-specification.md), [pak layout](../src/Oxygen/Content/Docs/chunking.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            |
| How does the cooker read what is already cooked?                  | [Cooked sources](content/cooked-sources/README.md), [publishing a root](content/cooked-sources/root-publication.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        |
| Where does source content live, and how is it named?              | [Source mounts](content/source-mounts.md), [the examples project](../Examples/Docs/examples-project.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                    |
| How does content refer to other content, also in another project? | [Portable references](content/portable-references/README.md), [its components](content/portable-references/design.md). Partly built                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        |
| How do tests get cooked content?                                  | [Content builders](../src/Oxygen/Cooker/Docs/cooked-content-builders.md)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   |

## How does content get loaded?

| Question                                            | Design                                                                                                                                                  |
| --------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------- |
| How do loading, assets and resources fit together?  | [Content](../src/Oxygen/Content/Docs/overview.md), [the asynchronous loader](../src/Oxygen/Content/Docs/truly-async-asset-loader.md)                    |
| How are assets named?                               | [Virtual paths](../src/Oxygen/Content/Docs/virtual_paths.md)                                                                                            |
| What owns a loaded asset, and when does it go away? | [Dependencies and cache](../src/Oxygen/Content/Docs/deps_and_cache.md), [eviction and residency](../src/Oxygen/Content/Docs/eviction_and_residency.md)  |
| How do loose files, paks and patches combine?       | [Loose cooked content](../src/Oxygen/Content/Docs/loose_cooked_content.md), [patch resolution](../src/Oxygen/Content/Docs/patch_resolution_contract.md) |
| What is a scene asset?                              | [Scenes and levels](../src/Oxygen/Content/Docs/scenes_and_levels.md)                                                                                    |

## What is everything built on?

| Question                                   | Design                                                                                                                                                                                                       |
| ------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| How are objects made of components?        | [Composition](../src/Oxygen/Composition/README.md), [objects unique across DLLs](../src/Oxygen/Composition/Docs/TRULY_GLOBAL_OBJECTS.md)                                                                     |
| How do coroutines live, wait and stop?     | [OxCo](../src/Oxygen/OxCo/README.md), [live objects](../src/Oxygen/OxCo/Docs/Live_Objects.md), [asynchronous IO](../src/Oxygen/OxCo/Docs/AsyncIO.md), [thread pool](../src/Oxygen/OxCo/Docs/ThreadPool.md)   |
| How are files read, written and published? | [Serio](../src/Oxygen/Serio/README.md)                                                                                                                                                                       |
| How do settings and the console work?      | [Console](../src/Oxygen/Console/README.md), [commands](../src/Oxygen/Commands/README.md), [control](../src/Oxygen/Control/README.md), [the commands of the demos](../Examples/DemoShell/Docs/Console.md)     |
| What does Base offer?                      | [Logging](../src/Oxygen/Base/Docs/Logging.md), [state machines](../src/Oxygen/Base/Docs/StateMachine.md), [hashing](../src/Oxygen/Base/Docs/Hashing.md), [file paths](../src/Oxygen/Base/Docs/Filesystem.md) |

## How do I measure it?

[Profiling](profiling/unified-profiling-architecture.md) explains the whole,
[GPU timing](profiling/built-in-gpu-timing-architecture.md) the engine's own
timeline, and the [developer guide](profiling/profiling-developer-guide.md) how
to use them.

## What are we thinking about?

| Proposal                                                               | In one line                                                 |
| ---------------------------------------------------------------------- | ----------------------------------------------------------- |
| [Virtual geometry](proposals/virtual-geometry/README.md)               | Render very dense meshes from pages of small clusters       |
| [Direct upload](proposals/vortex-direct-upload/README.md)              | Read texture data straight into upload memory               |
| [Pak compression](proposals/pak-compression/README.md)                 | Smaller paks that the GPU can decompress                    |
| [Pak signing](proposals/pak-signing/README.md)                         | Prove who built a pak and that it is intact                 |
| [Asset database](proposals/asset-database-and-derived-data/README.md)  | Know every asset of a project, and cache what is cooked     |
| [Content tooling](proposals/content-tooling-and-diagnostics/README.md) | Show and measure what the content loader does               |
| [Animation](proposals/animation/README.md)                             | Skeletons, clips and deformation in a pak. Nothing is built |
| [Pak format ideas](proposals/pak-format-ideas/README.md)               | Loose ideas, none accepted                                  |

Decided but not built yet:
[camera-relative rendering](proposals/camera-relative-rendering/README.md),
[temporal resolve](proposals/temporal-resolve/README.md) and
[virtual shadow maps](proposals/virtual-shadow-maps/README.md).

## How did we get here?

Designs of what we have replaced. Their reasoning often still holds.

| Subject           | Designs                                                                                                                         |
| ----------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| Cascaded shadows  | [Conventional shadow maps](vortex/replaced/conventional-shadow-map-architecture.md): the theory behind today's receiver fitting |
| Lights in a scene | [Scene lights](vortex/replaced/scene-lights.md), and [the first sketch](vortex/replaced/light_component.md)                     |
