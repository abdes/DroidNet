# The script API

- **Purpose:** What every function that a script can call has in common: when it
  may be called, and what it answers when something is wrong.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-24

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A script reaches the engine through one table, `oxygen`. Behind it are nodes,
materials, bodies, keys and the clock. They were made by different people for
different parts of the engine, but a script meets them all in one line of code.
So they follow the same few rules. The most important one: a mistake in the
script is said at once, and something that is only missing in the game is a
normal answer.

## Why

Somebody writes the script of a crane. The crane grips a crate, and the crate is
to hang on its hook. The line is right, but it stands in the wrong hook, one in
which nodes may not be moved to another parent. If the function only answers
"no", the crane goes on, and lifts nothing. The author looks at the hook, at the
crate and at the scene for an hour. The one sentence "this cannot be done in
`on_gameplay`" would have been enough.

A minute later, the crane reaches for a crate that a ship has just taken away.
Now nobody has made a mistake. Crates come and go. If this stopped the script,
the crane would stand still for the rest of the game, because of one crate.

The two look alike, and need opposite answers. A script must be able to rely on
that, for a crate, a lamp and a sound alike.

## What happens

| #   | Situation                                                              | What the script gets                                                        |
| --- | ---------------------------------------------------------------------- | --------------------------------------------------------------------------- |
| A1  | It gives a text where a number belongs                                 | An error that names the function and what it expected                       |
| A2  | It misspells a function, a field of a table, or a word like `"sphere"` | An error as well. A code editor has [marked it before](checking-scripts.md) |
| A3  | It makes a node in the wrong hook                                      | An error that names the function, this phase and the right one              |
| A4  | It asks for a crate that is not there                                  | `nil`. The script goes on                                                   |
| A5  | It has kept a crate that is gone, and moves it                         | `false`. The script goes on                                                 |
| A6  | It has kept something of a scene that is over                          | The same                                                                    |
| A7  | It writes a number that makes no sense, such as a division by zero     | An error, and nothing has changed                                           |
| A8  | It asks for something that takes time                                  | It goes on at once, and a function that it has given is called later        |
| A9  | It ends while such a thing is under way                                | The function is not called any more                                         |
| A10 | It does anything else that is wrong                                    | It may stop. The game goes on                                               |

## The idea

**A mistake is an error. What the game does not have is an answer.**

- A mistake is found by reading the script. It is wrong today and tomorrow, so
  the script [stops, and says where](script-instances.md#when-a-script-fails).
- What is missing depends on the moment. The script asks, and decides.

```mermaid
flowchart TB
  call(["A script calls<br/>a function"]) --> args{"Do the values<br/>make sense?"}
  args -->|no| error["Error:<br/>script stops"]
  args -->|yes| phase{"Is it allowed<br/>in this phase?"}
  phase -->|no| error
  phase -->|yes| there{"Is the thing<br/>there?"}
  there -->|no| answer["nil or false:<br/>script goes on"]
  there -->|yes| done["It is done"]
```

## Terms

- **Phase**: a part of the frame, such as gameplay. Each
  [hook](script-instances.md#hooks) runs in one.
- **Handle**: what a script holds of a thing in the engine, such as a node, a
  body or a material. It is not the thing itself.
- **Gone**: a thing that was there, and that the game has removed.
- **Definitions**: the generated file with the types of all functions.

## Design

### Parts

| Part                                                                                | It decides                                       | It refuses to                     |
| ----------------------------------------------------------------------------------- | ------------------------------------------------ | --------------------------------- |
| [Binding packs](../../src/Oxygen/Scripting/Bindings/Contracts/IScriptBindingPack.h) | Which functions an area offers, with their types | Offer a function without its type |
| [Runtime context](../../src/Oxygen/Scripting/Bindings/LuaBindingCommon.h)           | Which frame, scene and engine a call means       | Keep them longer than the call    |
| [Phase](../../src/Oxygen/Scripting/Bindings/Packs/Core/EventsBindings.h)            | In which phase scripts run now                   | Know what is allowed in it        |
| The engine's own parts                                                              | What is true of a node, a body or a material     | Know that a script has asked      |

What they promise, for every function of `oxygen`:

- It does all that it says, or changes nothing and says so.
- Whatever a script gives it, the game goes on.
- It runs on the main thread, and never waits for the disk.

### The areas

| Table                               | What it is for                              | Design                                                  |
| ----------------------------------- | ------------------------------------------- | ------------------------------------------------------- |
| `oxygen.script`, `oxygen.param`     | Declaring the script and what can be set    | [Script parameters](script-parameters.md)               |
| `oxygen.scene`                      | Nodes, what is on them, and the sky         | [Scripts and the scene](scene-scripting-api.md)         |
| `oxygen.assets`                     | Materials and geometry                      | [Scripts and content](content-scripting-api.md)         |
| `oxygen.physics`                    | Bodies, characters, joints, questions       | [Scripts and physics](physics-scripting-api.md)         |
| `oxygen.events`                     | Telling others, and being told              | [Events](script-events.md)                              |
| `oxygen.input`                      | Keys and what they do                       | [Events](script-events.md#input), [input][input-assets] |
| `oxygen.time`                       | Length of the frame, slow motion, pause     | [Time](../runtime/time-management.md)                   |
| `oxygen.math`, `oxygen.conventions` | Rotations, matrices, and which way is up    | [Below](#values)                                        |
| `oxygen.log`                        | A line in the log and in the console        |                                                         |
| `oxygen.app`                        | Name and version of the game, and ending it |                                                         |
| `oxygen.uuid`, `oxygen.hash`        | Identifiers, and numbers made from texts    |                                                         |

[input-assets]: ../content/input-assets.md

The function names are not listed in the designs. The
[definitions](checking-scripts.md#the-definitions) hold them all, with their
types. They are made from the same lines of code that register the functions, so
they cannot be out of date. A code editor reads them, and offers each name while
the author types.

A function that is taken away is gone. Calling it is a mistake like any other
misspelled name (A2).

### Three kinds of answers

**A mistake is an error** (A1, A2, A3, A7). The message begins with the name of
the function, and says what was expected and what came. It becomes a
[diagnostic](script-diagnostics.md) with the line, the node and the hook. This
covers:

- a value of the wrong kind, or one that is missing;
- an unknown name in a table of settings, or an unknown word;
- a number that is not finite, or outside its range;
- a call in a phase in which it is not allowed.

The same holds for what is written with an equals sign:
`node.local_position = 5` is as wrong as `node:set_local_position(5)`.

**What the game does not have is an answer** (A4, A5, A6). A function that gives
something answers `nil`, one that lists answers with an empty list, one that
does something answers `false`. This covers a thing that is gone, one that was
never there, one that is not loaded, a component that a node does not have, and
a part of the engine that this game does not use.

When a script wants to know why, the log has a line for each `false` that
somebody could wonder about.

**What takes time answers later** (A8). The call answers at once whether the
work has begun. The result goes to the function that the script has given.

A table of settings changes only what it names. What it leaves out stays as it
is, and when a thing is made, it gets its usual value. Either all of the
settings are taken, or none.

### Handles

A handle can outlive its thing. This is normal: a crane remembers its crate, and
does not know that a ship has left with it.

- **It stays harmless.** It answers as if the thing were not there, for ever. It
  never means another thing that has taken the place of the old one.
- **It can be asked.** `is_alive()` or `is_valid()` tell whether the thing is
  still there.
- **It keeps nothing alive**, with one exception: a handle of an
  [asset](content-scripting-api.md) keeps the asset in memory, because the
  script is one of its users.
- Two handles are equal when they mean the same thing.

### When what is allowed

The [engine loop](../../src/Oxygen/Engine/AsyncEngine.cpp) runs the phases of a
frame one after the other, always in the same order, and each has one job.
Scripts have their turn in five of them:

| Order | Phase            | How often in a frame                     | What it is for                                          |
| ----- | ---------------- | ---------------------------------------- | ------------------------------------------------------- |
| 1     | `frame_start`    | Once                                     | The engine prepares the frame. The game does not change |
| 2     | Fixed simulation | Once for each step: none, one or several | The simulation advances                                 |
| 3     | Gameplay         | Once, and not while the game is paused   | The game decides, and moves things                      |
| 4     | Scene mutation   | Once, also while it is paused            | Nodes come, go, and get another parent                  |
|       | Transforms       | Once. No script runs                     | [All places in the world][places] are computed          |
|       | Drawing          | Once. No script runs                     | The picture is made and shown                           |
| 5     | `frame_end`      | Once                                     | The frame is over. The game does not change             |

Within a phase, the modules have their turn in the order of their priority.
Scripts are among the first, and physics is among the last. From this follows
what a script may do:

| What                                        | Frame start, end | Fixed step | Gameplay | Scene mutation |
| ------------------------------------------- | ---------------- | ---------- | -------- | -------------- |
| Read a node, find nodes                     | Yes              | Yes        | Yes      | Yes            |
| Place and turn a node, change what is on it | No               | Yes        | Yes      | Yes            |
| Make, remove or hang nodes elsewhere        | No               | No         | No       | Yes            |
| Ask physics                                 | Yes              | Yes        | Yes      | Yes            |
| Put a body on a node                        | No               | No         | Yes      | Yes            |
| Push a body                                 | No               | Yes        | Yes      | No             |
| Move a character, change joints             | No               | No         | Yes      | No             |
| Load, make a material, send an event, log   | Yes              | Yes        | Yes      | Yes            |

[places]: scene-scripting-api.md#where-a-node-is

A script that notices in gameplay that it needs a new crate remembers it, and
makes the crate in its next `on_scene_mutation`, which comes in the same frame.

A call outside its phases is an error (A3), and not an answer. The phase of a
line is fixed when it is written, so it never works by luck.

### Functions that are called later

A script gives functions to the engine: to listen to an event, or to hear that a
material is loaded. They follow the same rules as hooks:

- They belong to the instance that gave them, and go with it (A9).
- An error in one stops this instance, and is a diagnostic.
- All of `oxygen` works in them: the scene, the clock and the rest. They are
  called in a phase, and what is allowed in it is allowed to them.
- What has been loaded is handed over in gameplay, after the hooks, like an
  [event](script-events.md#when-an-event-is-heard). There the script can use it
  at once, which it could not at the start of the frame.

### Values

| What                        | In a script                                                                   |
| --------------------------- | ----------------------------------------------------------------------------- |
| Position, direction, colour | The `vector` of Luau: `oxygen.math.vec3(1, 0, 0)` or `vector.create(1, 0, 0)` |
| Rotation, matrix            | `oxygen.math.quat…` and `mat4…`. Angles in radians                            |
| Lengths, times, light       | Metres, seconds, and the unit in the name: `intensity_lux`                    |
| A choice                    | A text such as `"dynamic"`                                                    |
| A list                      | A table that begins at 1. So do numbers of LODs and submeshes                 |
| An asset                    | Its reference as text, the one that a [parameter](script-parameters.md) gives |

Z is up, and a node looks along -Y. `oxygen.conventions` has these directions,
so that no script writes them as numbers. Names are written in small letters
with underscores.

### Walk through: hanging a crate on the hook

```mermaid
sequenceDiagram
  participant crane as Crane's script
  participant api as oxygen
  participant scene as Scene
  Note over crane: 1. on_gameplay:<br/>the hook is down
  crane->>api: 2. Find the crate
  api->>scene: Look for the name
  scene-->>api: This node
  api-->>crane: A handle
  Note over crane: 3. on_scene_mutation
  crane->>api: 4. Hang it on the hook
  Note over api: 5. Values and<br/>phase are right
  api->>scene: 6. New parent
  scene-->>api: Done
  api-->>crane: true
```

1. The crane sees in gameplay that its hook has arrived.
2. It looks for the crate below, and remembers the handle.
3. In the same frame, its next hook runs.
4. Now it may change the tree of nodes.
5. The function first checks what it was given, and whether this is the time.
6. The crate has a new parent, and stays where it is in the world.

**When it fails.** A ship has taken the crate between 2 and 4: the handle is
harmless, step 4 answers `false`, and the crane looks for another crate (A5). If
the author had written step 4 into `on_gameplay`, step 5 would stop the script
with a sentence that names `on_scene_mutation` (A3).

### What is not so yet

The code departs from this design in these places:

- **A script can end the game.** Some calls run into a check of the engine that
  stops the program: reading the
  [place in the world](scene-scripting-api.md#where-a-node-is) of a node that
  was itself written since the last update, removing a node that has children,
  counting with a query whose start is gone, and some calls of
  [physics](physics-scripting-api.md)
  ([#254](https://github.com/abdes/DroidNet/issues/254),
  [#255](https://github.com/abdes/DroidNet/issues/255),
  [#256](https://github.com/abdes/DroidNet/issues/256),
  [#257](https://github.com/abdes/DroidNet/issues/257),
  [#258](https://github.com/abdes/DroidNet/issues/258),
  [#259](https://github.com/abdes/DroidNet/issues/259),
  [#260](https://github.com/abdes/DroidNet/issues/260)).
- **What is kept of a scene that is over is not harmless.** The environment and
  its fog, sky and light point at freed memory (A6)
  ([#260](https://github.com/abdes/DroidNet/issues/260)).
- **A mistake is mostly an answer.** The scene functions say `false` or `nil` to
  a wrong value, a wrong phase and an unknown name. An assignment such as
  `node.local_position = 5` says nothing at all. Physics does the same for the
  phase only ([#263](https://github.com/abdes/DroidNet/issues/263)).
- **Settings are taken in part.** The sky, the sky light, the sky sphere, the
  clouds and the cameras skip a wrong value, take the rest, and answer `true`.
  Unknown names are skipped in nearly all tables of settings
  ([#263](https://github.com/abdes/DroidNet/issues/263)).
- **A function that is called when a load ends is outside the rules.** It is
  called at the start of a frame, before the engine has said which scene and
  which time this frame has, so it finds neither. It is called although its
  script has ended, and its error is only a line in the log
  ([#261](https://github.com/abdes/DroidNet/issues/261)).
- **A listener that such a function makes belongs to nobody.** It is never
  removed. If it fails, the engine takes the whole scripting module away, and no
  script runs any more ([#261](https://github.com/abdes/DroidNet/issues/261)).
- **Nodes can be changed in `frame_start` and `frame_end`**, where the engine
  loop [allows no change of the game](../../src/Oxygen/Core/PhaseRegistry.h)
  ([#263](https://github.com/abdes/DroidNet/issues/263)).
- **Physics has no definitions.** It is declared `any`, so nothing is checked
  before the script runs ([#270](https://github.com/abdes/DroidNet/issues/270)).

## Decisions

| #   | Decision                                             | Why                                                                                        | Rejected                                                                                                                                     |
| --- | ---------------------------------------------------- | ------------------------------------------------------------------------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | A mistake is an error                                | It is found in the line where it is                                                        | Answer `false` to everything. Nobody tests the answer of a call that "cannot fail", and the error appears three lines later, about `nil`     |
| D2  | A thing that is gone is an answer                    | It happens in a correct game                                                               | An error. Each script would have to protect each call                                                                                        |
| D3  | The wrong phase is a mistake                         | It is wrong each time, and fixed by moving the line                                        | A warning in the log, and `nil`. The script fails later for another reason; or do it later by itself: then `create_node` has no node to give |
| D4  | One set of rules for all areas                       | A script uses them in one line                                                             | Each area its own, as physics had. An author has to learn which function throws                                                              |
| D5  | The list of functions is generated, and in no design | A list by hand was out of date: it offered a sun that no longer existed, and missed others | A complete reference in Markdown                                                                                                             |
| D6  | No old names                                         | There are no scripts yet that need them                                                    | Keep a message for each removed name. It is code for ever, and in release builds it was missing                                              |
| D7  | No function ends the game                            | A crane that fails [must not take the harbour with it](README.md#why)                      | Trust the script. It is written fast, and changed often                                                                                      |

## Limits

- **Everything is on the main thread.** A call that takes long makes the frame
  long.
- **Numbers** of Luau are exact as whole numbers up to 2^53, and functions take
  whole numbers up to 2^31 only. So an identifier with 64 bits goes to a script
  as text.
- **`vector` has 32-bit parts.** Far from the origin, positions get coarse.

## Reference

How a function is added, with its type and its test, is in the
[guide to the bindings](../../src/Oxygen/Scripting/Bindings/README.md).
