# Script API migration

- **Purpose:** Move every area of `oxygen` that is written by hand to
  [declarations](../design/scripting/script-api-generation.md).
- **Status:** Active on the branch `feature/script-api`. S1 is next.
- **Reviewed:** 2026-12-29

At the end, all of `oxygen` is declared in the headers of
[`Scripting/Api`](../src/Oxygen/Scripting/Api/README.md). A mistake in a script
is an error everywhere, everything has types and help, and the code for bindings
by hand is gone. `Core`, nodes, queries, lights and cameras are there already.

[Not included](#not-included) · [Slices](#slices) ·
[What every slice does](#what-every-slice-does) ·
[The slices in detail](#the-slices-in-detail)

## Not included

- The reason of a refusal. The scene has to give it first: SN-03,
  [#282](https://github.com/abdes/DroidNet/issues/282). Until then it says
  `NOT IMPLEMENTED YET #282`.
- The design of answers that come later: [SR-04](../ROADMAP.md#sr-04). S7 waits
  for it.
- The way from the picture into the scene and back:
  [RT-08](../ROADMAP.md#rt-08).
- Console, debugger, failures and logs: [SR-05](../ROADMAP.md#sr-05).
- What the editor does with the new definitions:
  [#283](https://github.com/abdes/DroidNet/issues/283). It has to be there when
  this branch reaches the editor.

## Slices

One slice is one area, because the maintainer judges what scripts write before
it is built, and the answer for one area changes the next. They come in the
order in which somebody who makes a game needs them:

- what a node shows comes first. Every game changes it, and one node has two
  styles until then: `node.camera.fov_y` beside `renderable_get_geometry()`;
- then what makes a game out of a scene: keys, crates that come with their
  scripts, and physics;
- the environment is mostly made in a scene, and changed less often by a script;
- content waits for the design of SR-04. If that is there earlier, content moves
  before the environment.

Physics is two slices. The second one waits for a decision about `move`, which
the [proposal for characters](../design/proposals/player-character/README.md)
replaces.

| Slice             | Result                                                    | Needs | Size                     | State       | Proof |
| ----------------- | --------------------------------------------------------- | ----- | ------------------------ | ----------- | ----- |
| S1                | What a node shows: geometry, surfaces, levels of detail   | -     | Not sized, 1,020 lines   | Not started | -     |
| S2                | Input                                                     | -     | Not sized, 500 lines     | Not started | -     |
| S3                | The script slots of a node                                | -     | Not sized, 560 lines     | Not started | -     |
| S4                | Physics: bodies, shapes, questions, contacts              | -     | Not sized, half of 5,400 | Not started | -     |
| S5                | Physics: characters, joints, and things of several bodies | S4    | Not sized, half of 5,400 | Not started | -     |
| S6                | The environment: sky, fog, clouds, exposure               | -     | Not sized, 1,500 lines   | Not started | -     |
| S7                | Content: assets, loading, made forms                      | SR-04 | Not sized, 2,500 lines   | Not started | -     |
| S8                | What only served the areas by hand is gone                | S1–S7 | Not sized                | Not started | -     |
| Full verification | Once, for the whole migration                             | S8    | -                        | Not started | -     |

## What every slice does

1. **What scripts write is agreed first**: each function, field and choice, and
   what is left out, with the reason. The
   [rules for all areas](../design/scripting/script-api.md#how-the-api-is-made)
   are not asked again.
2. The area is declared in its header, with a comment for each function. The
   files `…Bindings.cpp` of the area go in the same slice, and nothing of the
   old names stays.
3. The scripts of the examples use the new names.
4. Tests: that it works, each mistake that the area can make, a phase that is
   wrong, and a thing that is gone.
5. The functions are measured in
   [`ScriptBenchmarks`](../Examples/Showcase/Content/Scenes/ScriptBenchmarks),
   against those by hand, and `baseline.json` is saved again.
6. The design of the area loses what is not so any more, and so do
   [the script API](../design/scripting/script-api.md#what-is-not-so-yet) and
   [this design](../design/scripting/script-api-generation.md#what-is-not-so-yet).

**Done when** the maintainer has agreed to what scripts write, the area has no
file `…Bindings.cpp` any more, its tests and the example scripts pass, and no
function is slower than the one by hand.

## The slices in detail

### S1

[What a node shows](../design/scripting/scene-scripting-api.md#what-a-node-shows).
It settles whether a form is an object of its own, as a light is. Closes
[#264](https://github.com/abdes/DroidNet/issues/264), a text that is taken for
any material.

### S2

[Input](../design/scripting/script-events.md#input), with the value in the
callback ([#102](https://github.com/abdes/DroidNet/issues/102)).

### S3

[Scripts on nodes](../design/scripting/scene-scripting-api.md#scripts-on-nodes).
A slot takes an asset and not a path
([#240](https://github.com/abdes/DroidNet/issues/240)), so a script that is
added also runs.

### S4

[Scripts and physics](../design/scripting/physics-scripting-api.md). It brings
the permit `ControllingPhysics`, and the conversions of its shapes. A push in
the fixed step ([#274](https://github.com/abdes/DroidNet/issues/274)) and these
orders in scene mutation work after it. It starts to close
[#270](https://github.com/abdes/DroidNet/issues/270).

### S5

The rest of the same design, with teleport
([#180](https://github.com/abdes/DroidNet/issues/180)). Before it starts, the
maintainer decides whether `move` is declared or replaced.

### S6

[Environment](../design/scripting/scene-scripting-api.md#environment). The
settings get the names of the engine: 25 of 49 differ today. The fog has one
function for each setting, and the others `get` and `set`. Clouds are offered
and not drawn: whether they stay is decided here.

### S7

[Scripts and content](../design/scripting/content-scripting-api.md), with the
conversions for assets. The functions that change which content there is go
([#272](https://github.com/abdes/DroidNet/issues/272)).

### S8

What goes: `RegisterSceneNodeComponentMethods`, `TryCheckSceneNode`,
`PushSceneNode` and what else has no caller, the tables of rows, the untyped
definitions, and the second half of the
[guide to the bindings](../src/Oxygen/Scripting/Bindings/README.md). Closes
[#263](https://github.com/abdes/DroidNet/issues/263).
