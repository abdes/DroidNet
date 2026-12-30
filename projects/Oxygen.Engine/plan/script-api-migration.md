# Script API migration

- **Purpose:** Give each area of `oxygen` that is still written by hand an API
  that is made for games, and
  [declare](../design/scripting/script-api-generation.md) it.
- **Status:** Active on the branch `feature/script-api`. S3 is being built.
- **Reviewed:** 2026-12-29

**An area is not carried over.** It starts from what somebody who makes a game
wants to do, then from what the engine can do. The functions of today are looked
at last, to see that nothing useful is lost.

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
- What is seen under the mouse: [RT-08](../ROADMAP.md#rt-08). The position of
  the mouse, the ray and the way back are a part of S1, because its example
  cannot be played without them.
- Changes over time, such as a fade or a door: [SR-06](../ROADMAP.md#sr-06).
- Console, debugger, failures and logs: [SR-05](../ROADMAP.md#sr-05).
- What the editor does with the new definitions:
  [#283](https://github.com/abdes/DroidNet/issues/283). It has to be there when
  this branch reaches the editor.

## Slices

One slice is one area, because the maintainer judges what scripts write before
it is built, and the answer for one area changes the next. They come in the
order in which somebody who makes a game needs them:

- what one sees comes first. Every game makes, paints, hides and removes things
  all the time;
- then what makes a game out of a scene: keys, crates that come with their
  scripts, and physics;
- the environment is mostly made in a scene, and changed less often by a script;
- content waits for the design of SR-04. If that is there earlier, content moves
  before the environment.

Physics is two slices. The second one waits for a decision about `move`, which
the [proposal for characters](../design/proposals/player-character/README.md)
replaces.

| Slice             | Result                                                                                                                 | Needs | Size                     | State       | Proof        |
| ----------------- | ---------------------------------------------------------------------------------------------------------------------- | ----- | ------------------------ | ----------- | ------------ |
| S1                | Things that one sees: made in one step, copied, painted, hidden and measured as a whole; and pointed at with the mouse | -     | 1 session                | Done        | [Below](#s1) |
| S2                | Input                                                                                                                  | -     | 1 session                | Done        | [Below](#s2) |
| S3                | The scripts of a node                                                                                                  | -     | 1 session                | In progress | [Below](#s3) |
| S4                | Physics: bodies, shapes, questions, contacts                                                                           | -     | Not sized, half of 5,400 | Not started | -            |
| S5                | Physics: characters, joints, and things of several bodies                                                              | S4    | Not sized, half of 5,400 | Not started | -            |
| S6                | The environment: sky, fog, clouds, exposure                                                                            | -     | Not sized, 1,500 lines   | Not started | -            |
| S7                | Content: assets, loading, made forms                                                                                   | SR-04 | Not sized, 2,500 lines   | Not started | -            |
| S8                | What only served the areas by hand is gone                                                                             | S1–S7 | Not sized                | Not started | -            |
| Full verification | Once, for the whole migration                                                                                          | S8    | -                        | Not started | -            |

## What every slice does

1. **What a game needs is written down first**: what its author wants to do,
   what it takes them today, and what the engine can do. A need that the engine
   cannot meet is not left out in silence: it goes into the slice, or into the
   roadmap.
2. **What scripts write is agreed next**: each function, field and choice, and
   what is left out, with the reason. The
   [rules for all areas](../design/scripting/script-api.md#how-the-api-is-made)
   are not asked again.
3. The area is declared in its header, with a comment for each function. The
   files `…Bindings.cpp` of the area go in the same slice, and nothing of the
   old names stays.
4. The scripts of the examples use the new names, and
   [Tower defence](../Examples/Showcase/Content/Scenes/TowerDefence/README.md)
   gets what the slice names for it. It is played, and not only tested: what is
   awkward to write there is not finished.
5. Tests: that it works, for each need of the first step, each mistake that the
   area can make, a phase that is wrong, and a thing that is gone.
6. The functions are measured in
   [`ScriptBenchmarks`](../Examples/Showcase/Content/Scenes/ScriptBenchmarks),
   against those by hand, and `baseline.json` is saved again.
7. The design of the area loses what is not so any more, and so do
   [the script API](../design/scripting/script-api.md#what-is-not-so-yet) and
   [this design](../design/scripting/script-api-generation.md#what-is-not-so-yet).

**Done when** the maintainer has agreed to what scripts write, the area has no
file `…Bindings.cpp` any more, its tests and the example scripts pass, and no
function is slower than the one by hand.

## The slices in detail

### S1

**A script works with things, and not with nodes.** An imported ship can have
many nodes, and its author still says "the ship". From the
[scene API](../design/scripting/scene-scripting-api.md#what-a-node-shows):

| Its author wants to                               | With                                                                                            |
| ------------------------------------------------- | ----------------------------------------------------------------------------------------------- |
| Make a crate                                      | `scene:create` with its parent, place, form and material, so that it is never half made         |
| Have one more of the same                         | `scene:copy`, with all that hangs below it                                                      |
| Paint a ship, one of its paints, or a ghost of it | A selection of surfaces in the ship and below: all of them, or those that wear a given material |
| Take it back                                      | The material that each surface wore, which a script can read                                    |
| Hide a ship                                       | `visible` of a node, which reaches what hangs below                                             |
| Put a bar over an enemy                           | The bounds of the whole thing                                                                   |
| Say with the mouse where a tower shall stand      | The position of the mouse, the ray through it, and where the ray meets the ground               |

Levels of detail stay, for the few who need them. Closes
[#264](https://github.com/abdes/DroidNet/issues/264), a text that is taken for
any material, and a part of
[#271](https://github.com/abdes/DroidNet/issues/271).

**The importer, the cooked files and the names of surfaces do not change.** The
name of a surface comes from the source file, where it can be missing or stand
twice. So a script selects by the material, which is an asset, and only reads
the name.

A test shows that the scripts of a copy start, each with a `self` of its own.

**Proof**, on a Release build of 2026-12-29:

- The tests of scripts, scene, input, platform, host, physics, content, engine,
  player and examples pass.
- [Tower defence](../Examples/Showcase/Content/Scenes/TowerDefence/README.md) is
  a game that uses all of it. It was played by itself through all its waves, and
  by hand.
- `baseline.json` is saved again. Making, painting and pointing cost from 50 to
  520 ns for each call.

### S2

[Scripts and input](../design/scripting/input-scripting-api.md): actions and
sets of keys are things that a script has as parameters, with the value in the
callback ([#102](https://github.com/abdes/DroidNet/issues/102)). The functions
that load an action by itself go
([#261](https://github.com/abdes/DroidNet/issues/261)). Gamepads and keys that
the player changes are
[not in the engine yet](../ROADMAP.md#what-input-cannot-do-yet), and not a part
of this slice.

**In Tower defence:** building is a situation of its own, with its own keys. A
click acts in the frame in which it is made. A key that is held sells a tower,
and letting go too early keeps it.

**Proof**, on a Release build of 2026-12-29:

- The tests of scripts, input, scene, content, engine, host, platform, player
  and the DemoShell pass.
- The
  [input machines](../Examples/Showcase/Content/Scenes/InputMachines/README.md)
  were played right and wrong for each kind of trigger, and Tower defence and
  the physics scene by their keys. All example scripts pass the type checker.
- `baseline.json` is saved again. To read a value costs about 40 ns, an edge 50
  and a set of keys 37. No area became slower.

### S3

[Scripts on nodes](../design/scripting/scene-scripting-api.md#scripts-on-nodes).
A script is put on a node as an asset and not as a path
([#240](https://github.com/abdes/DroidNet/issues/240)), so it also runs. It can
be switched off for a while, which is new in the engine. Scripts say "script":
the word "slot" is only in the engine.

Scripts of different nodes also work together now:
[what a script declares](../design/scripting/script-declarations.md). Others see
its state, tell it something and hear what it says, and `oxygen.events.emit` is
gone.

**In Tower defence:** a tower of frost puts a script on bots. When the first
giant comes, a script on him lets all others stand still, and shows him. The
scripts share no table any more.

**Proof so far**, on a Release build of 2026-12-30:

- The tests of scripts, scene, physics, input, content, data, engine, host,
  player and console pass, and all example scripts pass the type checker.
- Tower defence was played with both. While the giant has his entrance, all
  other bots stand still, and go on after it.

**Left:** to measure the functions, and to save `baseline.json` again.

### S4

[Scripts and physics](../design/scripting/physics-scripting-api.md). It brings
the permit `ControllingPhysics`, and the conversions of its shapes. A push in
the fixed step ([#274](https://github.com/abdes/DroidNet/issues/274)) and these
orders in scene mutation work after it. It starts to close
[#270](https://github.com/abdes/DroidNet/issues/270).

**In Tower defence:** a giant that falls topples over, and a cannonball knocks
barrels around.

### S5

The rest of the same design, with teleport
([#180](https://github.com/abdes/DroidNet/issues/180)). Before it starts, the
maintainer decides whether `move` is declared or replaced.

**In Tower defence:** a tower that is hit by a giant falls into blocks.

### S6

[Environment](../design/scripting/scene-scripting-api.md#environment). The
settings get the names of the engine: 25 of 49 differ today. The fog has one
function for each setting, and the others `get` and `set`. Clouds are offered
and not drawn: whether they stay is decided here.

**In Tower defence:** a storm comes with the last wave, and the sun rises when
it is over.

### S7

[Scripts and content](../design/scripting/content-scripting-api.md), with the
conversions for assets. The functions that change which content there is go
([#272](https://github.com/abdes/DroidNet/issues/272)).

**In Tower defence:** a second island, loaded when the first one is won.

### S8

What goes: `RegisterSceneNodeComponentMethods`, `TryCheckSceneNode`,
`PushSceneNode` and what else has no caller, the tables of rows, the untyped
definitions, and the second half of the
[guide to the bindings](../src/Oxygen/Scripting/Bindings/README.md). Closes
[#263](https://github.com/abdes/DroidNet/issues/263).
