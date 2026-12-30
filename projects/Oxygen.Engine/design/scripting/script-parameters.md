# Script parameters

- **Purpose:** How a script says what can be set on it, and how it reads the
  values while it runs.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A crane script has a speed. The script itself says so, in a table at its top:
there is a speed, it is a number, it is 0.5 unless somebody says otherwise, and
it cannot be negative. Everybody who needs to know this reads the same table:
the cook, the game, and a tool that shows a field for the speed. Nobody has to
run the script for it.

How the table is cooked is [cooking scripts](../cooking/scripts.md). How a scene
sets the speed is [scripts of a scene](../cooking/scene-scripts.md). What else a
script declares, in the same way, is
[what a script declares](script-declarations.md).

## Why

One designer wants a slow crane and a fast one. They do not write Lua. They need
a field with the name "speed" on the crane.

Somebody must say that this field exists. If only the scenes knew the values,
nobody would notice that one of them sets `sped`. The script would ask for
`speed`, get `nil`, and fall back to a number that its author has written into
the code, perhaps twice, and perhaps not the same.

## What happens

| #   | Situation                                         | What the person sees                                                                                                      |
| --- | ------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| P1  | The programmer declares a speed                   | Tools show it with its usual value, its limits and its text. The script reads `self.params.speed`                         |
| P2  | A scene sets nothing                              | The usual value counts. If there is none, zero, `false` or an empty text                                                  |
| P3  | A scene sets 2                                    | This crane gets 2                                                                                                         |
| P4  | The usual value is computed: `default = base * 2` | An error that points at `base * 2`, and says that the value must be written out                                           |
| P5  | A scene sets `sped`, or a text for the speed      | The cook refuses. If it reaches the game after all, the usual value counts, and this is [reported](script-diagnostics.md) |
| P6  | The crane needs a material, or another node       | It is declared as an asset, or as a node. The scene must choose one; there is no usual one                                |
| P7  | The scene has not chosen the node                 | The value is `nil`. If the script uses it, the message says which parameter is not set                                    |
| P8  | The script tries to change a value                | An error. The values are for reading                                                                                      |

## The idea

**The script declares its parameters in plain values, and everybody reads them
from there without running it.**

- There is one place that knows, and it is beside the code that uses it.
- Because the values are plain, a parser is enough. Reading is safe, quick, and
  gives the same answer everywhere.

```mermaid
flowchart LR
  file(["crane.lua:<br/>params"]) --> analyser["Analyser"]
  analyser --> cook["Cook: name,<br/>kind, usual value"]
  analyser --> tool["Tool: also limits,<br/>units, texts"]
  cook --> game["self.params"]
  scene(["Scene:<br/>speed = 2"]) --> game
```

## Terms

- **Declaration**: the table `params` of a script. It says which parameters
  there are.
- **Usual value**: what a parameter is if nobody sets it. In the script,
  `default`.
- **Set value**: what a scene, a tool or another script gives to one slot.
- **Hint**: a part of the declaration that helps a person and does not change
  the value, such as a unit.

## Design

### Parts

| Part                                                                       | It decides                                    | It refuses to                  |
| -------------------------------------------------------------------------- | --------------------------------------------- | ------------------------------ |
| [Analyser](../../src/Oxygen/Scripting/Analysis/ScriptAnalyzer.h)           | Which parameters there are, and what is wrong | Run the script                 |
| [Value check](../../src/Oxygen/Scripting/Attachment/ScriptOverrideCheck.h) | Whether a set value fits the declaration      | Change a value so that it fits |
| [Slot](../../src/Oxygen/Scene/Scripting/ScriptingComponent.h)              | Which values are set, and which one counts    | Know what a value is for       |
| [Instance](script-instances.md)                                            | How the script sees them                      | Let the script write them      |

### The declaration

```lua
local Orbit = oxygen.script {
  params = {
    speed = oxygen.param.float { default = 1.6, min = 0, max = 10,
      unit = "m/s", description = "Orbit speed" },
    target = oxygen.param.node { description = "Node to orbit around" },
    orb_material = oxygen.param.asset { kind = "material" },
    toggle = oxygen.param.asset { kind = "input_action" },
    tint = oxygen.param.vec3 { default = { 1, 1, 1 }, color = true },
    mode = oxygen.param.string { default = "loop", options = { "loop", "once" } },
  },
}

function Orbit:on_start() end
function Orbit:on_gameplay(dt) end

return Orbit
```

These rules make it readable. Each one that is broken has its own
[code](script-diagnostics.md#the-codes):

1. A script calls `oxygen.script { ... }` once, at the top level, for a local
   variable, and returns this variable at its end.
2. `params` is written as a table. Each entry is
   `name = oxygen.param.<kind> { ... }`.
3. What stands in it are plain values: numbers, also negative ones, texts,
   `true` and `false`, and lists of these. Nothing is computed.
4. A name stands there once.
5. The usual value has the declared kind, is not outside `min` and `max`, and is
   one of the `options` if there are any.
6. A hint stands only [where it makes sense](#reference). An asset must say its
   `kind`.
7. An asset and a node have no usual value. Only a scene has assets and nodes to
   choose from.

A file without `oxygen.script` is no mistake for the analyser. It declares
nothing. It cannot be [on a node](script-instances.md#what-a-script-is), though.

When the file runs, `oxygen.script` only marks its table, so that the engine
knows it again. It does not read the declaration a second time.

### Who gets what

| Reader | Gets                             | From                                                                                                                                        |
| ------ | -------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| Cook   | Name, kind, usual value          | The text of the script                                                                                                                      |
| Game   | The same                         | The [script asset](../content/script-asset.md), or the text if the file is [taken](starting-scripts.md) or [reloaded](reloading-scripts.md) |
| Tool   | All, with hints and their places | The text, as soon as the file is saved                                                                                                      |

Hints are not cooked. The game has no use for them.

### Which value counts

For each parameter of a slot, the set value counts if there is one, and the
usual value if not. The game checks a set value before it takes it:

- the script declares a parameter with this name;
- it has the declared kind. A whole number is not taken for a `float`. The cook
  has written the right kind already;
- an asset has the declared kind of asset;
- a node is one that the scene has.

A value that does not fit is reported with `S0604`, and the usual value counts.
The script runs. The [cook makes the same check](../cooking/scene-scripts.md)
and refuses, so this happens only when the script was changed after the scene.

### Reading the values

`self.params` has one field for each parameter:

| Kind                             | In the script                                                                                                                  |
| -------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| `bool`, `int`, `float`, `string` | The value                                                                                                                      |
| `vec2`, `vec3`                   | A Luau `vector`. A `vec2` has 0 as its third number                                                                            |
| `vec4`                           | A list of four numbers                                                                                                         |
| `asset`                          | Its key as a text, which `oxygen.assets` takes. An input action or a set of keys is [the thing itself](input-scripting-api.md) |
| `node`                           | The node, or `nil` if none was chosen                                                                                          |

A script reads the value that the slot has at that moment, so a value that is
changed while the script runs is there the next time. When the slot is gone,
`on_destroy` still reads the last one. Nobody can write into `self.params`. To
go over all values, a script writes `for name, value in self.params do`; `pairs`
does not find them.

A node that is destroyed later stays in `self.params`, and `is_alive()` says
`false`. So a script can tell "nobody has chosen a load" from "the load is
gone".

An asset or a node is never written as a text by the author, although the script
could look for a node by its name. The cook knows a reference, takes the
material along, and finds the node again after it was renamed. A text it would
not even notice.

### Walk through: a value that no longer fits

```mermaid
sequenceDiagram
  participant scene as Harbour
  participant check as Value check
  participant script as Crane script
  Note over script: 1. speed is now<br/>called rate
  scene->>check: 2. speed = 2
  check->>script: 3. Is there a speed?
  script-->>check: No
  Note over check: 4. S0604
  Note over script: 5. Runs with<br/>rate = 0.5
```

1. The programmer renames the speed to `rate`, and cooks the script. The harbour
   was cooked before.
2. The harbour starts, and sets a speed of 2.
3. The script has no speed.
4. The value is not taken, and the message names the crane and the parameter.
5. The crane turns at the usual rate. It is too slow, and the log says why.

**When all is right (P3).** The parameter exists and is a `float`. Step 5 has
the 2 of the harbour.

### What is not so yet

The code departs from this design in these places:

- **A script may be told that `min` and `max` are fine for a vector**, by the
  [definitions](checking-scripts.md#the-definitions) that code editors use. The
  analyser then refuses them
  ([#248](https://github.com/abdes/DroidNet/issues/248)).

## Decisions

| #   | Decision                                       | Why                                                                             | Rejected                                                               |
| --- | ---------------------------------------------- | ------------------------------------------------------------------------------- | ---------------------------------------------------------------------- |
| D1  | The script declares, and a parser reads it     | [Compared below](#who-could-declare-the-parameters)                             | A file of a tool beside the script; running the script to ask it       |
| D2  | Assets and nodes are kinds of their own        | References are followed: by the cook, by packing, and when something is renamed | A text with a key or a name                                            |
| D3  | No usual value for assets and nodes            | A script does not know the scene                                                | A usual path. Each script would drag its material into every scene     |
| D4  | Hints are not cooked                           | They are for people who have the text                                           | Store them in the asset                                                |
| D5  | `self.params` cannot be written                | There is one answer to "how fast is the crane", and a tool can show it          | Let the script change it. A tool would show 2, and the crane turn at 3 |
| D6  | A value that does not fit is dropped, not bent | A bent value hides that something changed                                       | Turn the text "2" into a number                                        |

### Who could declare the parameters

This was looked at in other engines first:

| Engine          | Where parameters are declared                                                               | Who reads them                                                       |
| --------------- | ------------------------------------------------------------------------------------------- | -------------------------------------------------------------------- |
| Unity           | Public or `[SerializeField]` fields of the script class                                     | Engine serializer reflects the compiled assembly                     |
| Unreal          | `UPROPERTY(EditAnywhere)` members; Blueprint variables marked Instance Editable             | Engine reflection (UnrealHeaderTool, Blueprint compiler)             |
| Godot           | `@export` annotations, with hints such as `@export_range` and `@export_enum`                | GDScript compiler; the editor reads the script's property list       |
| Defold (Lua)    | Top-level `go.property("name", default)` calls                                              | Build step parses the literal declarations; values are not evaluated |
| O3DE (Lua)      | A `Properties` table inside the script table, with default, description and unit attributes | Engine evaluates the script table in a tools context                 |
| CryEngine (Lua) | An entity script's `Properties` table                                                       | Engine reads the table from the script                               |
| Roblox (Luau)   | Instance attributes, set per instance in Studio; scripts read them with `GetAttribute`      | Nobody: there is no schema for a script                              |

All but one let the script declare, and the engine or its build read it. Roblox
is the exception, and has the weakness that this design wants to avoid: a name
that is misspelled silently reads `nil`, and each script repeats its usual
values in code.

Three ways were compared:

- **A. A file of the tool.** A descriptor beside the script lists names, kinds,
  usual values and hints, and is edited in the tool.
- **B. The script declares, and a parser reads.** What this design does.
- **C. The script declares, and is run to find out.** A tool runs the file in a
  sandbox and reads the table that comes out, as O3DE does.

| Question                              | A. File of the tool                          | B. Parser reads                        | C. Script is run                                 |
| ------------------------------------- | -------------------------------------------- | -------------------------------------- | ------------------------------------------------ |
| Is there one place that knows?        | No: file and code drift apart                | Yes                                    | Yes                                              |
| Does the game know the usual values?  | Only if the engine reads the file too        | Yes, they are in the asset             | Yes                                              |
| Does it work without the tool?        | Every other program must repeat the list     | Any program can use the analyser       | Any program can use the engine                   |
| A script is added while the game runs | No usual values                              | From the asset                         | From the asset                                   |
| What must be written?                 | A descriptor, its schema, a form, cook input | An analyser and the records            | An analyser, and a Lua machine in tools and cook |
| Is it safe, and always the same?      | Yes                                          | Yes: it is only parsed                 | It runs foreign code while cooking. It can hang  |
| What can be said?                     | Anything                                     | Plain values only, as in Defold        | Any expression                                   |
| Who does it?                          | Nobody we looked at                          | Defold, and Godot with its annotations | O3DE                                             |

**A** repeats outside the code what the code relies on, and leaves everyone who
does not use the tool without it. **C** puts a Lua machine into the cook, to
allow computed usual values, which authors rarely need.

## Limits

- **The usual value cannot be computed**, not even from a constant of the same
  file.
- **A list of any length** is no kind of parameter. A vector has two to four
  numbers.
- **`min`, `max` and `options` are hints.** They bind the usual value, and guide
  a tool. The game does not check a set value against them.

## Reference

| Field         | For                              | Value             |
| ------------- | -------------------------------- | ----------------- |
| `default`     | All but `asset` and `node`       | Of the kind       |
| `min`, `max`  | `int`, `float`                   | Number            |
| `step`        | `int`, `float`                   | Number above 0    |
| `unit`        | `int`, `float`, `vec2` to `vec4` | Text              |
| `options`     | `string`                         | List of texts     |
| `color`       | `vec3`, `vec4`                   | `true` or `false` |
| `kind`        | `asset`, always needed           | See below         |
| `description` | All                              | Text              |

An `int` is a whole number of 32 bits. The kinds of assets are `material`,
`geometry`, `scene`, `script`, `input_action`, `input_mapping_context`,
`physics_material`, `collision_shape` and `physics_scene`.

Where the other engines describe this:
[Defold](https://defold.com/manuals/script-properties) ·
[O3DE](https://docs.o3de.org/docs/user-guide/scripting/lua/properties/) ·
[Godot](https://docs.godotengine.org/en/4.5/tutorials/scripting/gdscript/gdscript_exports.html)
· [Unity](https://docs.unity3d.com/cn/2023.2/Manual/script-Serialization.html) ·
[CryEngine](https://www.cryengine.com/docs/static/engines/cryengine-5/categories/23756813/pages/23306594)
· [Roblox](https://create.roblox.com/docs/scripting/attributes)
