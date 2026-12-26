# SN-02: scene changes

- **Purpose:** Deliver [scene changes](../design/runtime/scene-changes.md).
- **Status:** Done on the branch `feature/scene-changes`.
- **Reviewed:** Not yet

At the end, whatever changes in a scene is noted, because C++ refuses to change
it in another way. Who keeps something that is made from a scene finds out by
one number whether it is still right, and a teleport is no longer a movement.

## Not included

- **What the renderer does with the revisions** of shapes and lights.
- **Drawing between two steps** of physics
  ([#179](https://github.com/abdes/DroidNet/issues/179)), and **teleporting what
  the simulation moves** ([#180](https://github.com/abdes/DroidNet/issues/180)).

## Slices

Lights, cameras and the environment are each used in 40 to 100 files, which is
why they are not one slice: together they do not fit in one session. The
revisions come after them, because they can only count what is noted. The
listeners come last, because the sun stops to listen only when it can compare.
The slicing is final.

| Slice             | Result                                                                     | Needs | Size      | State | Proof                                          |
| ----------------- | -------------------------------------------------------------------------- | ----- | --------- | ----- | ---------------------------------------------- |
| S1                | Lights, flags and scripts change only through their interface              | -     | 1 session | Done  | [Tests](#s1-lights-flags-and-scripts)          |
| S2                | So do cameras, fog volumes and instances, and a node is only to read       | S1    | 1 session | Done  | [Tests](#s2-cameras-fog-volumes-and-instances) |
| S3                | So does the environment                                                    | S1    | 1 session | Done  | [Tests](#s3-the-environment)                   |
| S4                | The update counts revisions, the sun compares, and tools say who edits     | S2,S3 | 1 session | Done  | [Tests](#s4-revisions)                         |
| S5                | A teleport is no movement, and listeners hear exactly what the design says | S4    | 1 session | Done  | [Tests](#s5-listeners-and-teleports)           |
| Full verification | Once, for the whole feature                                                | S5    | -         | Done  | [Tests](#full-verification)                    |

In each slice, the callers in the engine, the examples and the interop of the
editor change with the interface that they use.

## S1: lights, flags and scripts

**What changes.** In `Oxygen.Scene`, `WriteResult` becomes a template that
carries the change, and `EditError` takes the place of `LightValidationError`.
Places and shapes follow. `SceneNode` gets an interface for each kind of light.
`NodeFlags` and `Scripting` write with a key. The components of lights and slots
do the checks and return what changed. `self.params` reads the slot
([#238](https://github.com/abdes/DroidNet/issues/238)).

**What goes.** `AttachLight`, `ReplaceLight`, `EditLight` and `MutableFlags`,
and the way by which `ScriptingComponent` tells the listeners itself.
`ValidateLight` stays, for the settings of a light: the editor checks a command
before it puts it into the queue.

**Done when:**

- P2, P19 and P21 pass for places, shapes, flags, lights and slots, and P13 for
  their components.
- The tests of scripts, physics, scene instantiation and the renderer that use
  lights pass.

**Proof.** 95 test programs pass, all but those that need a GPU. P2 and P21:
`EachChangeOfThePlaceIsNoted`, `EachDifferenceOfTheLookIsNoted`,
`EachDifferenceOfTheFlagsIsNoted`, `EachDifferenceOfAPointLightIsNoted` and
those of the other kinds, and `ChangedExecutableEmitsChangedEvent`. P13:
`static_assert`s in `Scene_components_test.cpp` and
`SceneNode_Transform_test.cpp`. P19: `ChangedParameterReachesTheRunningScript`.
The GPU tests that use lights run with the full verification.

## S2: cameras, fog volumes and instances

**What changes.** Interfaces for both kinds of camera and for local fog volumes.
`Instance` gets the functions to edit it. `GetImpl`, `GetNodeImpl`,
`GetNodeImplRef`, `TryGetNodeImpl` and `Traverse` give out something to read.
`GetNodeComponents` and `GetNodes` are gone, and who gives a scene to one thread
says so with `Scene::BelongsTo`.

**What goes.** `AttachCamera`, `ReplaceCamera`, `Scene::Clear`, the traversal
that writes, `Renderable::OnWorldTransformUpdated`, and `OnCameraChanged` with
its bit, because a camera notes nothing any more. `GetCameraAs` stays to read,
as `GetLightAs` does.

**Done when:**

- P13 passes for every component on a node, and P21 for the new interfaces.
- The camera of the examples can be moved, and the player shows a scene.

**Proof.** 112 test programs pass, all but those that need a GPU. P13:
`static_assert`s in `Scene_components_test.cpp`, for each component and for what
a scene and a node give out. P21: `PerspectiveCameraIsSetThroughItsNode`,
`OrthographicCameraIsSetThroughItsNode` and `EachValueIsSetAndChecked` of the
fog. Over remote control, with `CameraSwitch`: the player shows the scene and
switches its camera; in RenderScene the camera orbits, zooms and flies, and its
angle, planes, projection and framing change. The interop of the editor is
changed, and is built with the full verification.

## S3: the environment

**What changes.** `Scene` gets an interface for each system, on the same base
class as those of a node. The systems check their values and return
`EnvironmentChange`, and the update counts it: each system has its revision
already here, because P21 cannot see otherwise what was noted. A scene has an
environment when it has at least one system. Loading a scene, the bindings of
scripts, the example shell and the commands of the interop use the interfaces.

**What goes.** `SetEnvironment`, `ClearEnvironment`, and the functions of
`SceneEnvironment` that add, remove and replace a system from outside.

**Done when:**

- P13 and P21 pass for each system.
- A scene that is loaded has the environment that it had before, in the tests of
  scene instantiation.

**Proof.** 114 test programs pass, all but those that need a GPU. P13 and P21:
`Scene_environment_test.cpp`, for each setter of the seven systems. Loading:
`SceneInstantiation_test.cpp`. Scripts: `Bindings_scene_test.cpp`. The player
runs the script that changes the sky of `MultiScript`, and RenderScene switches
fog, atmosphere and sky light of a city off and on. The interop is changed, and
is built with the full verification.

## S4: revisions

**What changes.** `Scene::NoteChange` is the only way in. `Scene::Update` counts
the revisions of looks, places and lights too, for each thing and for all of a
kind, and takes no memory from the heap once it had its largest frame. A parent
notes nothing when a child comes or goes. `DirectionalLightResolver` compares.
`BeginAuthoring` takes the place of `NotifyEnvironmentAuthoringChange`, and the
sky asks for revisions before it collects its values.

**What goes.** The two functions `NoteMoved`,
`NotifyEnvironmentAuthoringChange`, and all that the sun listens to.

**Done when:**

- P1, P3 to P7, P10, P12 and P15 pass.
- P16 has run, and its numbers are in the design.

**Proof.** 114 test programs pass, all but those that need a GPU.
`Scene_revisions_test.cpp` has P1, without teleports and slots, P3 to P5, P7,
P10 and P12. P6: `Scene_reparent_test.cpp`. P15:
`DirectionalLightResolver_test.cpp`. The sky in P10 is with the tests that need
a GPU. P16: `SceneUpdate_bench.cpp`, whose numbers are in the design; in a debug
build, the update takes nothing from the heap but for the label of the profiler.
In RenderScene, the sun of a city turns, goes off and on, and comes back as the
scene has it. The interop is changed, and is built with the full verification.

## S5: listeners and teleports

**What changes.** `Transform::Teleport`, `OnTeleported`, and the order of the
events. Physics puts a body that was teleported at its place, at rest. Scripts
can teleport a node.

**What goes.** The calls that tell listeners directly.

**Done when:**

- P8, P9, P11, P14, P17, P18 and P20 pass.
- The maintainer sees a lift that is teleported in the PhysicsDomains example,
  and nobody on the way is pushed.
- The design has left `proposals/` and says what is built. The designs of the
  [scene graph](../design/runtime/scene-graph.md), of
  [physics](../design/physics/scene-and-simulation.md) on new parents and
  teleports, and of the [captured sky](../design/vortex/captured-sky-ibl.md) on
  who tells of a person agree with it.

**Proof.** 116 test programs pass, all but those that need a GPU. P8 and P11:
`Scene_listeners_test.cpp`. P9: `RemovedScriptLeavesTheOthersRunning`. P14:
`SceneObserverSyncModule_test.cpp`. P17: the tests of physics, scripts and the
sun. P18: `TeleportedLiftPushesNobody`. P20:
`CameraStartsAnewWithWhatItFollows`. In RenderScene, the lift of PhysicsDomains
is at its new place after the next step, at rest, and the crate halfway is not
pushed. The player has no physics, so only RenderScene shows this.

## Full verification

**Proof.** The 116 test programs of S5 pass. Of those that need a GPU, three
tests failed: they gave the scene values that are not finite, which it refuses
now. They reach the guards of the renderer with finite values instead, and pass.
The interop of the editor builds, and 79 of its native tests pass, those of the
environment, nodes, instances, cameras and framing.
