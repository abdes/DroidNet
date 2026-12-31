# Oxygen.Engine roadmap

- **Purpose:** The engine's projects and their milestones: what is done, what
  comes next and what is still to decide.
- **Reviewed:** 2026-12-23

[V0.1](#v01) · [After V0.1](#after-v01) · [Codes](#codes) ·
[To decide](#to-decide) · [The items in full](#the-items-in-full)

The plan of each milestone has the details, and small work stays in the issues.
A project is named by its [code](#codes).

## V0.1

[🌀 Vortex](#-vortex) · [💡 Exposure and lighting](#-exposure-and-lighting) ·
[🏭 Content pipeline](#-content-pipeline) ·
[🔬 Reviews of the pipeline](#-reviews-of-the-pipeline) ·
[📦 Content loader](#-content-loader) · [🌳 Scene](#-scene) ·
[🎳 Physics](#-physics) · [🔁 Runtime](#-runtime) · [📜 Scripting](#-scripting)

### 🌀 Vortex

The new renderer replaces the old ones, and is precise in large worlds.

| Milestone          |     | State            | What it brings                                                                                                                                | Where to read about it                    |
| ------------------ | --- | ---------------- | --------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------- |
| VTX-M00            | ✅  | Done             | The first plan of the renderer                                                                                                                | -                                         |
| VTX-M01            | ✅  | Done             | The core of the renderer and the stages of a frame                                                                                            | [Scene renderer]                          |
| VTX-M02            | ✅  | Done             | Deferred rendering: depth, base pass and motion                                                                                               | [Base pass]                               |
| VTX-M03            | ✅  | Done             | Lights, shadows and post-processing                                                                                                           | [Lighting], [shadows]                     |
| VTX-M04            | ✅  | Done             | Atmosphere, fog, and the first complete image                                                                                                 | [Atmosphere and fog]                      |
| VTX-M05            | ✅  | Done             | Diagnostics, occlusion, translucency, and shadows of every light                                                                              | [Diagnostics], [occlusion]                |
| VTX-M06            | ✅  | Done             | Several views, offscreen images and reduced feature sets                                                                                      | [Several views], [offscreen]              |
| VTX-M07            | ✅  | Done             | The old renderers are gone, and the examples use Vortex                                                                                       | -                                         |
| VTX-M08            | ✅  | Done             | A sky image, and light from it                                                                                                                | [Sky]                                     |
| VX-IBL-01          | ✅  | Done             | The sky lights the scene                                                                                                                      | [Captured sky]                            |
| VX-OCC-04          | ✅  | Done             | The GPU skips what is hidden, in the same frame                                                                                               | [Occlusion]                               |
| VX-GPU-01          | ✅  | Done             | The GPU only reads data that can no longer change                                                                                             | [Descriptor lifetime]                     |
| [VX-DIAG-02]       | ⬜  | Later            | Draw bounds are chosen for each view, and the editor can show them                                                                            | [Design][Diagnostics]; draw bounds [#109] |
| [VX-API-01]        | ⬜  | Later            | No raw pointer in the API of Vortex says less than it should about ownership                                                                  | [#63]                                     |
| [VX-FOG-02]        | ⬜  | Later            | Volumetric fog without flicker, bands or blocky shafts, and without temporal anti-aliasing                                                    | [#20]                                     |
| [VX-VIS-01] ¹      | 🚧  | In&nbsp;progress | A shown light works under a hidden parent, and a view can hide objects. The first works, and lacks tests                                      | [Plan][VX-VIS-01]                         |
| [VX-VIEW-03]       | ⬜  | Later            | Precise far from the origin, with the double-precision scene of [SN-01]                                                                       | [Camera-relative rendering]               |
| [VX-SCENE-01]      | ✅  | Done             | 10,000 meshes and thousands of lights: only what changed is prepared and sent.                                                                | [Plan][VX-SCENE-01], [GPU scene]          |
| VX-MULTIVIEW-01    | ✅  | Done             | Each scenario of the MultiView example has one place of its own, and a panel that says what to try                                            | [MultiView](Examples/MultiView/README.md) |
| [VX-PERF-01]       | ⬜  | Later            | Each pass and each shader is measured, and made as fast as the hardware allows, by every trick that keeps the picture. Three slices, in order | [In full][VX-PERF-01]                     |
| [VX-MATERIAL-01] ² | ⬜  | Later            | Glass, cloth and lacquer are drawn as authored: transmission, thickness, specular colour, sheen, clearcoat and anisotropy                     | [#111], format in [CP-01]                 |
| [VX-LIGHT-01]      | ⬜  | Later            | Area lights are drawn, with their highlights and shadows                                                                                      | [#116], format in [CP-01]                 |
| [VX-MATERIAL-04] ³ | ⬜  | Later            | Materials made of nodes: the engine offers the nodes, and draws what an author builds from them                                               | [In full][VX-MATERIAL-04]                 |
| VX-MATERIAL-03     | ✅  | Done             | One object stands out: it has a tint, a glow or an opacity of its own, an outline, or a silhouette behind what hides it                       | [Effects of one object][VX-MATERIAL-03]   |

1. The editor waits for it to hide objects in a viewport.
2. It needs only the new format of materials, so it can start before CP-01 is
   finished.
3. The Material Editor waits for it, and it waits for SR-02, as every open
   milestone does. It changes the format of materials, as CP-01 does.

### 💡 Exposure and lighting

Light in physical units, and exposure that behaves like a camera.

| Milestone |     | State | What it brings                                              | Where to read about it                |
| --------- | --- | ----- | ----------------------------------------------------------- | ------------------------------------- |
| EX01      | ✅  | Done  | The equations and the rules of exposure                     | [Exposure]                            |
| EX02      | ✅  | Done  | Fixed exposure                                              | [Exposure]                            |
| EX03      | ✅  | Done  | Automatic exposure: measuring and adapting                  | [Exposure]                            |
| EX04      | ✅  | Done  | Exposure of several views, separate or shared               | [Exposure]                            |
| EX05      | ✅  | Done  | High dynamic range through the whole frame, and its speed   | [Post-processing], [exposure results] |
| EX06      | ✅  | Done  | Exposure saved with a scene, cooked, and set by scripts     | [Exposure settings]                   |
| EX07      | ✅  | Done  | Lights in physical units, and thousands of them             | [Lighting], [lighting results]        |
| EX08      | ✅  | Done  | LightBench: a scene with known light, to check the renderer | [LightBench]                          |
| EX09      | ✅  | Done  | Presets and controls of LightBench                          | [LightBench]                          |
| EX10      | ✅  | Done  | The final checks                                            | -                                     |

### 🏭 Content pipeline

Everything that turns a source file into cooked content: importing, cooking, the
formats, the paks, and the tools that do it.

| Milestone |     | State | What it brings                                                                                     | Where to read about it |
| --------- | --- | ----- | -------------------------------------------------------------------------------------------------- | ---------------------- |
| [CP-01] ¹ | ⬜  | Later | The last format changes before the release: textures, materials, material variants and area lights | [Plan][CP-01]          |

1. Its materials wait for the editor's new way of editing a material, which
   comes with emission in ED-MATERIAL-01. It then stops before its last part,
   the scenes, until the positions are in double precision (SN-01): both change
   the format of scenes, and everything is then cooked again only once.

Smaller work, in its issues: the clang-tidy findings of the input import
([#42]), and the documents that still speak of PakGen ([#100]).

#### 🔬 Reviews of the pipeline

R stands for review. The code that imports, cooks, packs and loads content was
cut into seventeen parts. Each part was reviewed whole. Its faults were
corrected, or became issues. [How to review code](rules/code-review.md) keeps
the method.

| Milestone |     | State | The part                                                     | Where to read about it    |
| --------- | --- | ----- | ------------------------------------------------------------ | ------------------------- |
| R1        | ✅  | Done  | Reading and writing files                                    | [Serio]                   |
| R2        | ✅  | Done  | The binary formats                                           | [Packing rules]           |
| R3        | ✅  | Done  | What an asset is, and how it is read                         | [Content]                 |
| R4        | ✅  | Done  | Mounts, which one wins, and checks of dependencies           | [Patch resolution]        |
| R5        | ✅  | Done  | Loading, unloading, and scenes made from assets              | [Loader], [residency]     |
| R6        | ✅  | Done  | Folders of cooked content: write, read, verify               | [Publishing a root]       |
| R7        | ✅  | Done  | Folders of source content, references and imported models    | [Source mounts]           |
| R8        | ✅  | Done  | Import requests, manifests and the analysis of a source file | [Import planner]          |
| R9        | ✅  | Done  | Running an import: progress, cancellation, reports           | [Asynchronous import]     |
| R10       | ✅  | Done  | Textures                                                     | [Textures]                |
| R11       | ✅  | Done  | glTF and FBX models, and nodes that keep their identity      | [Scenes]                  |
| R12       | ✅  | Done  | Geometry, buffers and materials                              | [Geometry], [materials]   |
| R13       | ✅  | Done  | Scenes and physics                                           | [Physics]                 |
| R14       | ✅  | Done  | Scripts, input and audio                                     | [Scripts], [input]        |
| R15       | ✅  | Done  | Building, patching and inspecting a pak                      | [PakTool]                 |
| R16       | ✅  | Done  | The command lines of the tools, and what the SDK promises    | [ImportTool], [Inspector] |
| R17       | ✅  | Done  | The shared code of the tests                                 | [Cooker tests]            |

### 📦 Content loader

Everything that finds, reads and keeps cooked content while a game runs: mounts,
the loader, dependencies and memory.

| Milestone |     | State            | What it brings                                                                                                  | Where to read about it |
| --------- | --- | ---------------- | --------------------------------------------------------------------------------------------------------------- | ---------------------- |
| [CL-01]   | 🚧  | In&nbsp;progress | A scene loads faster: what does not depend on each other is read at the same time. Physics and the proof remain | [Plan][CL-01]          |

### 🌳 Scene

The scene while it runs: nodes, transforms, components and their life.

| Milestone |     | State | What it brings                                                                                                                                                                                             | Where to read about it |
| --------- | --- | ----- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------- |
| [SN-01] ¹ | ⬜  | Later | Positions in double precision, in the scene, in physics and in the file                                                                                                                                    | [Plan][SN-01]          |
| [SN-02]   | ✅  | Done  | Whatever changes in a scene is noted, and C++ refuses any other way. Who keeps something made from it compares one number                                                                                  | [Plan][SN-02]          |
| [SN-03] ² | ⬜  | Later | The scene says why it refuses something, in one way: `Result` with a reason, for nodes, lights, cameras, fog and the environment. A script then gets this reason, where it reads `NOT IMPLEMENTED YET` now | [#282]                 |

1. It waits for visibility (VX-VIS-01), for a renderer that is precise far from
   the origin (VX-VIEW-03), and for the new format of materials and geometry
   (CP-01).
2. It comes after the script API (SR-02).

Smaller work, in its issue: the SDK installs headers that are internal to the
scene ([#103]).

### 🎳 Physics

Bodies, joints, vehicles and soft bodies, and how a scene describes them.

| Milestone |     | State | What it brings                                                                | Where to read about it |
| --------- | --- | ----- | ----------------------------------------------------------------------------- | ---------------------- |
| [PH-01] ¹ | ✅  | Done  | A cooked scene has its physics in every program that plays it, the player too | [In full][PH-01]       |

1. It comes first. [VX-VIS-01] follows, and it has to be done before [SN-01].

### 🔁 Runtime

The loop that runs a game, its host and its player, and how an installed engine
finds its files.

| Milestone |     | State            | What it brings                                                                                                                                                                                                                                                                               | Where to read about it                                                             |
| --------- | --- | ---------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------- |
| RT-07     | ✅  | Done             | The lines of a file that `exec` runs are commands like all others: each is an event, and those that need frames, such as `ngin.step`, work                                                                                                                                                   | [Commands](design/runtime/commands.md#when-it-runs)                                |
| [RT-01]   | ⬜  | Later            | The engine knows whether it runs from its sources, an SDK or a game, and stops guessing its paths. Then the showcase runs from a read-only SDK                                                                                                                                               | [#78], then [#18]                                                                  |
| [RT-08] ¹ | ⬜  | Later            | Pointing at the world: what is under the mouse, a ray from the picture into the scene, and the place of a thing in the picture. One way for scripts, the player and the editor                                                                                                               | [In full][RT-08]                                                                   |
| [RT-10]   | ⬜  | Later            | A game in a PAK: its levels, its logic and the gates between them are described, cooked and played from one file                                                                                                                                                                             | [In full][RT-10]                                                                   |
| [RT-11]   | ⬜  | Later            | A replay begins in the middle of a long level, from a saved state; so would a saved game                                                                                                                                                                                                     | [In full][RT-11]                                                                   |
| RT-09 ²   | 🚧  | In&nbsp;progress | The game comes out the same at any number of pictures, and on a machine without one: all that decides it is in a tick. Hits are answered in the next tick, and motion is smooth between two. A trial measures it first, and why the GPU is idle. It closes [#171], [#179], [#181] and [#274] | [Proposal](design/proposals/frame/README.md), [plan](plan/RT-09-tick-and-frame.md) |

1. Its part for scripts comes after the script API (SR-02).
2. It comes before the physics of SR-02, whose scripts are told of contacts in a
   tick.

Smaller work, in its issue: the clang-tidy findings of the engine loop ([#43]).

### 📜 Scripting

Lua scripts: their API, their life and their errors.

| Milestone |     | State            | What it brings                                                                                                                                                                                                                              | Where to read about it                                                                    |
| --------- | --- | ---------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------- |
| [SR-01]   | ✅  | Done             | No script and no script file can end the game or the engine                                                                                                                                                                                 | [In full][SR-01]                                                                          |
| SR-02     | 🚧  | In&nbsp;progress | Scripting is designed again from the start, and rebuilt on the new design. The script API is made from C++ declarations. Its rules, `Core`, nodes, queries, lights and cameras are there; the other areas move one by one                   | [Design](design/scripting/script-api-generation.md), [plan](plan/script-api-migration.md) |
| [SR-03]   | 🚧  | In&nbsp;progress | A script reads the value of an input action, not only that it changed. The vehicle of the physics demo proves it, with smooth controls that no longer share keys with the camera. The value and the callback are there; the vehicle remains | [#101]                                                                                    |
| [SR-04]   | ⬜  | Later            | Answers that come later, for scripts: one way for all that takes time, such as loading a material                                                                                                                                           | [In full][SR-04]                                                                          |
| [SR-05]   | ⬜  | Later            | Working with the scripts of a running game: Luau in the console, breakpoints, what happens when a script fails, and logs of their own                                                                                                       | [In full][SR-05]                                                                          |
| [SR-06]   | ⬜  | Later            | Changes over time, for scripts: one way for a fade, a door and a light that pulses                                                                                                                                                          | [In full][SR-06]                                                                          |

SR-02 comes before every other open milestone of the engine.

Smaller work, in its issue: the clang-tidy findings of the test that reloads
scripts ([#43]).

## After V0.1

| Milestone      | What it brings                                                  |
| -------------- | --------------------------------------------------------------- |
| [VX-POST-02]   | Temporal super resolution                                       |
| [VX-SHADOW-01] | Virtual shadow maps, after VX-POST-02, sharp in fog too ([#57]) |

## Codes

The projects of the engine. The [rules of codes](../../ROADMAP.md#codes) are the
same in the whole repository.

| Code                                      | Project          | What belongs to it                                                                      |
| ----------------------------------------- | ---------------- | --------------------------------------------------------------------------------------- |
| [VX](#-vortex)                            | Vortex           | The renderer: everything that decides what a pixel looks like, and its cost             |
| [CP](#-content-pipeline)                  | Content pipeline | From a source file to cooked content: importing, cooking, formats, paks and their tools |
| [CL](#-content-loader)                    | Content loader   | From cooked content to memory: mounts, loading, dependencies, residency                 |
| [SN](#-scene)                             | Scene            | Nodes, transforms and components while a game runs                                      |
| [PH](#-physics)                           | Physics          | Bodies, joints, vehicles and soft bodies, and how a scene describes them                |
| [AN](#open-items-of-animation)            | Animation        | Skeletons, clips and deformation                                                        |
| [IN](#open-items-of-input)                | Input            | Keys, mouse and devices, and the actions made of them                                   |
| [SR](#-scripting)                         | Scripting        | Lua scripts: their API, their life and their errors                                     |
| [RT](#-runtime)                           | Runtime          | The engine loop, its host and its player, and how an installed engine finds its files   |
| [GX](#open-items-of-the-graphics-backend) | Graphics backend | The layer over Direct3D 12                                                              |

Four codes are older than this table, and are as permanent:
**[EX](#-exposure-and-lighting)**, exposure and lighting;
**[R](#-reviews-of-the-pipeline)**, the reviews of the content pipeline;
**VTX-M**, the first milestones of Vortex; **EV01**, what the first version of
the editor leaves out. An item keeps the code it was born with. New work on
their subjects takes the code of its project in the table, or the editor's.

## To decide

Everything here is open and belongs to no milestone. Nothing is planned. For
each item the maintainer decides: a proposal, a GitHub issue, or drop it. Then
it leaves this list. What is known is in its issue, or under
[the items in full](#the-items-in-full). **Nothing here has a design**, unless a
link named "Design" leads to it.

### Open items of Vortex

#### Materials and geometry

| Item               |     | Kind         | What it is                                      |
| ------------------ | --- | ------------ | ----------------------------------------------- |
| [VX-GEOMETRY-01]   | 💤  | Put&nbsp;off | Geometry-free renderables                       |
| [VX-OCC-05]        | 💤  | Put&nbsp;off | Cluster culling                                 |
| [VX-OCC-06]        | 💤  | Put&nbsp;off | Mesh-shader raster path                         |
| [VX-TRANS-01]      | 💤  | Put&nbsp;off | Extended translucency                           |
| [VX-FAMILY-01]     | 💤  | Put&nbsp;off | Additional rendering families                   |
| [VX-FOLIAGE-01]    | 💤  | Put&nbsp;off | Grass and plants that bend in the wind          |
| [Virtual geometry] | 📄  | Proposal     | Very dense meshes, from pages of small clusters |

#### Light and shadow

| Item                            |     | Kind         | What it is                                            |
| ------------------------------- | --- | ------------ | ----------------------------------------------------- |
| [EV01-LIGHT-BAKING]             | 💤  | Put&nbsp;off | Mixed/baked lighting                                  |
| [EV01-LIGHT-FINITE-SOURCE]      | 💤  | Put&nbsp;off | Finite directional sources                            |
| [EV01-LIGHT-SKY-ONLY]           | 💤  | Put&nbsp;off | Sky-only lights                                       |
| [EV01-SHADOW-BLEND]             | 💤  | Put&nbsp;off | Blended shadow transmission                           |
| [EV01-SHADOW-HIDDEN]            | 💤  | Put&nbsp;off | Hidden shadow casters                                 |
| [VX-SHADOW-03]                  | 💤  | Put&nbsp;off | VSM shadow transmission                               |
| [VX-INDIRECT-01]                | ❔  | Choice       | AO and reflection ownership                           |
| [Casters behind every receiver] | 👀  | Suspected    | A test of the first design that Vortex does not have. |
| [#66]                           | 💤  | Put&nbsp;off | Contact shadows without steps. It needs VX-POST-02    |

#### Sky and fog

| Item                                  |     | Kind         | What it is                                                                                                                         |
| ------------------------------------- | --- | ------------ | ---------------------------------------------------------------------------------------------------------------------------------- |
| [EV01-ATM-COUNT]                      | 💤  | Put&nbsp;off | More atmosphere contributors                                                                                                       |
| [EV01-CELESTIAL-MOTION]               | 💤  | Put&nbsp;off | Celestial motion                                                                                                                   |
| [EV01-CELESTIAL-SURFACE]              | 💤  | Put&nbsp;off | Celestial surfaces                                                                                                                 |
| [VX-SKY-01]                           | 💤  | Put&nbsp;off | Extended sky lighting                                                                                                              |
| [VX-SKY-02]                           | 💤  | Put&nbsp;off | Sun disk over static skybox                                                                                                        |
| [VX-AP-01]                            | 💤  | Put&nbsp;off | Reflection-view aerial perspective                                                                                                 |
| [Translucent surfaces get no fog]     | 🐞  | Fault        | Only the haze of the atmosphere is on them. Height fog, volumetric fog and local fog are missing. How to see it is in VX-TRANS-01. |
| [#281]                                | 🐞  | Bug          | Local fog disappears when volumetric fog is on                                                                                     |
| [VX-FOG-01]                           | 💤  | Put&nbsp;off | Fog inscattering cubemaps                                                                                                          |
| [Volumetric clouds]                   | 💤  | Put&nbsp;off | `VolumetricCloudsEnvironmentRecord` is loaded with a scene, but no Vortex pass draws clouds.                                       |
| [Fog history behind a moving surface] | 💤  | Put&nbsp;off | Unreal corrects the history of volumetric fog with a conservative depth.                                                           |

#### The final image

| Item            |     | Kind         | What it is                                                                         |
| --------------- | --- | ------------ | ---------------------------------------------------------------------------------- |
| [VX-AA-01]      | 💤  | Put&nbsp;off | MSAA, already [#46]                                                                |
| [VX-POST-01]    | 💤  | Put&nbsp;off | Owned bloom, already [#12]                                                         |
| [VX-POST-03]    | 💤  | Put&nbsp;off | Depth of field and motion blur, already [#47]                                      |
| [VX-POST-04]    | 💤  | Put&nbsp;off | Remaining post-processing, already [#47]                                           |
| [White balance] | 💤  | Put&nbsp;off | An optional white balance before the tone curve, checked against reference charts. |

#### Views, speed and proof

| Item                                          |     | Kind              | What it is                                                    |
| --------------------------------------------- | --- | ----------------- | ------------------------------------------------------------- |
| [VX-OVERLAY-01]                               | 🧩  | Partly&nbsp;built | World-space editor overlays                                   |
| [VX-VIEW-02]                                  | 💤  | Put&nbsp;off      | Advanced view execution                                       |
| [VX-RECORD-01]                                | 💤  | Put&nbsp;off      | Multi-threaded command recording                              |
| [VX-PIPELINE-01]                              | ⬜  | Later             | A scene is shown when its shaders are ready                   |
| [VX-OFFSCREEN-01]                             | 🔍  | Unproven          | Headless lifecycle                                            |
| [A view's depth prepass setting does nothing] | 🐞  | Fault             | `depth_prepass_mode` in `CompositionView.h:55` is never read. |
| [VX-CPU-01]                                   | 💤  | Put&nbsp;off      | Exposure CPU cost                                             |
| [VX-UPLOAD-01]                                | ❔  | Choice            | UploadPlanner ownership                                       |
| [VX-QUAL-01]                                  | 🔍  | Unproven          | Allocation-failure coverage                                   |
| [VX-EVIDENCE-01]                              | 🔍  | Unproven          | Reproducible baselines                                        |
| [Direct upload]                               | 📄  | Proposal          | Texture data read straight into upload memory                 |

### Open items of the engine core

The loop, its modules and its time, which scene it runs, and who may run which
command.

| Item    |     | Kind         | What it is                                                                               |
| ------- | --- | ------------ | ---------------------------------------------------------------------------------------- |
| [#275]  | 🐞  | Bug          | A critical module that fails does not stop the engine                                    |
| [#276]  | 🐞  | Bug          | Examples update the scene a second time in a frame                                       |
| [#279]  | 🐞  | Bug          | Whoever plays a shipped game can see and run the commands for developers. It needs RT-01 |
| [RT-06] | 💤  | Put&nbsp;off | A game goes from one scene to another, and decides which it keeps                        |

### Open items of remote control

What an agent, a test or a tool still lacks when it drives a running game. It
can see the picture, play, stop the time and follow the events. It cannot look
behind the picture. RT-02 and RT-04 stand on their own, and RT-02 brings the
most.

| Item    |     | Kind         | What it is                                               |
| ------- | --- | ------------ | -------------------------------------------------------- |
| [RT-02] | 💤  | Put&nbsp;off | Kinds of scripts, and debug scripts that a program sends |
| [RT-03] | 💤  | Put&nbsp;off | What only a debug script may do                          |
| [RT-04] | 💤  | Put&nbsp;off | A layout of views, described as data                     |
| [RT-05] | 💤  | Put&nbsp;off | A server that offers all of this to agents through MCP   |

### Open items of the content pipeline

| Item                                               |     | Kind              | What it is                                                                                                                                                        |
| -------------------------------------------------- | --- | ----------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| [#140]                                             | 🐞  | Bug               | Cooking a script rewrites the script table in place. An interrupted cook leaves a root that does not mount                                                        |
| [#147]                                             | 🐞  | Bug               | A cooked script parameter can hold leftover memory                                                                                                                |
| [#148]                                             | 🐞  | Bug               | Six cooked records have a flags field without any flag                                                                                                            |
| [#153]                                             | 🐞  | Bug               | A forced packed image fails when it is missing                                                                                                                    |
| [#154]                                             | 🐞  | Bug               | glTF glass thickness above 1 is lost                                                                                                                              |
| [#155]                                             | 🐞  | Bug               | FBX loses the tiling of a shared roughness image                                                                                                                  |
| [#157]                                             | 🐞  | Bug               | A grid fade that its schema allows is refused                                                                                                                     |
| [#186]                                             | 🐞  | Bug               | A progress callback that throws fails a model import                                                                                                              |
| [#187]                                             | 🐞  | Bug               | A job that starts as another ends can make both fail                                                                                                              |
| [#188]                                             | 🐞  | Bug               | A patch carries all physics payloads, also unchanged ones                                                                                                         |
| [#189]                                             | 🐞  | Bug               | A run refused at the start leaves the old PakTool report                                                                                                          |
| [#190]                                             | 🐞  | Bug               | The error for a missing script does not name it                                                                                                                   |
| [#191]                                             | 🐞  | Bug               | Cooking a folder while it is packed can fail the pack                                                                                                             |
| [#192]                                             | 🐞  | Bug               | Two checks of a pak plan are quadratic                                                                                                                            |
| [#193]                                             | 🐞  | Bug               | Packing a pak again loses the fields of audio rows                                                                                                                |
| [#194]                                             | 🐞  | Bug               | Preparing physics data holds up all other imports                                                                                                                 |
| [#195]                                             | 🐞  | Bug               | An HDR image under a colour preset is read as sRGB                                                                                                                |
| [#196]                                             | 🐞  | Bug               | Tone mapping loses dark shades                                                                                                                                    |
| [#197]                                             | 🐞  | Bug               | An sRGB panorama is not averaged as light                                                                                                                         |
| [#198]                                             | 🐞  | Bug               | Textures that the renderer cannot show cook without a warning                                                                                                     |
| [#199]                                             | 🐞  | Bug               | Some texture settings are lost without a message                                                                                                                  |
| [#200]                                             | 🐞  | Bug               | `batch` hides the warnings of jobs that succeed                                                                                                                   |
| [#201]                                             | 🐞  | Bug               | The usual mip filter differs with and without a preset                                                                                                            |
| [#202]                                             | 🐞  | Bug               | A texture descriptor cannot state a largest size                                                                                                                  |
| [#203]                                             | 🐞  | Bug               | `force_rgba` does nothing; a failed texture is reported twice                                                                                                     |
| [#204]                                             | 🐞  | Bug               | A buffer fault does not say which buffer or view it is in                                                                                                         |
| [#205]                                             | 🐞  | Bug               | Buffer uses and formats are written as numbers                                                                                                                    |
| [#206]                                             | 🐞  | Bug               | Buffer names that differ only in case are found too late                                                                                                          |
| [#207]                                             | 🐞  | Bug               | A packed image is recognised by how its name is written                                                                                                           |
| [#208]                                             | 🐞  | Bug               | An image is not checked against the material slot that uses it                                                                                                    |
| [#209]                                             | 🐞  | Bug               | A glTF specular-glossiness material turns white                                                                                                                   |
| [#210]                                             | 🐞  | Bug               | Material faults that the schema cannot find have no place in the file                                                                                             |
| [#211]                                             | 🐞  | Bug               | A material descriptor can state a shader hash that nothing checks                                                                                                 |
| [#212]                                             | 🐞  | Bug               | A mesh without a good triangle fails the whole model                                                                                                              |
| [#213]                                             | 🐞  | Bug               | A surface left without triangles fails the import at publication                                                                                                  |
| [#214]                                             | 🐞  | Bug               | A glTF mesh loses all its normals when one primitive has none                                                                                                     |
| [#215]                                             | 🐞  | Bug               | The bounds of a described geometry are not compared with its points                                                                                               |
| [#216]                                             | 🐞  | Bug               | A mesh view may end within a triangle                                                                                                                             |
| [#217]                                             | 🐞  | Bug               | An LOD policy is not compared with the number of LODs                                                                                                             |
| [#218]                                             | 🐞  | Bug               | A described geometry reports only the first fault                                                                                                                 |
| [#219]                                             | 🐞  | Bug               | A described geometry drops two names without a word                                                                                                               |
| [#220]                                             | 🐞  | Bug               | Two input names that differ only by case are found at publication                                                                                                 |
| [#221]                                             | 🐞  | Bug               | An input source reports only the first of some faults                                                                                                             |
| [#224]                                             | 🐞  | Bug               | The environment of a described scene has no usual values and hardly any ranges                                                                                    |
| [#225]                                             | 🐞  | Bug               | A described scene reports only the first fault                                                                                                                    |
| [#226]                                             | 🐞  | Bug               | A fault of a whole scene does not say where it is                                                                                                                 |
| [#227]                                             | 🐞  | Bug               | `name` and `references` of a described scene have no effect                                                                                                       |
| [#228]                                             | 🐞  | Bug               | One camera that makes no sense fails the whole model                                                                                                              |
| [#229]                                             | 🐞  | Bug               | Dropping empty nodes takes children away from a turned ancestor                                                                                                   |
| [#230]                                             | 🐞  | Bug               | Dropping a hidden empty node shows its children                                                                                                                   |
| [#231]                                             | 🐞  | Bug               | A slanted node transform loses its slant without a warning                                                                                                        |
| [#232]                                             | 🐞  | Bug               | Scripts are accepted on the scene of an imported model                                                                                                            |
| [#233]                                             | 🐞  | Bug               | A script that is taken out of the script file stays in the scene                                                                                                  |
| [#234]                                             | 🐞  | Bug               | Inserting a scene node puts a script on the wrong node                                                                                                            |
| [#235]                                             | 🐞  | Bug               | Each cook of an embedded or compiled script stores its bytes again                                                                                                |
| [Cooker tests that can wait for ever]              | 🐞  | Fault             | 25 waits in six test files have no time limit, 14 of them in `AsyncImportService_functional_test.cpp`.                                                            |
| [A missing library asset is named by key only]     | 🐞  | Fault             | A pak build that lacks an asset of a library does not say which library.                                                                                          |
| [Two tools read cooked content past the file port] | 🐞  | Fault             | PakDump, and the Inspector's inventory report.                                                                                                                    |
| [No warning for content that uses a local mount]   | 🧩  | Partly&nbsp;built | Such content cannot be opened on another machine.                                                                                                                 |
| [Three reviews without a record]                   | 🔍  | Unproven          | R1 (reading and writing files), R2 (binary formats) and R7 (source folders and references) were corrected, but nobody recorded which findings were closed.        |
| [More from PakTool]                                | 💤  | Put&nbsp;off      | Commands that only plan or only validate, a richer terminal display, more outputs for other programs than the build report, and building several paks in one run. |
| [#128]                                             | 💤  | Put&nbsp;off      | Cooking again keeps the numbers of the resources                                                                                                                  |
| [#122]                                             | 💤  | Put&nbsp;off      | One owner for the temporary folders of the tests. The cooker has most of them                                                                                     |
| [Pak compression]                                  | 📄  | Proposal          | Smaller paks that the GPU can decompress                                                                                                                          |
| [Pak signing]                                      | 📄  | Proposal          | Prove who built a pak and that it is intact                                                                                                                       |
| [Pak format ideas]                                 | 📄  | Proposal          | Loose ideas                                                                                                                                                       |

### Open items of the content loader

| Item                     |     | Kind         | What it is                                                                                                 |
| ------------------------ | --- | ------------ | ---------------------------------------------------------------------------------------------------------- |
| [Test coverage]          | 🔍  | Unproven     | Critical tests that are missing                                                                            |
| [#164]                   | 🐞  | Bug          | One bad physics file stops every scene                                                                     |
| [#144]                   | 🐞  | Bug          | Loading an asset can read texture descriptors on the engine thread, when they are in a loose cooked source |
| [Eviction and residency] | 👀  | Suspected    | Review it, fix it, rewrite its design                                                                      |
| [#124]                   | 💤  | Put&nbsp;off | Cancel the load of one asset                                                                               |
| [#125]                   | 💤  | Put&nbsp;off | Read a part of a large asset                                                                               |
| [#126]                   | 💤  | Put&nbsp;off | Show what depends on what among the loaded assets                                                          |
| [#127]                   | 💤  | Put&nbsp;off | Measure how fast assets load                                                                               |

### Open items of the scene

| Item                   |     | Kind         | What it is                                                                            |
| ---------------------- | --- | ------------ | ------------------------------------------------------------------------------------- |
| [#150]                 | 🐞  | Bug          | A late patch mixes versions                                                           |
| [#249]                 | 🐞  | Bug          | Changes of an instance that contradict each other pass the cook, and the lamp is dark |
| [#250]                 | 🐞  | Bug          | Hiding an instanced node also moves it back                                           |
| [#251]                 | 🐞  | Bug          | An instance is made although its root is gone or taken                                |
| [#252]                 | 🐞  | Bug          | An issue does not say why a light is refused                                          |
| [#253]                 | 🐞  | Bug          | Instanced scenes are loaded one after the other                                       |
| [EV01-NODE-ACTIVATION] | 💤  | Put&nbsp;off | Cross-system activation                                                               |

### Open items of physics

Physics while it runs, and how a scene describes it.

| Item                                    |     | Kind              | What it is                                                         |
| --------------------------------------- | --- | ----------------- | ------------------------------------------------------------------ |
| [#158]                                  | 🐞  | Bug               | Inserting a node moves physics to the wrong one                    |
| [#159]                                  | 🐞  | Bug               | Physics cooks that the game refuses                                |
| [#160]                                  | 🐞  | Bug               | The mass of a body is ignored                                      |
| [#162]                                  | 🐞  | Bug               | Some body and group settings do nothing                            |
| [#165]                                  | 🐞  | Bug               | An instanced scene has no physics                                  |
| [#166]                                  | 🐞  | Bug               | Too many contacts stop the game                                    |
| [#168]                                  | 🐞  | Bug               | A deleted body does not wake its neighbours                        |
| [#169]                                  | 🐞  | Bug               | A ray reports the wrong surface direction                          |
| [#170]                                  | 🐞  | Bug               | Contacts and queries do not name characters                        |
| [#172]                                  | 🐞  | Bug               | One contact is reported many times                                 |
| [#173]                                  | 🐞  | Bug               | The cook accepts two bodies on one node                            |
| [#174]                                  | 🐞  | Bug               | Wrong place below some parents                                     |
| [#176]                                  | 🐞  | Bug               | Tethers are never created                                          |
| [#177]                                  | 🐞  | Bug               | A world boundary is a solid box                                    |
| [Two fields of a soft body do nothing]  | 🐞  | Fault             | Colliding with itself, and scale                                   |
| [Half of a physics material is ignored] | 🐞  | Fault             | Combine modes do nothing, and density is taken for mass.           |
| [Zones]                                 | 🧩  | Partly&nbsp;built | Volumes that notice who enters them                                |
| [#180]                                  | 🧩  | Partly&nbsp;built | Refuse a wrong write, and teleport                                 |
| [#182]                                  | 🧩  | Partly&nbsp;built | Every listener hears of a contact                                  |
| [#183]                                  | 🧩  | Partly&nbsp;built | How hard two objects hit                                           |
| [#184]                                  | 🧩  | Partly&nbsp;built | Complete answers of rays and overlaps                              |
| [VX-MOTION-02]                          | 💤  | Put&nbsp;off      | Soft-body deformation, already [#138]                              |
| [#139]                                  | 💤  | Put&nbsp;off      | Tie a soft body to a rigid one, such as a flag to a pole           |
| [#137]                                  | 💤  | Put&nbsp;off      | Skinned soft bodies, and how far they stretch                      |
| [#136]                                  | 🐞  | Fault             | What is authored for a vehicle is dropped or overwritten           |
| [#267]                                  | 🐞  | Bug               | A shape made by a script loses its settings when it is used        |
| [#268]                                  | 🐞  | Bug               | Scripts get numbers of bodies where they need nodes                |
| [#269]                                  | 🐞  | Bug               | Scripts are offered soft bodies and vehicles that they cannot make |
| [#132]                                  | 🧩  | Partly&nbsp;built | Joints that break. The cook refuses them                           |
| [#134]                                  | 🧩  | Partly&nbsp;built | Joints that start with a motor. The cook refuses them              |
| [#135]                                  | 🧩  | Partly&nbsp;built | Whether joined bodies collide. The cook refuses it                 |
| [#133]                                  | 💤  | Put&nbsp;off      | PhysX as a second backend                                          |

### Open items of scripting

Lua scripts: their API, their life and their errors.

| Item   |     | Kind | What it is                                                                        |
| ------ | --- | ---- | --------------------------------------------------------------------------------- |
| [#236] | 🐞  | Bug  | An external script starts with the parameters of its last cook                    |
| [#241] | 🐞  | Bug  | A script cannot load a second file                                                |
| [#242] | 🐞  | Bug  | The bytecode of every script is hashed several times in each frame                |
| [#244] | 🐞  | Bug  | A script file that is created is noticed at its second save                       |
| [#245] | 🐞  | Bug  | Errors of running scripts never show the line                                     |
| [#246] | 🐞  | Bug  | Diagnostics name the same script in two ways                                      |
| [#247] | 🐞  | Bug  | Two script messages name things of one tool                                       |
| [#248] | 🐞  | Bug  | The type definitions allow `min` and `max` for vectors, and the cook refuses them |
| [#263] | 🐞  | Bug  | Mistakes in a script are answered instead of raised                               |
| [#264] | 🐞  | Bug  | Any text is taken for a material                                                  |
| [#270] | 🐞  | Bug  | Physics has no type definitions                                                   |
| [#271] | 🐞  | Bug  | A script cannot hide a node, make it a root or place an instance                  |
| [#272] | 🐞  | Bug  | Scripts can change the content of the game                                        |

### Open items of animation

Skeletons, clips and deformation. The engine has no animation module yet. Sound
has no project either, and is named here only because one issue holds both.

| Item           |     | Kind         | What it is                                            |
| -------------- | --- | ------------ | ----------------------------------------------------- |
| [VX-MOTION-01] | 💤  | Put&nbsp;off | Skinned and morph rendering and motion, already [#48] |
| [#129]         | 💤  | Put&nbsp;off | Animation and sound as assets                         |
| [Animation]    | 📄  | Proposal     | Skeletons, clips and deformation in a pak             |

### Open items of input

Keys, mouse and devices, and the actions made of them.

| Item                       |     | Kind         | What it is                                                       |
| -------------------------- | --- | ------------ | ---------------------------------------------------------------- |
| [What input cannot do yet] | 💤  | Put&nbsp;off | Gamepads and other devices, with dead zones and response curves. |

### Open items of the graphics backend

The layer over Direct3D 12 that the renderer uses.

| Item                                                |     | Kind  | What it is                                                                     |
| --------------------------------------------------- | --- | ----- | ------------------------------------------------------------------------------ |
| [An API that nobody uses teaches a forbidden thing] | 🐞  | Fault | `ResourceRegistry::Replace` and `UpdateView` have no caller outside the tests. |

## The items in full

A comment in the source marks where a limit is, with the name of its item here,
such as `EV01-SHADOW-BLEND`. It says what is put off and what already works. One
comment stands at each such place, and it goes away when the item is delivered.

The links that are not named "Design" show the code or the document an item
starts from.

### SR-01

**A script cannot end the game.** A script that is wrong gets an error or an
answer, and the game goes on:

| Issue  | What ends the game or the engine                                      | State |
| ------ | --------------------------------------------------------------------- | ----- |
| [#254] | Reading the world position of a node that was moved in the same frame | Done  |
| [#255] | Removing a node that has children                                     | Done  |
| [#256] | A query whose place is gone. It can also search the whole scene       | Done  |
| [#257] | A push that is not a finite number                                    | Done  |
| [#243] | Deleting a folder while scripts are watched                           | Done  |
| [#258] | Removing a joint whose body is gone                                   | Done  |
| [#260] | Using the environment of a scene that is over                         | Done  |
| [#259] | A hull with damaged data                                              | Done  |

A script names a collision shape that the cook has made, and cannot hand over
bytes for the physics engine. The loader compares prepared data with its hash.

Belongs to: Scripting, with parts in the scene and in physics

### SR-04

**Answers that come later.** A script asks for a material, and goes on. The
answer is there some frames later. Loading works like this today, with functions
written by hand for eight kinds of assets: each takes a function of the script,
and calls it in a later gameplay phase, unless the instance has ended.

The [declared script API](design/scripting/script-api-generation.md) has a name
for such a function, `Later<T>`, and no design. Without it, content cannot be
declared, and neither can anything else that takes time, such as [pointing at
the world][RT-08].

**What the design has to settle:**

- how a script writes it: with a function that is called, as today, or in a
  coroutine that waits, so that the next line has the answer. Luau has both, and
  the error, the end of the instance and a pause mean something else in each;
- what a script gets when it fails, and how it hears why;
- whether it can be given up, and what happens to an answer that nobody wants
  any more;
- in which phase the answer arrives, when several arrive at once, and in which
  order;
- what several scripts share that ask for the same thing;
- how the definitions describe it, so that the checker knows the type of the
  answer;
- who may answer, and from which thread.

**It is done when** the functions that load assets are declared in the script
API like all others, and no area needs a mechanism of its own.

Belongs to: Scripting ·
[Functions that are called later](design/scripting/script-api.md#functions-that-are-called-later)
· [Scripts and content](design/scripting/content-scripting-api.md)

### SR-05

**Working with the scripts of a running game.** Four proposals are written, and
belong together:

- [Talking to a running game](design/proposals/script-api-generation/console.md):
  the console gets few words, and Luau does the rest;
- [Debugging a running game](design/proposals/script-api-generation/debugger.md):
  a program stops the game at the frame that it is looking for;
- [When a script fails](design/proposals/script-api-generation/failures.md): who
  hears of it, and who decides what it means;
- [The logs of scripts](design/proposals/script-api-generation/logs.md): each
  author gets their own lines.

**To settle before they start:**

- [RT-02] and [RT-03] describe scripts that a program sends to a paused game.
  The debugger and the console answer the same need, so one of them owns it;
- `logs.md` keeps the logs of the last ten runs. The
  [workspace](design/runtime/workspace.md#decisions) writes a log only when
  somebody asks for it (W-D11). What somebody needs who makes a game decides.

Belongs to: Scripting + Runtime

### SR-06

**Changes over time.** A thing fades out in half a second, a door opens, a light
pulses. Each script does this by hand today: it keeps the time that has passed,
computes a value in each frame, and has to stop in the right moment.

**What the design has to settle:**

- what can change like this: fields of nodes, lights and cameras, and the values
  of materials ([VX-MATERIAL-03]);
- how it runs: straight, or softly at its begin and end;
- what happens when the thing goes, the script ends, or a second change of the
  same field begins;
- whether a script can wait for the end, which is the same question as in
  [SR-04];
- what it does in a pause, and with the time scale.

Belongs to: Scripting · [Hooks](design/scripting/script-instances.md#hooks)

### PH-01

**A scene has its physics in every program that plays it:**

- The physics module loads and starts the physics of a scene. If one part fails,
  nothing stays ([#163]).
- The examples and the player only hand the scene over
  ([L-D6](design/runtime/player.md#decisions)). The examples' own copy of this
  code is gone.
- A body starts where its node is in the world, also when a script attaches it
  ([#185]). A second body on a node is refused.
- Tests go from the documents of a scene to the simulation: they cook a scene
  with a body on a child node, a vehicle and a soft body, and simulate it.

Not included: authoring physics in the editor, which comes after V0.1, and the
physics of a scene that is placed in another one ([#165]).

Belongs to: Physics ·
[Design](design/physics/scene-and-simulation.md#beginning-and-end) ·
[Physics scene](design/physics/physics-scene.md). The original plan is in Git:
`git show fd7811cd5:projects/Oxygen.Engine/design/physics/softbody-vehicle-remediation-plan.md`.

### RT-08

**Pointing at the world.** A person points at the picture, and the program has
to know what is there. Almost every game needs this, and every tool:

| Who         | Does                                                               | Needs                                                  |
| ----------- | ------------------------------------------------------------------ | ------------------------------------------------------ |
| A player    | Clicks a crate, selects ships, says where the crane shall build    | What is under the mouse, and where                     |
| A player    | Aims with a cross in the middle, or with the mouse                 | A ray into the scene, for physics                      |
| A game      | Writes a name over a sailor, points an arrow at a ship out of view | Where a thing is in the picture                        |
| A game      | Shows what can be used, as soon as the mouse is over it            | What is under the mouse, in each frame, and an outline |
| A developer | Clicks a node in the player to look at it in the console           | The same, and the node by its path                     |
| A program   | Asks what is at a place of a picture that it has taken             | The same, by command                                   |
| An editor   | Selects, draws a frame around many, drags the arrows of a gizmo    | All of this, in each of its views                      |

**What is there:**

- **The renderer finds what is seen at a place**, exact to the pixel: the node,
  its surface, and the point in the world. It answers some frames later. It can
  also draw an outline around nodes. Both are only for a program that shows the
  views in its own window (`RequestPublishedRuntimeViewPick`,
  `FindPublishedRuntimeViewOutline`).
- **Physics finds what a ray hits**, at once, for scripts too. It knows bodies
  only.
- **The way from the picture into the scene and back**, for both kinds of
  cameras (`ScreenPointToRay`, `WorldToScreen`), for scripts too. The frame
  knows where the picture of the main view is in the window.
- **Where the mouse is**, for scripts, in the picture of the main view. The
  [design](design/scripting/scene-scripting-api.md#between-the-picture-and-the-scene)
  says how they use it.

**What is missing:**

- **One way for tools.** A tool that needs a ray still computes its own.
- **Which view the mouse is over**, and where in it: a picture can have several,
  some are smaller than the window, and a user interface can lie on top.
- **Picking in the player**, and for scripts.

**What it brings:**

1. Tools use the way between the picture and the scene that the cameras have,
   for each of their views.
2. For scripts: what is seen under the mouse. An outline around it comes with
   [VX-MATERIAL-03].
3. For the player: the node under the mouse gets an outline when a developer
   asks for it, a click takes it, and a command does the same for programs.
4. For editors: the same functions, for each of their views. Nothing that they
   have today gets worse.

**What the design has to settle first:**

- when a script asks the renderer, and when physics. The renderer is exact and
  late, physics is at once and knows only bodies. They can disagree, and an
  author has to know which one answers;
- how a script gets an answer that comes later, and what it is worth when the
  thing under the mouse has moved in the meantime;
- what it costs to ask in each frame, for what follows the mouse;
- what cannot be seen, such as lamps, sounds and empty nodes.

**It is done when** each row of the first table works, in a view that fills the
window and in one that does not, with a perspective camera and one without.

Belongs to: Runtime + Vortex + Input + Scripting ·
[Pick](src/Oxygen/Vortex/Types/ViewPick.h) ·
[Outline](src/Oxygen/Vortex/Types/ViewOutline.h) ·
[Cameras](src/Oxygen/Scene/Camera/Perspective.h)

### VX-SCENE-01

**The GPU scene.** Shapes, draws and lights stay on the GPU, all views share
them, and only what changed is written. All of its fourteen slices are done: the
index pool of Nexus, lighting from clusters, the shadow maps of lights in one
job, one owner for all textures, materials and meshes, the pass that writes only
the rows that changed, the places of shapes, the choice of their LODs, draws
that are made once for all views, the passes of a view and its shadows, which
draw from them, lights that are made once, the search for outdated shadows, and
shadow maps in which what stands still is not drawn again. A scene with 4,000
shapes and 1,000 lights now takes 0.03 ms on the CPU when nothing moves, and 1
ms when everything does. All tests of the engine passed. The [plan][VX-SCENE-01]
has all slices, with their order and state.

VX-PERF-01 and [VX-VIEW-03] no longer wait for it. [VX-MATERIAL-01] and
[VX-LIGHT-01] do not either, but still need the formats of [CP-01].

Belongs to: Vortex · [Design](design/vortex/gpu-scene/README.md) ·
[Index pool](src/Oxygen/Nexus/Docs/index-pool.md) ·
[Handling changes](design/vortex/gpu-scene/handling-changes.md) ·
[How lights are found](design/vortex/lighting-decisions.md#d7--how-lights-are-found)

### VX-MATERIAL-04

**Materials made of nodes.** Today a material is a fixed set of values and
images, and the shader reads them in one place. The Material Editor needs
materials that an author builds from nodes. The engine offers the nodes, turns
what is built from them into shaders, and draws it.

**What it must make possible:**

- A material of forty nodes looks the same in the preview, in the scene and in
  the game, and in the shadow of a cut-out.
- The materials that exist today stay as they are.
- The editor asks for the result of one node, to show it in the preview.
- A fault names the node it is in. The rest of the scene is still drawn.
- A node that changes becomes a new version, so a saved material never looks
  different by surprise.

**What the design has to settle:**

- when the shaders are made: while editing, when cooking, or both. A game does
  not make them;
- how the format holds a graph and its shaders, and whether it changes in the
  same window as [CP-01], so that everything is cooked again only once;
- how many shaders a project gets, and what a scene shows until they are ready
  ([VX-PIPELINE-01]);
- how patterns such as noise fade with distance instead of flickering;
- how the nodes meet the surfaces of [VX-MATERIAL-01], such as glass and cloth.

Belongs to: Vortex, with the formats of the content pipeline

### VX-PERF-01

**Passes and shaders at full speed.** The order of the stages is right, and what
each of them does inside has never been looked at as a whole. For each pass, in
the order of what it costs in New Sponza, the city and the many-light recipes:

1. What does it cost, and what should it cost? Counted in reads, samples,
   overdraw, waves and barriers, and not only in milliseconds.
2. What do other engines do in this pass, from their source and their talks?
3. Which tricks fit: half resolution, checkerboard, tiles sorted by what they
   need, early out, 16-bit math, async compute, fewer samples with a filter over
   time, a cheaper shader far away?
4. Each one is built, measured, and kept only when it is faster and the picture
   holds against the reference images.

The order, one slice for each. There is no plan yet:

| #   | Slice                                      | When                              | Why there                                                                                           | State    |
| --- | ------------------------------------------ | --------------------------------- | --------------------------------------------------------------------------------------------------- | -------- |
| 1   | The filter of point shadows                | Any time: it is in one shader now | Most of the 17.7 of 29.5 ms that lighting takes in New Sponza. The better filter alone added 5.9 ms | ⬜ Later |
| 2   | The shadow maps of the sun                 | Any time                          | 1.5 of the 5.2 ms of the city, in each frame                                                        | ⬜ Later |
| 3   | Every other pass, the most expensive first | After the first two               | They read the GPU scene now, so what was measured before it is no longer true                       | ⬜ Later |

Known already: the copies of still shadow maps take about half of the CPU time
of local shadows, which is only just at its target
([#278](https://github.com/abdes/DroidNet/issues/278)).

Belongs to: Vortex · [Results so far](src/Oxygen/Vortex/Benchmarks/results.md) ·
[Compared with Unreal](design/vortex/deferred-lighting.md#93-compared-with-unreal-engine-57)

### VX-GEOMETRY-01

**Geometry-free renderables.** Define a preparation/publication path before
extending the mesh extractor to non-mesh items.

Belongs to: Scene preparation ·
[Prefilter](src/Oxygen/Vortex/ScenePrep/SceneStages.cpp)

### VX-OCC-05

**Cluster culling.** Sequenced after VX-OCC-04; scope and design in the
occlusion LLD.

Belongs to: Occlusion ·
[Design](design/vortex/occlusion.md#91-cluster-culling-through-vertex-pulling-vx-occ-05)

### VX-OCC-06

**Mesh-shader raster path.** Needs graphics-layer mesh pipelines; prerequisites
in the occlusion LLD.

Belongs to: Occlusion + Graphics ·
[Design](design/vortex/occlusion.md#92-mesh-shader-raster-path-vx-occ-06)

### VX-TRANS-01

**Extended translucency.** Plan lightweight lighting/fog controls,
separate/post-DOF composition, richer sorting, OIT,
velocity/transmission/colored shadows and draw merging. Refraction, water and
hair are in VX-FAMILY-01.

**A fault to correct first: translucent surfaces get almost no fog.** Only the
haze of the atmosphere is on them. Height fog, volumetric fog and local fog are
missing, deferred and forward. So glass in the distance stands out of the fog
around it, and the farther it is, the more.

How to see it, in Release:

```powershell
./tools/cli/oxyrun.ps1 oxygen-examples-multiview -BuildTree build-ninja -Config Release -- --scenario fog-on-each-path
```

The [cards](Examples/MultiView/README.md#fog-on-each-path) there are half opaque
and half translucent. Both halves shine in the same color, and are at the same
height and distance. Hold each step with `multiview.step <number>`:

| Step                            | What is right | Seen on 2026-12-27                                                                                                           |
| ------------------------------- | ------------- | ---------------------------------------------------------------------------------------------------------------------------- |
| 1 Clear air                     | No seam       | No seam, from 5 m to 2 km                                                                                                    |
| 2 Thick haze of the atmosphere  | No seam       | No seam. At 2 km, both halves are clearly in the haze                                                                        |
| 3 Height fog                    | No seam       | A seam that grows with the distance. At 2 km the opaque half is gone in the fog, and the translucent half is as in clear air |
| 4 Height fog and volumetric fog | No seam       | The same                                                                                                                     |
| 5 Local fog                     | No seam       | The patch is on the opaque half of the card in the middle, and missing on the translucent half                               |
| 6 All of it                     | No seam       | The same as 3 and 5                                                                                                          |

The cause: opaque surfaces get all of it in stage 15, in
`EnvironmentLightingService::RenderSkyAndFog`. Translucent ones are drawn after
it, in stage 18, and have to put it on themselves. `ForwardMesh_PS.hlsl` calls
only `ComputeAerialPerspective`. The functions for the rest are there, and only
stages 14 and 15 use them: `EvaluateExponentialHeightFog` in `HeightFog.hlsli`,
`SampleIntegratedVolumetricFog` and `ComposeFogResults` in
`VolumetricFogSampling.hlsli`, and `EvaluateLocalFogVolumesAtPixel` in
`LocalFogVolumePixel.hlsli`.

It is corrected when no step has a seam, in both views, and a GPU test compares
an opaque and a translucent surface in each kind of fog. Whatever draws a
translucent surface needs the fog of its own view, also for offscreen images,
and nothing of it when the view leaves out the environment.

Belongs to: Translucency ·
[Scope](design/vortex/translucency.md#32-out-of-scope) ·
[Sorting](src/Oxygen/Vortex/ScenePrep/ViewDraws.cpp)

### VX-FAMILY-01

**Additional rendering families.** Select separate milestones for geometry
virtualization; decals/material composition; GI/SSR/probes; clouds/heterogeneous
volumes; water, hair, distortion and light shafts.

Belongs to: Future renderer milestones ·
[PRD](design/vortex/requirements.md#10-deferred-to-later-phases)

### VX-FOLIAGE-01

**Grass and plants that bend in the wind**, with shadows that bend with them.
The maintainer wants this one day. What was found on 2026-12-27, while the
shadows of local lights were moved to the
[GPU scene](design/vortex/gpu-scene/README.md):

- A material can only shift a whole part, by one vector for each draw
  (`ResolveMaterialWpoOffset` in `VelocityPublications.hlsli`). No shader bends
  a mesh vertex by vertex.
- The depth pass, the base pass and all shadow passes place their vertices with
  the same function (`MeshPosition.hlsli`), so a picture and its shadows agree.
- Whoever changes the form of a shape has to say so, and how much room it needs.
  Otherwise the shadow map of a local light beside it stays as it was.
  `ChangedShapes` is the place for this, whatever the reason: a material, a
  skeleton or cloth.
- Grass that waves beside a local light makes the map of this local light change
  in each frame. The
  [still map](design/vortex/gpu-scene/shadow-maps.md#when-a-light-has-two-maps)
  keeps this cheap: ground and walls are copied, and only the grass is drawn.
- Nothing was looked at for the number of blades, how they are authored, or how
  the wind is described.

Belongs to: Vortex · Beside it: [VX-MOTION-01], [VX-MOTION-02]

### EV01-LIGHT-BAKING

**Mixed/Baked light authoring and production.** The native mobility enum names
these workflows but does not supply a V0.1 light-baking pipeline. V0.1 authors
realtime lights; canonical source does not expose an ineffective mobility
choice. Future baking needs bake products, invalidation, runtime composition and
a complete authoring/publication workflow before those choices become available.

Source boundary: [LightCommon.h](src/Oxygen/Scene/Light/LightCommon.h).

Next step: Deliver baking, invalidation and runtime products with their
authoring workflow.

Belongs to: Lighting + authoring

### EV01-LIGHT-FINITE-SOURCE

**Finite-source directional shading and variable shadow softness.** Current
angular diameter controls the analytic atmosphere disk. Conventional shadows
retain the existing fixed 3×3 PCF filter; directional surface shading does not
derive finite-source specular broadening from this angle. V0.1 labels the
control Atmosphere Disk Diameter and shows it for assigned atmosphere
contributors. Future finite-source shading requires a separate renderer contract
and reference images; the stored angular size alone does not implement those
effects. With virtual shadow maps, the same angular size sets SMRT shadow
softness
([VSM-D12](design/proposals/virtual-shadow-maps/README.md#2-decisions)); the
control's label changes with that slice.

Source boundary:
[DirectionalLight.h](src/Oxygen/Scene/Light/DirectionalLight.h). Existing shadow
scope: [shadow service](design/vortex/shadow-service.md).

Next step: Add finite-source directional surface shading. VSM lights get shadow
softness from the authored angular size in VX-SHADOW-01; conventional maps keep
fixed 3×3 PCF.

Belongs to: Lighting

### EV01-LIGHT-SKY-ONLY

**Authored sky-only light contribution.** The V0.1 Affects Scene gate controls
all contribution; an atmosphere assignment additionally opts a light into sky
systems. A future sky-only mode needs explicit destination semantics and
consistent consumers. Both atmosphere slots participate in the delivered
direct-light path; a sky-only contribution mode remains a separate authoring
extension.

Source owners: [LightCommon.h](src/Oxygen/Scene/Light/LightCommon.h),
[DirectionalLight.h](src/Oxygen/Scene/Light/DirectionalLight.h),
[DirectionalLightResolver.cpp](src/Oxygen/Scene/Light/DirectionalLightResolver.cpp),
[SceneRenderer.cpp](src/Oxygen/Vortex/SceneRenderer/SceneRenderer.cpp).

Next step: Define authored sky contribution independent of direct scene
lighting.

Belongs to: Scene + Lighting

### EV01-SHADOW-BLEND

**Shadow casting by alpha-blended materials.** Opaque/masked shadow routing and
masked alpha clipping already exist. Blend needs an explicit
opacity/transmission model; routing it through ordinary opaque depth would give
incorrect shadows. This does not defer rendering blended surfaces or their
receiver effect.

Source owners: [DrawPasses.cpp](src/Oxygen/Vortex/Resources/DrawPasses.cpp),
[ShadowDepthPass.cpp](src/Oxygen/Vortex/Shadows/Passes/ShadowDepthPass.cpp),
[DirectionalShadowDepth.hlsl](src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Services/Shadows/DirectionalShadowDepth.hlsl).

Next step: Define and render alpha-blended shadow transmission.

Belongs to: Materials + Shadows

### EV01-SHADOW-HIDDEN

**Authored Shadows Only / Hidden Shadow mode.** V0.1 authored Hidden suppresses
geometry and its casting. Visible casters that no camera sees do cast shadows;
editor-only Hide removes geometry and its casting from editing views only.
Neither is an authored hidden-shadow mode.

Source owners: [node flags](src/Oxygen/Scene/Types/Flags.h),
[RenderableComponent.h](src/Oxygen/Scene/Detail/RenderableComponent.h),
[what is prepared to be drawn](src/Oxygen/Vortex/ScenePrep/SceneStages.cpp).

Next step: Define an authored mode for hidden geometry that still casts shadows.

Belongs to: Scene + Shadows

### VX-SHADOW-03

**VSM shadow transmission.** After VX-SHADOW-01: light transmission through
translucent and subsurface receivers, once those shading models exist
(VX-MATERIAL-01).

Belongs to: ShadowService ·
[VSM design](design/proposals/virtual-shadow-maps/README.md#11-what-this-covers)

### VX-INDIRECT-01

**AO and reflection ownership.** Choose ScreenSpaceAO resource ownership and the
first reflection increment after sky-light activation: SSR, captures or another
bounded step.

Belongs to: IndirectLighting ·
[Decisions](design/vortex/indirect-lighting-service.md#future-families)

### Casters behind every receiver

The [first cascade design](design/vortex/replaced/cascaded-shadow-maps.md)
rejects a caster that lies wholly behind the visible receivers. Vortex uses the
receiver mask without that depth test. It is not known whether the test was left
out on purpose.

### EV01-ATM-COUNT

**More than two atmospheric directional contributors.** V0.1 supports Primary
and Secondary, including two suns or sun and moon. Expanding the count requires
coherent scene/schema, GPU payload, LUT/pass and shader changes; increasing one
constant is insufficient.

Source owners: [DirectionalLight.h](src/Oxygen/Scene/Light/DirectionalLight.h),
[DirectionalLightResolver.cpp](src/Oxygen/Scene/Light/DirectionalLightResolver.cpp),
[AtmosphereLightModel.h](src/Oxygen/Vortex/Environment/Types/AtmosphereLightModel.h).

Next step: Extend the coordinated scene/schema, GPU and shader contract beyond
two contributors.

Belongs to: Scene + Environment

### EV01-CELESTIAL-MOTION

**Orbital/calendar-driven celestial motion.** Current directions follow scene
transforms. Future astronomy/controller authoring should drive those transforms;
the light resolver should not accumulate an orbital simulation responsibility.

Source boundaries:
[DirectionalLight.h](src/Oxygen/Scene/Light/DirectionalLight.h),
[DirectionalLightResolver.cpp](src/Oxygen/Scene/Light/DirectionalLightResolver.cpp).

Next step: Drive scene transforms from an orbital/calendar controller.

Belongs to: Scene controllers

### EV01-CELESTIAL-SURFACE

**Lunar/body textures and illuminated phases.** Existing sky code draws analytic
disks with direction, angular size and luminance. V0.1 does not add a lunar
surface map, phase/orientation shading or a body-kind control without an effect.
Secondary is not intrinsically Moon; the existing convenience name does not
implement an astronomical body renderer.

Source owners: [DirectionalLight.h](src/Oxygen/Scene/Light/DirectionalLight.h),
[Sky.hlsl](src/Oxygen/Graphics/Direct3D12/Shaders/Vortex/Services/Environment/Sky.hlsl).

Next step: Add body textures, orientation and illuminated phases.

Belongs to: Environment

### VX-SKY-01

**Extended sky lighting.** Sequence cubemap blending, AO/bent normals, baked
integration, probe arrays and cloud capture after VX-IBL-01.

Belongs to: Environment ·
[Products](design/vortex/cubemap-processing.md#remaining-products)

### VX-SKY-02

**Sun disk over static skybox.** Add a procedural disk overlay when a content
requirement needs it; the static background currently uses a separate path.

Belongs to: Environment ·
[Contract](design/vortex/skybox-static-skylight.md#follow-up-capabilities)

### VX-AP-01

**Reflection-view aerial perspective.** Add reflection-capture resources and
qualify angular/depth mapping; the current camera-volume pass fixes
reflection-360 mode to zero.

Belongs to: Environment ·
[Pass](src/Oxygen/Vortex/Environment/Passes/AtmosphereCameraAerialPerspectivePass.cpp)
·
[What the environment has](design/vortex/environment-service.md#11-implemented-coverage-and-remaining-extensions)

### VX-FOG-01

**Fog inscattering cubemaps.** Bind the authored asset, sample it and qualify
the image. Current publication uses an invalid SRV and zero mips. The cubemap is
stored on `Fog`, but the environment lighting service never marks it usable or
binds it.

Belongs to: Environment / height fog ·
[Publication](src/Oxygen/Vortex/Environment/EnvironmentLightingService.cpp)

### Volumetric clouds

`VolumetricCloudsEnvironmentRecord` is loaded with a scene, but no Vortex pass
draws clouds. The editor does not show them for that reason. Cloud capture for
sky lighting is in [VX-SKY-01](#vx-sky-01), and clouds as a rendering family in
[VX-FAMILY-01](#vx-family-01).

### Fog history behind a moving surface

Unreal corrects the history of volumetric fog with a conservative depth. Oxygen
accepted not to do it, so a froxel that a surface crosses may keep some old
light. The [environment design](design/vortex/environment-service.md) records
it. Flicker and banding of the fog are in
[abdes/DroidNet#20](https://github.com/abdes/DroidNet/issues/20).

### VX-AA-01

**MSAA (after Editor V0.1).** Choose the MSAA scope for the deferred renderer,
add multisampled targets/resolve and the reserved editor-primitive lane.

Belongs to: PostProcess + Composition ·
[abdes/DroidNet#46](https://github.com/abdes/DroidNet/issues/46) ·
[The targets kept for editor primitives](design/vortex/multi-view-composition.md#123-editor-primitive-targets)

### VX-POST-01

**Owned bloom (after Editor V0.1).** Implement downsample/upsample,
scene-referred thresholds, checked SceneColor selection, format/lifetime
handling and image-error propagation. Bloom currently forwards an external
texture.

Belongs to: PostProcess ·
[Current path](src/Oxygen/Vortex/PostProcess/Internal/BloomChain.cpp) ·
[The post-processing it joins](design/vortex/post-process-service.md) ·
[abdes/DroidNet#12](https://github.com/abdes/DroidNet/issues/12)

### VX-POST-03

**Depth of field and motion blur (after Editor V0.1).** Plan these rendering
features independently of the aperture/shutter/ISO exposure controls. No Vortex
pass draws either. Aperture and shutter rate affect exposure only.

Belongs to: PostProcess ·
[abdes/DroidNet#47](https://github.com/abdes/DroidNet/issues/47) ·
[The post-processing it joins](design/vortex/post-process-service.md)

### VX-POST-04

**Remaining post-processing (after Editor V0.1).** Color grading LUTs, lens
flare, chromatic aberration, film grain and spatial AA/sharpening; DOF and
motion blur are VX-POST-03.

Belongs to: PostProcess ·
[abdes/DroidNet#47](https://github.com/abdes/DroidNet/issues/47) ·
[The post-processing it joins](design/vortex/post-process-service.md)

### White balance

An optional white balance before the tone curve, checked against reference
charts. The first lighting roadmap asked for it. Nothing in the engine does it.
The original text is in Git:
`git show fd7811cd5:projects/Oxygen.Engine/design/vortex/replaced/physical-lighting-roadmap.md`.

### VX-MOTION-01

**Skinned and morph rendering and motion (with the animation module).**
Animation module, pose and morph producers, deformation execution,
current/previous histories, vertex ABI and native velocity proof. Rigid and
material-WPO histories already work.

Belongs to: Animation + motion producers ·
[abdes/DroidNet#48](https://github.com/abdes/DroidNet/issues/48) ·
[The motion it extends](design/vortex/runtime-motion-producers.md)

### VX-MOTION-02

**Soft-body deformation.** Define the physics-to-renderer deformation/history
contract when soft-body rendering is selected. Current physics output is rigid
node poses.

Belongs to: Physics + motion producers ·
[abdes/DroidNet#138](https://github.com/abdes/DroidNet/issues/138) ·
[What moves today](design/vortex/runtime-motion-producers.md#33-runtime-coverage)

### EV01-NODE-ACTIVATION

**Generic node activation across systems.** V0.1 visual flags do not disable
camera use or promise simulation/script/physics lifecycle changes. Native handle
liveness and existing script-slot activation already have their own meanings.
Future generic activation needs a deliberate cross-system contract; it must not
be implemented by reinterpreting visibility or editor runtime-loaded state.

Source owners: [node flags](src/Oxygen/Scene/Types/Flags.h),
[SceneFlags.h](src/Oxygen/Scene/SceneFlags.h),
[SceneNode.h](src/Oxygen/Scene/SceneNode.h),
[Scene.cpp](src/Oxygen/Scene/Scene.cpp).

Next step: Define lifecycle semantics distinct from visibility and native handle
lifetime.

Belongs to: Scene

### Zones

A zone notices who enters it and lets them pass. The support for it is
unfinished, and there are two half-built ways to have one:

- **A body that is a sensor.** A scene can hold one, as a collider or a rigid
  body with `is_sensor`. It only reports who enters and leaves.
- **An area** (`IAreaApi`). It was meant to change gravity and damping inside,
  but does not do so yet. No scene, script or game code can create one. It
  ignores its layer and mask, and what it reports names no node.

To decide: which of the two remains, how an author makes a zone, and whether
rays, sweeps and overlaps leave zones out, as
[contact and queries](design/physics/contact-and-queries.md#zones) says for now.

### Asset loader test coverage

The [asset loader](design/content/asset-loader.md) promises more than its tests
prove. Except for [#144], the code does these things, but nothing would show
that a change broke them. The first ones would do the most harm:

- **No file is read on the owning thread**, by a load or by a query. A read
  there stops the frames, and no test found the one in [#144].
- **A patch mounted between the decode of an asset and the start of its
  dependencies** does not change what the load gives. A mistake here mixes two
  versions of the content.
- **A mount set committed while a load runs** is refused, and the old mounts
  stay. Only a set prepared for older mounts is tested.
- **The loader on a real event loop**, as the engine runs it. The tests of the
  loader have none, so each payload read blocks. Only a pak source is tested
  with a loop, alone.
- **Two separate requests for one asset at the same time** read and decode it
  once.
- **A missing geometry or material** fails the asset that needs it with
  `kDependencyMissing`. Only a missing physics material is tested.
- **A file that cannot be read** fails the load with `std::system_error`.
- **A load without a thread pool, or after a stop,** fails at once, and **a call
  from another thread** stops the process.

The proof that independent reads overlap belongs to [CL-01].

### Eviction and residency

Three steps, in this order:

1. Review the whole of eviction and residency: the cache and its budget, the
   events, and what the renderer does with them.
2. Settle the [suspected issues][residency issues], and fix the critical ones.
   The worst: when a budget is set, the GPU memory of an object that the cache
   refused is never released.
3. Rewrite [the document][residency] completely, as a true design document.

### Half of a physics material is ignored

A physics material is authored and cooked with a static and a dynamic friction,
a restitution, a density, and how friction and restitution combine when two
bodies touch. When a scene is loaded
(`Examples/DemoShell/Services/SceneLoaderService.cpp`):

- the two combine modes are not read;
- the larger friction is used for both;
- a body whose mass is not authored gets the density as its mass in kilograms,
  whatever its size (`desc.mass_kg = max(…, material_desc.density)`);
- a mesh or a height field has one material, not one for each part.

### Two fields of a soft body do nothing

`self_collision` is authored and cooked, and is only written to the log when a
scene is loaded (`SceneLoaderService.cpp:1584`). The scale of a soft body is
always 1 (`SceneLoaderService.cpp:1516`).

### What input cannot do yet

Gamepads and other devices, with dead zones and response curves. Input for each
player. Changing keys while the game runs. A chain of modifiers: negate,
swizzle, dead zone, smoothing. Options that a trigger has in the engine and an
input file cannot say: a pulse that fires at once, or only so many times, and a
hold that goes on firing. The steps of a combo say what completes them with a
number, and need words. The [input README](src/Oxygen/Input/README.md) describes
each.

### VX-OVERLAY-01

**World-space editor overlays.** Implement primitive producers/rasterization and
the reserved MSAA composition contract for the depth-aware and foreground lanes.

Belongs to: Composition / editor primitives ·
[Overlay intent](src/Oxygen/Vortex/CompositionView.h) ·
[Design](design/vortex/multi-view-composition.md#12-overlay-architecture)

### VX-VIEW-02

**Advanced view execution.** Scope multi-GPU, per-view dynamic resolution,
broader show flags and XR multiview as separate increments. Mobile is outside
the desktop PRD.

Belongs to: Composition ·
[Extensions](design/vortex/multi-view-composition.md#19-non-goals-and-deferred-work)

### VX-PIPELINE-01

**A scene is shown when its shaders are ready.** A player waits for a scene
once, at a loading screen, and never in the middle of the game. The files, the
physics and [the scripts](design/scripting/starting-scripts.md) of a scene are
waited for today. The graphics card is not: the pipeline for a combination of
shaders, material and target is made when something is first drawn with it,
while a picture is recorded. This picture is late.

It becomes much more important with shaders inside materials, because then a
scene brings shaders that no other has, and to compile one can take longer than
many pictures.

It needs a design first: how the renderer finds out which pipelines a scene will
need, before it draws it; how they are made on other threads, and kept from one
start of the program to the next; how a host asks whether all are ready, and how
far they are; and what happens when a script loads or makes a material later, in
the middle of the game.

Belongs to: Vortex + Graphics ·
[Pipeline cache](src/Oxygen/Graphics/Direct3D12/Detail/PipelineStateCache.h) ·
[Play session](src/Oxygen/Player/PlaySession.h)

### VX-RECORD-01

**Multi-threaded command recording.** All command lists are recorded on the main
thread, one after the other. Direct3D 12 allows several threads to record at the
same time, each into its own list. A stage would hand its recording to the
thread pool and wait for it as a [coroutine](design/engine/coroutines.md), so
the order of the stages stays as it is written.

It needs a design first. Measure how much of a frame is recording, and in which
stages. Then settle what one job records (a view, a stage, or a part of its draw
calls), how the lists are submitted in the order of the frame, how the state of
a resource passes from one list to the next, and what recorders may share: the
resource registry has one lock for all.

Belongs to: Vortex + Graphics ·
[Recorder](src/Oxygen/Graphics/Common/CommandRecorder.h) ·
[Registry](src/Oxygen/Graphics/Common/ResourceRegistry.h)

### RT-02

**Kinds of scripts, and debug scripts.** All scripts are alike today, and a
pause shows that this is wrong. A game script still gets `on_scene_mutation` in
a paused frame, so it can go on moving a crane. And no script can open a pause
menu, because gameplay stands still for all of them.

A script gets a **kind**, which says in whose time it lives. The scripting
module asks for its turn in a pause (`TicksWhenPaused`) and gives it only to
those whose time goes on. The engine loop does not change.

| Kind  | Its time   | In a pause             | It lives                                        |
| ----- | ---------- | ---------------------- | ----------------------------------------------- |
| Game  | The game's | It gets no hook at all | On a node, for a session                        |
| Debug | Real time  | It runs                | From the command that sends it until it returns |

A third kind, for scripts of a user interface, comes with the first one that is
needed.

**A debug script** is Lua that a program sends while the game is paused. It uses
the API of the game's scripts, and can also wait for a step and run any
[command](design/runtime/commands.md). So it drives the time: let one step pass,
look, and go on until the crate is below the ground; then take a picture. Steps
have a fixed length, so the same script finds the same thing again. That makes
it a test, too. What it returns is the answer to the command.

`ScriptingModule::ExecuteScript` runs a text already, but only tests use it. It
gets no frame context, so it sees no scene. It gives back no values. It shares
its global variables with the scripts of the game.

A design has to settle:

- where in a paused frame a debug script runs, so that it may change the scene
  and sees the effect in the same frame;
- its own global variables, in the same Lua state;
- a limit for its time. Nothing interrupts an endless loop today;
- what is left of it when it ends, fails or is called off, such as its
  listeners;
- that game scripts lose `on_scene_mutation` in a pause, which the
  [design of scripts](design/scripting/script-instances.md#hooks) promises now.

What happens only in real time, such as a frame that takes too long, is not
found this way.

Belongs to: Runtime + Scripting ·
[Pause](design/engine/pause-and-sessions.md#a-paused-frame) ·
[Scripting module](src/Oxygen/Scripting/Module/ScriptingModule.cpp)

### RT-03

**What only a debug script may do.** The API of the game's scripts finds nodes
and reads where they are. To find a mistake one needs more, which a game should
not have:

- the scripts that run, on which node and in which state, and the fields of
  their `self`;
- everything that is on a node;
- the node at a point of the picture. This comes with [RT-08];
- the times of the processor, by phase. They are only drawn in the
  [overlay](design/runtime/debug-ui.md#times).

It waits for RT-02.

Belongs to: Runtime + Scripting · [Script API](design/scripting/script-api.md) ·
[Renderer](src/Oxygen/Vortex/Renderer.h)

### RT-04

**A layout of views, as data.** One frame can answer several questions at once:
lit from the front, as wires from above, only the shadows from the lamp. The
renderer does this already, and the
[MultiView example](Examples/MultiView/README.md) shows how much it can do. But
views are written in C++, and the player has one.

A small JSON text describes them, checked by a schema like every other file of
the engine. A program sends it with a command, or the player gets it at its
start:

```json
{
  "views": [
    { "name": "front", "camera": "scene" },
    {
      "name": "behind the crane",
      "camera": { "position": [4, 12, 3], "look_at": [0, 0, 2] },
      "mode": "wireframe",
      "show": { "shadows": false },
      "size": [1280, 720]
    }
  ]
}
```

A view says where its camera is, or that it is the one of the scene, and what
differs from the main view: the view mode, the features, the size.
`host.snapshot` takes the picture of any of them by its name, all from the same
frame. The window goes on showing the game, unless the layout gives a view a
place in it.

No script is needed for this, and none should be. A script would only move a
camera from one step to the next, by sending a layout again.

A design has to settle:

- where the cameras live. In a scene of their own, no script of the game finds
  them;
- that a view which is not shown is drawn only in a frame in which somebody asks
  for its picture. Otherwise the times that one measures are not those of the
  game;
- how the pictures of a whole layout are taken from one frame.

It does not wait for RT-02.

Belongs to: Runtime + Vortex · [Host](design/runtime/host.md#the-views) ·
[Views](design/vortex/multi-view-composition.md)

### RT-05

**A server for agents.** Agents speak the Model Context Protocol, and the player
speaks JSON-RPC. A small program between them would offer a few tools: run a
debug script, run a command, take a picture, catch up on the events. It adds no
abilities. It lets agents in that have no shell and no client of their own, and
the user can allow or forbid each tool.

It comes last. With RT-02 it becomes small.

Belongs to: Runtime · [Remote control](design/runtime/remote-control.md)

### RT-06

**A game goes from one scene to another.** The player walks through the outdoor
world and enters a cave. They have cleared it before, so they turn around at
once. Then they cast a spell that takes them to the city.

Only the author of the game knows which scenes are worth keeping: the outdoor
world while the player is in the cave, but not when they are in the city. If the
engine decided this by itself, there would be a loading screen at each door, or
all scenes would stay in memory. So a script does it, when the player goes
through a door or a portal: it loads the next scene, and keeps the last one or
lets it go.

What was found on 2026-12-27:

- No script can load a scene, let it go, or change to another one. The player
  [says the same](design/runtime/player.md#limits).
- The [stage](design/runtime/host.md#the-stage) holds the scene that is shown
  and the next one behind it. When they are swapped, it lets go of the last one.
- The renderer is ready for scenes that are kept, and does not decide which ones
  they are. What it has of a scene stays for as long as the scene is there, and
  goes when it ends
  ([a frame with two scenes](design/vortex/gpu-scene/README.md#a-frame-with-two-scenes)).

Belongs to: Runtime + Scripting · [Host](design/runtime/host.md) ·
[Script API](design/scripting/script-api.md)

### RT-10

**A game in a PAK.** Somebody makes Tower defence: an island, a loading screen,
a city. They describe the game in a file: its name, its levels, where it begins,
and a script with its logic. They cook it, and send one file to a friend. The
friend starts the player with it, and plays.

The script of the game lives as long as the game does, over all levels. So the
gold and the hearts simply stay in it. It also opens the gates between the
levels: a click after "Bravo", eight seconds, a door in a cave. A level that
comes later, even from the network, is one more file, and the player does not
see a difference.

Until then:

- the levels are in the launch file, as
  [`next_levels`](design/runtime/player.md#launch-file), and only in a row;
- a script ends with its level, so it hands over what is left, with
  `oxygen.game:won`.

What it needs:

- an asset for the game, which the cooker, the PAK and all their tools know;
- a script that outlives a scene. Today, the scripts end with the session.

Belongs to: Runtime + Content + Scripting · [Player](design/runtime/player.md) ·
[RT-06]

### RT-11

**A replay begins in the middle of a level.** Somebody has defended the city for
an hour, and wants to see the last minute. The replay begins with the city, and
plays the hour before that minute as fast as it can. This is seconds for a short
level, and minutes for a long one.

With a saved state every few minutes, it would begin close by. The beginning of
each level is such a state already: its path, its dice, and what was given to
it. Within a level, a state has much more: each node with its components, the
variables of each script and what it waits for, the dice, and the physics.

A saved game for players needs the same. So whoever designs one of them designs
both.

Belongs to: Runtime + Scripting + Physics ·
[Replay](design/proposals/replay/README.md)

### VX-OFFSCREEN-01

**Headless lifecycle.** Qualify a supported full-engine headless application/CI
lifecycle using the existing swapchain-free backend fixture.

Belongs to: Renderer integration ·
[Fixture](src/Oxygen/Graphics/Direct3D12/test/Fixtures/OffscreenTestFixture.h)

### A view's depth prepass setting does nothing

`depth_prepass_mode` in `CompositionView.h:55` is never read. The renderer sets
its own, in `SceneRenderer.cpp`.

### VX-CPU-01

**Exposure CPU cost.** Profile remaining cost against the original budgets. I02
1080p active p95/p99 is 0.514935/0.625473 ms versus the 0.15/0.30-ms target;
qualify broader CPU scaling.

Belongs to: Exposure + Graphics ·
[Budgets](src/Oxygen/Vortex/Benchmarks/results.md#budgets) ·
[Results](src/Oxygen/Vortex/Benchmarks/results.md#sharing-command-recording-and-bindings)

### VX-UPLOAD-01

**UploadPlanner ownership.** Decide whether the shared abstraction belongs in
Graphics, then migrate owners and callers together.

Belongs to: Vortex + Graphics ·
[Planner](src/Oxygen/Vortex/Upload/UploadPlanner.h)

### VX-QUAL-01

**Allocation-failure coverage.** In Debug, the constructor of `_Hash_vec` in the
Microsoft library allocates a 16-byte checked-iterator proxy and cannot report a
failure, so the registration-construction OOM tests skip every allocation of
that size. Tell the proxies apart from other allocations of the same size.
Preserve all-allocation denial in rollback/retirement checks.

Belongs to: Graphics qualification

### VX-EVIDENCE-01

**Reproducible baselines.** Verify documented benchmark values and run
conditions against source/configuration; record corrections in the results.

Belongs to: Milestone owners ·
[Benchmark results](src/Oxygen/Vortex/Benchmarks/results.md)

### An API that nobody uses teaches a forbidden thing

`ResourceRegistry::Replace` and `UpdateView` have no caller outside the tests.
Their comments show how to change a descriptor that shaders may be reading,
which the
[Graphics rules](src/Oxygen/Graphics/Common/README.md#descriptor-lifetime)
forbid.

### Cooker tests that can wait for ever

25 waits in six test files have no time limit, 14 of them in
`AsyncImportService_functional_test.cpp`. When one of these tests fails, the run
hangs.

### More from PakTool

Commands that only plan or only validate, a richer terminal display, more
outputs for other programs than the build report, and building several paks in
one run.

### A missing library asset is named by key only

`pak.plan.asset_reference_missing` names both assets by their keys
(`PakPlanBuilder.cpp`, `ValidateAssetReferences`), so the author cannot tell
which library to add.
[Portable references](design/content/portable-references/README.md#r10-pak-dependencies-are-what-a-pak-uses)
promises the library's name. A loose cooked root records the mount of what each
asset requires, which can supply it.

### Two tools read cooked content past the file port

[Cooked sources](design/cooking/cooked-sources/README.md#cooker-file-system)
asks that every Cooker read of cooked content go through its file system port,
and lists PakDump among the readers of `CookedContent`. PakDump opens the pak
with `content::PakFile` and loads its assets with `AssetLoader`
(`PakDumpCommand.cpp`). The Inspector's inventory report reads the index and the
descriptor headers from the disk (`InventoryReport.cpp`).

### No warning for content that uses a local mount

A mount that only `.mounts.json` declares exists on one machine.
[Source mounts](design/content/source-mounts.md#governed-use) promises a
warning, `mount.reference_local`, when committed content refers to such a mount.
No code gives it.

### Three reviews without a record

R1 (reading and writing files), R2 (binary formats) and R7 (source folders and
references) were corrected, but nobody recorded which findings were closed. The
original text is in Git:
`git show fd7811cd5:projects/Oxygen.Editor/plan/v01-recovery-plan.md`.

[Scene renderer]: design/vortex/scene-renderer-shell.md
[Base pass]: design/vortex/base-pass.md
[Lighting]: design/vortex/lighting-service.md
[shadows]: design/vortex/shadow-service.md
[Atmosphere and fog]: design/vortex/environment-service.md
[Diagnostics]: design/vortex/diagnostics-service.md
[occlusion]: design/vortex/occlusion.md
[Several views]: design/vortex/multi-view-composition.md
[offscreen]: design/vortex/offscreen-rendering.md
[Sky]: design/vortex/skybox-static-skylight.md
[Captured sky]: design/vortex/captured-sky-ibl.md
[Descriptor lifetime]: src/Oxygen/Graphics/Common/README.md#descriptor-lifetime
[VX-VIEW-03]: plan/VX-VIEW-03-camera-relative-rendering.md
[VX-SCENE-01]: plan/VX-SCENE-01-gpu-scene.md
[VX-PERF-01]: #vx-perf-01
[GPU scene]: design/vortex/gpu-scene/README.md
[Camera-relative rendering]:
  design/proposals/camera-relative-rendering/README.md
[Exposure]: design/vortex/exposure.md
[Post-processing]: design/vortex/post-process-service.md
[exposure results]: src/Oxygen/Vortex/Benchmarks/results.md#exposure
[Exposure settings]:
  design/vortex/exposure.md#53-compensation-curve-and-authored-settings
[lighting results]: src/Oxygen/Vortex/Benchmarks/results.md#many-lights
[LightBench]: Examples/LightBench/Docs/lightbench.md
[Serio]: src/Oxygen/Serio/README.md
[Packing rules]: design/content/binary-packing.md
[Content]: design/content/content-model.md
[Patch resolution]: design/content/patch-resolution.md
[Loader]: design/content/asset-loader.md
[residency]: src/Oxygen/Content/Docs/eviction-and-residency.md
[residency issues]:
  src/Oxygen/Content/Docs/eviction-and-residency.md#suspected-issues
[Publishing a root]: design/cooking/cooked-sources/root-publication.md
[Source mounts]: design/content/source-mounts.md
[Import planner]: design/cooking/importing/cooking-a-model.md
[Asynchronous import]: design/cooking/importing/import-jobs.md
[Textures]: design/cooking/textures.md
[Scenes]: design/cooking/scenes.md
[Geometry]: design/cooking/geometry.md
[materials]: design/cooking/materials.md
[Physics]: design/cooking/physics.md
[Scripts]: design/cooking/scripts.md
[input]: design/cooking/input.md
[PakTool]: design/cooking/packaging/README.md
[ImportTool]: src/Oxygen/Cooker/Tools/ImportTool/README.md
[Inspector]: src/Oxygen/Cooker/Tools/Inspector/README.md
[Cooker tests]: src/Oxygen/Cooker/test/README.md
[VX-POST-02]: plan/VX-POST-02-temporal-resolve.md
[VX-SHADOW-01]: plan/VX-SHADOW-01-virtual-shadow-maps.md
[VX-GEOMETRY-01]: #vx-geometry-01
[#111]: https://github.com/abdes/DroidNet/issues/111
[VX-MATERIAL-03]: design/vortex/object-effects/README.md
[VX-OCC-05]: #vx-occ-05
[VX-OCC-06]: #vx-occ-06
[VX-TRANS-01]: #vx-trans-01
[Translucent surfaces get no fog]: #vx-trans-01
[VX-FAMILY-01]: #vx-family-01
[VX-FOLIAGE-01]: #vx-foliage-01
[VX-MATERIAL-04]: #vx-material-04
[EV01-LIGHT-BAKING]: #ev01-light-baking
[EV01-LIGHT-FINITE-SOURCE]: #ev01-light-finite-source
[EV01-LIGHT-SKY-ONLY]: #ev01-light-sky-only
[EV01-SHADOW-BLEND]: #ev01-shadow-blend
[EV01-SHADOW-HIDDEN]: #ev01-shadow-hidden
[VX-SHADOW-03]: #vx-shadow-03
[VX-INDIRECT-01]: #vx-indirect-01
[Casters behind every receiver]: #casters-behind-every-receiver
[EV01-ATM-COUNT]: #ev01-atm-count
[EV01-CELESTIAL-MOTION]: #ev01-celestial-motion
[EV01-CELESTIAL-SURFACE]: #ev01-celestial-surface
[VX-SKY-01]: #vx-sky-01
[VX-SKY-02]: #vx-sky-02
[VX-AP-01]: #vx-ap-01
[VX-FOG-01]: #vx-fog-01
[Volumetric clouds]: #volumetric-clouds
[Fog history behind a moving surface]: #fog-history-behind-a-moving-surface
[#46]: https://github.com/abdes/DroidNet/issues/46
[VX-AA-01]: #vx-aa-01
[#12]: https://github.com/abdes/DroidNet/issues/12
[VX-POST-01]: #vx-post-01
[#47]: https://github.com/abdes/DroidNet/issues/47
[VX-POST-03]: #vx-post-03
[VX-POST-04]: #vx-post-04
[White balance]: #white-balance
[#48]: https://github.com/abdes/DroidNet/issues/48
[VX-MOTION-01]: #vx-motion-01
[VX-MOTION-02]: #vx-motion-02
[EV01-NODE-ACTIVATION]: #ev01-node-activation
[Test coverage]: #asset-loader-test-coverage
[Zones]: #zones
[Eviction and residency]: #eviction-and-residency
[Half of a physics material is ignored]: #half-of-a-physics-material-is-ignored
[Two fields of a soft body do nothing]: #two-fields-of-a-soft-body-do-nothing
[What input cannot do yet]: #what-input-cannot-do-yet
[VX-OVERLAY-01]: #vx-overlay-01
[VX-VIEW-02]: #vx-view-02
[VX-RECORD-01]: #vx-record-01
[VX-PIPELINE-01]: #vx-pipeline-01
[VX-OFFSCREEN-01]: #vx-offscreen-01
[A view's depth prepass setting does nothing]:
  #a-views-depth-prepass-setting-does-nothing
[VX-CPU-01]: #vx-cpu-01
[VX-UPLOAD-01]: #vx-upload-01
[VX-QUAL-01]: #vx-qual-01
[VX-EVIDENCE-01]: #vx-evidence-01
[An API that nobody uses teaches a forbidden thing]:
  #an-api-that-nobody-uses-teaches-a-forbidden-thing
[Cooker tests that can wait for ever]: #cooker-tests-that-can-wait-for-ever
[More from PakTool]: #more-from-paktool
[A missing library asset is named by key only]:
  #a-missing-library-asset-is-named-by-key-only
[Two tools read cooked content past the file port]:
  #two-tools-read-cooked-content-past-the-file-port
[No warning for content that uses a local mount]:
  #no-warning-for-content-that-uses-a-local-mount
[Three reviews without a record]: #three-reviews-without-a-record
[VX-DIAG-02]: design/vortex/diagnostics-service.md#12-gpu-debug-primitives
[VX-API-01]: https://github.com/abdes/DroidNet/issues/63
[VX-FOG-02]: https://github.com/abdes/DroidNet/issues/20
[VX-MATERIAL-01]: https://github.com/abdes/DroidNet/issues/111
[VX-LIGHT-01]: https://github.com/abdes/DroidNet/issues/116
[RT-01]: https://github.com/abdes/DroidNet/issues/78
[RT-02]: #rt-02
[RT-03]: #rt-03
[RT-04]: #rt-04
[RT-05]: #rt-05
[RT-06]: #rt-06
[RT-08]: #rt-08
[RT-10]: #rt-10
[RT-11]: #rt-11
[PH-01]: #ph-01
[SR-01]: #sr-01
[SR-03]: https://github.com/abdes/DroidNet/issues/102
[SR-04]: #sr-04
[SR-05]: #sr-05
[SR-06]: #sr-06
[VX-VIS-01]: plan/VX-VIS-01-visibility.md
[#18]: https://github.com/abdes/DroidNet/issues/18
[#20]: https://github.com/abdes/DroidNet/issues/20
[#42]: https://github.com/abdes/DroidNet/issues/42
[#43]: https://github.com/abdes/DroidNet/issues/43
[#63]: https://github.com/abdes/DroidNet/issues/63
[#78]: https://github.com/abdes/DroidNet/issues/78
[#100]: https://github.com/abdes/DroidNet/issues/100
[#101]: https://github.com/abdes/DroidNet/issues/101
[#103]: https://github.com/abdes/DroidNet/issues/103
[#109]: https://github.com/abdes/DroidNet/issues/109
[#116]: https://github.com/abdes/DroidNet/issues/116
[CP-01]: plan/CP-01-content-formats.md
[CL-01]: plan/CL-01-parallel-loading.md
[SN-01]: plan/SN-01-double-precision-world.md
[SN-02]: plan/SN-02-scene-changes.md
[SN-03]: https://github.com/abdes/DroidNet/issues/282
[#66]: https://github.com/abdes/DroidNet/issues/66
[#57]: https://github.com/abdes/DroidNet/issues/57
[#128]: https://github.com/abdes/DroidNet/issues/128
[#122]: https://github.com/abdes/DroidNet/issues/122
[#124]: https://github.com/abdes/DroidNet/issues/124
[#125]: https://github.com/abdes/DroidNet/issues/125
[#126]: https://github.com/abdes/DroidNet/issues/126
[#127]: https://github.com/abdes/DroidNet/issues/127
[#140]: https://github.com/abdes/DroidNet/issues/140
[#144]: https://github.com/abdes/DroidNet/issues/144
[#147]: https://github.com/abdes/DroidNet/issues/147
[#148]: https://github.com/abdes/DroidNet/issues/148
[#150]: https://github.com/abdes/DroidNet/issues/150
[#153]: https://github.com/abdes/DroidNet/issues/153
[#154]: https://github.com/abdes/DroidNet/issues/154
[#155]: https://github.com/abdes/DroidNet/issues/155
[#157]: https://github.com/abdes/DroidNet/issues/157
[#158]: https://github.com/abdes/DroidNet/issues/158
[#159]: https://github.com/abdes/DroidNet/issues/159
[#160]: https://github.com/abdes/DroidNet/issues/160
[#162]: https://github.com/abdes/DroidNet/issues/162
[#163]: https://github.com/abdes/DroidNet/issues/163
[#164]: https://github.com/abdes/DroidNet/issues/164
[#165]: https://github.com/abdes/DroidNet/issues/165
[#166]: https://github.com/abdes/DroidNet/issues/166
[#168]: https://github.com/abdes/DroidNet/issues/168
[#169]: https://github.com/abdes/DroidNet/issues/169
[#170]: https://github.com/abdes/DroidNet/issues/170
[#171]: https://github.com/abdes/DroidNet/issues/171
[#172]: https://github.com/abdes/DroidNet/issues/172
[#173]: https://github.com/abdes/DroidNet/issues/173
[#174]: https://github.com/abdes/DroidNet/issues/174
[#176]: https://github.com/abdes/DroidNet/issues/176
[#177]: https://github.com/abdes/DroidNet/issues/177
[#179]: https://github.com/abdes/DroidNet/issues/179
[#180]: https://github.com/abdes/DroidNet/issues/180
[#181]: https://github.com/abdes/DroidNet/issues/181
[#182]: https://github.com/abdes/DroidNet/issues/182
[#183]: https://github.com/abdes/DroidNet/issues/183
[#184]: https://github.com/abdes/DroidNet/issues/184
[#185]: https://github.com/abdes/DroidNet/issues/185
[#186]: https://github.com/abdes/DroidNet/issues/186
[#187]: https://github.com/abdes/DroidNet/issues/187
[#188]: https://github.com/abdes/DroidNet/issues/188
[#189]: https://github.com/abdes/DroidNet/issues/189
[#190]: https://github.com/abdes/DroidNet/issues/190
[#191]: https://github.com/abdes/DroidNet/issues/191
[#192]: https://github.com/abdes/DroidNet/issues/192
[#193]: https://github.com/abdes/DroidNet/issues/193
[#194]: https://github.com/abdes/DroidNet/issues/194
[#195]: https://github.com/abdes/DroidNet/issues/195
[#196]: https://github.com/abdes/DroidNet/issues/196
[#197]: https://github.com/abdes/DroidNet/issues/197
[#198]: https://github.com/abdes/DroidNet/issues/198
[#199]: https://github.com/abdes/DroidNet/issues/199
[#200]: https://github.com/abdes/DroidNet/issues/200
[#201]: https://github.com/abdes/DroidNet/issues/201
[#202]: https://github.com/abdes/DroidNet/issues/202
[#203]: https://github.com/abdes/DroidNet/issues/203
[#204]: https://github.com/abdes/DroidNet/issues/204
[#205]: https://github.com/abdes/DroidNet/issues/205
[#206]: https://github.com/abdes/DroidNet/issues/206
[#207]: https://github.com/abdes/DroidNet/issues/207
[#208]: https://github.com/abdes/DroidNet/issues/208
[#209]: https://github.com/abdes/DroidNet/issues/209
[#210]: https://github.com/abdes/DroidNet/issues/210
[#211]: https://github.com/abdes/DroidNet/issues/211
[#212]: https://github.com/abdes/DroidNet/issues/212
[#213]: https://github.com/abdes/DroidNet/issues/213
[#214]: https://github.com/abdes/DroidNet/issues/214
[#215]: https://github.com/abdes/DroidNet/issues/215
[#216]: https://github.com/abdes/DroidNet/issues/216
[#217]: https://github.com/abdes/DroidNet/issues/217
[#218]: https://github.com/abdes/DroidNet/issues/218
[#219]: https://github.com/abdes/DroidNet/issues/219
[#220]: https://github.com/abdes/DroidNet/issues/220
[#221]: https://github.com/abdes/DroidNet/issues/221
[#224]: https://github.com/abdes/DroidNet/issues/224
[#225]: https://github.com/abdes/DroidNet/issues/225
[#226]: https://github.com/abdes/DroidNet/issues/226
[#227]: https://github.com/abdes/DroidNet/issues/227
[#228]: https://github.com/abdes/DroidNet/issues/228
[#229]: https://github.com/abdes/DroidNet/issues/229
[#230]: https://github.com/abdes/DroidNet/issues/230
[#231]: https://github.com/abdes/DroidNet/issues/231
[#232]: https://github.com/abdes/DroidNet/issues/232
[#233]: https://github.com/abdes/DroidNet/issues/233
[#234]: https://github.com/abdes/DroidNet/issues/234
[#235]: https://github.com/abdes/DroidNet/issues/235
[#236]: https://github.com/abdes/DroidNet/issues/236
[#241]: https://github.com/abdes/DroidNet/issues/241
[#242]: https://github.com/abdes/DroidNet/issues/242
[#243]: https://github.com/abdes/DroidNet/issues/243
[#244]: https://github.com/abdes/DroidNet/issues/244
[#245]: https://github.com/abdes/DroidNet/issues/245
[#246]: https://github.com/abdes/DroidNet/issues/246
[#247]: https://github.com/abdes/DroidNet/issues/247
[#248]: https://github.com/abdes/DroidNet/issues/248
[#249]: https://github.com/abdes/DroidNet/issues/249
[#250]: https://github.com/abdes/DroidNet/issues/250
[#251]: https://github.com/abdes/DroidNet/issues/251
[#252]: https://github.com/abdes/DroidNet/issues/252
[#253]: https://github.com/abdes/DroidNet/issues/253
[#254]: https://github.com/abdes/DroidNet/issues/254
[#255]: https://github.com/abdes/DroidNet/issues/255
[#256]: https://github.com/abdes/DroidNet/issues/256
[#257]: https://github.com/abdes/DroidNet/issues/257
[#258]: https://github.com/abdes/DroidNet/issues/258
[#259]: https://github.com/abdes/DroidNet/issues/259
[#260]: https://github.com/abdes/DroidNet/issues/260
[#263]: https://github.com/abdes/DroidNet/issues/263
[#264]: https://github.com/abdes/DroidNet/issues/264
[#267]: https://github.com/abdes/DroidNet/issues/267
[#268]: https://github.com/abdes/DroidNet/issues/268
[#269]: https://github.com/abdes/DroidNet/issues/269
[#270]: https://github.com/abdes/DroidNet/issues/270
[#271]: https://github.com/abdes/DroidNet/issues/271
[#272]: https://github.com/abdes/DroidNet/issues/272
[#274]: https://github.com/abdes/DroidNet/issues/274
[#275]: https://github.com/abdes/DroidNet/issues/275
[#276]: https://github.com/abdes/DroidNet/issues/276
[#279]: https://github.com/abdes/DroidNet/issues/279
[#281]: https://github.com/abdes/DroidNet/issues/281
[#282]: https://github.com/abdes/DroidNet/issues/282
[#138]: https://github.com/abdes/DroidNet/issues/138
[#139]: https://github.com/abdes/DroidNet/issues/139
[#137]: https://github.com/abdes/DroidNet/issues/137
[#136]: https://github.com/abdes/DroidNet/issues/136
[#132]: https://github.com/abdes/DroidNet/issues/132
[#134]: https://github.com/abdes/DroidNet/issues/134
[#135]: https://github.com/abdes/DroidNet/issues/135
[#133]: https://github.com/abdes/DroidNet/issues/133
[#129]: https://github.com/abdes/DroidNet/issues/129
[Virtual geometry]: design/proposals/virtual-geometry/README.md
[Direct upload]: design/proposals/vortex-direct-upload/README.md
[Pak compression]: design/proposals/pak-compression/README.md
[Pak signing]: design/proposals/pak-signing/README.md
[Pak format ideas]: design/proposals/pak-format-ideas/README.md
[Animation]: design/proposals/animation/README.md
