# Checking scripts

- **Purpose:** How a mistake in a script is found before the script runs.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A script asks for `oxygen.time.delta_secs`. Nobody has to start the game to find
out that there is no such function: the engine can say it as soon as the file is
saved, and a code editor while it is typed. For this, the engine gives away a
list of everything that `oxygen` offers, with its types. The list is made from
the same declarations that make the functions available to scripts. So it cannot
be wrong for long.

What a problem looks like when it is shown is
[script diagnostics](script-diagnostics.md).

## Why

Lua says nothing about a misspelled name. `oxygen.time.delta_secs` is `nil`, and
the crane fails when somebody calls it: perhaps only when the player opens the
third gate.

There are more than two hundred functions. A list of them that somebody keeps by
hand is right on the day when it is written. After a month, it lacks the newest
functions, and those are the ones that people look up. A checker that complains
about a function that does exist is switched off, and does not come back.

## What happens

| #   | Situation                                                           | What the person sees                                                                                           |
| --- | ------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------- |
| K1  | A name of `oxygen` is misspelled                                    | An error at this name, and which one may be meant. A tool can put it there                                     |
| K2  | A text is given where a number is needed                            | An error that says what is expected                                                                            |
| K3  | A variable is never used, or a loop never runs                      | A warning                                                                                                      |
| K4  | The script has an `end` too few                                     | Only this. Nothing else is checked until it can be read                                                        |
| K5  | The programmer writes types nowhere                                 | Errors only where there is no doubt. What `self` is in a hook is known                                         |
| K6  | The programmer writes `--!strict` in the first line                 | All that Luau finds                                                                                            |
| K9  | A table names a setting that does not exist, such as `rnage`        | An error at this name, as in K1                                                                                |
| K10 | A script sets what can only be read                                 | An error                                                                                                       |
| K11 | It uses a function of Luau that no script has, such as `loadstring` | An error                                                                                                       |
| K7  | Somebody adds a function to the engine                              | It is in the list with the next build. Without its type, it cannot be added                                    |
| K8  | The programmer uses a code editor that knows Luau                   | It completes names of `oxygen`, and shows the same errors while they type                                      |
| K12 | A script sets a state, or says a message, that it does not declare  | An error at this name, as in K1, by [the check of declarations](script-declarations.md#what-the-checker-knows) |

## The idea

**What makes a function available also says its type. The list is written by the
build.**

- Nobody keeps the list, so nobody can forget to.
- Whoever checks a script uses the same analyser and the same list, and says the
  same.

```mermaid
flowchart LR
  row(["Name, function,<br/>type"]) -->|engine starts| table["oxygen<br/>in scripts"]
  row -->|build| list[("oxygen.d.luau")]
  list --> analyser["Analyser"]
  list --> editor["Code editor"]
  script(["crane.lua"]) --> analyser --> problems(["Problems"])
```

## Terms

- **Definitions**: the list, a file in Luau that says what `oxygen` has.
- **Pack**: a part of the engine's functions for scripts, such as those for
  scenes or for input.
- **Solver**: the part of Luau that finds out types. It has an old one and a new
  one.
- **Lint**: advice about code that is allowed, and probably not what was meant.

## Design

### Parts

| Part                                                                                | It decides                                                            | It refuses to                                  |
| ----------------------------------------------------------------------------------- | --------------------------------------------------------------------- | ---------------------------------------------- |
| [Analyser](../../src/Oxygen/Scripting/Analysis/ScriptAnalyzer.h)                    | What is wrong with a text, as far as it was asked                     | Run it, or read a file                         |
| [Packs](../../src/Oxygen/Scripting/Bindings/README.md#descriptions-and-definitions) | Which functions there are, and their types                            | Offer one without a type                       |
| [Definitions writer](../../src/Oxygen/Scripting/Bindings/LuauDefinitions.h)         | How the list looks                                                    | Know a function by itself                      |
| [Globals](../../src/Oxygen/Scripting/Analysis/ScriptGlobals.h)                      | What a script has of Luau itself, when it is checked and when it runs | Offer a way out of the game                    |
| [Use of the API](../../src/Oxygen/Scripting/Analysis/ApiUse.h)                      | Whether an error is certain, and which settings nobody knows          | Judge what is only between parts of the script |

The analyser is a [library of its own](../../src/Oxygen/Scripting/Analysis),
with the parser of Luau and without its machine. A cook or a tool can use it
without the engine. It keeps nothing between two texts, and can be used from
several threads.

### How far it looks

| Level           | What it does                                              | Who uses it                                    |
| --------------- | --------------------------------------------------------- | ---------------------------------------------- |
| `kDeclarations` | Reads the text and its [parameters](script-parameters.md) | The cook, and a [reload](reloading-scripts.md) |
| `kLint`         | Also gives advice                                         | Tools                                          |
| `kTypes`        | Also compares with the definitions                        | Tools                                          |

Each level contains the ones before it. A text that cannot be parsed is not
looked at any further (K4). `kTypes` without definitions does what `kLint` does.

A cook stops at an error in the declaration, but does not check types. A type
that is wrong is a suspicion, and the game can say for sure. So the check is for
the person who writes, at the moment when they write.

### The definitions

Each function is one declaration in C++, with a comment:

```cpp
//! Takes the light away from the node. False when it has none.
auto DetachLight(const Changing& now, SceneNode& self) -> bool;
```

[Out of it](script-api-generation.md) come the function `node:detach_light()`,
its type and its help. The areas that are still written by hand list their
functions in tables, one line for each, with the type as a text. The build runs
a small program that takes all packs and writes `oxygen.d.luau`, next to the
programs and into the SDK. Types that several functions share, such as a node,
are described once, by the pack that has them.

Three things keep the list true, and the build of the engine checks each:

1. **It is complete.** Everything that is found in the table `oxygen` of a
   running engine is in the list, and the other way round.
2. **It is valid.** Luau can read it.
3. **It is right.** The scripts of the examples, and those that try each pack,
   are checked against it, and are run. A type that is wrong fails in one of the
   two.

**A type says what is there.** A node has a name, so `node.name` is a `string`,
although it is `nil` when the node is gone. Otherwise each line of a correct
script would have to ask. Only what can be missing on a thing that is there is
optional, such as `node.light`.

**What is read, and what is written, have their own types.** `camera.exposure`
gives all of its settings, and takes some of them. What can only be read has no
type to write.

**A script can write the types down.** Settings that are kept in a variable need
it in a strict script, since Luau does not accept a table there that may lack
some of them:

```lua
local lamp: PointLightSettingsInput = { range = 5 }
node:attach_point_light(lamp)
```

**Hooks know their arguments.** `self` and `dt` need no types. For this, the
definitions say that a script has all hooks, although each can be left out.

**Settings are checked by the analyser itself.** For Luau, a table may have more
names than it needs, so `light:set({ rnage = 1 })` is right. The analyser knows
which tables are for `oxygen`, and says `did you mean range?`.

**A wrong name can be corrected by the tool.** The diagnostic has the place of
the name, and what to put there. An editor can offer this to the author, and
does not have to look for it.

Physics is not described yet. It is there as something without a type, so that
nothing false is said about it.

### Strict or not

Every script is checked in the same way, and strictly. What differs is how much
of it is said:

| Script           | What is said                                                                                                                                                                   |
| ---------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| With `--!strict` | All that Luau finds                                                                                                                                                            |
| Any other        | What is certainly wrong (K5): a name that `oxygen` or a handle does not have, a value of a known and wrong type given to it, a member that can only be read, an unknown global |

In a script that is not strict, Luau itself does not look for members that do
not exist. This is why it is not asked to be lenient.

With `--!strict`, the checker also knows parameters: `oxygen.param.float` says
"number", and `oxygen.script` hands this on to `self.params`. A code editor uses
the same knowledge to complete names, strict or not.

Strict also means that the script must help. Where Luau cannot find out a type,
the checker asks for it.

### Walk through: a misspelled name

```mermaid
sequenceDiagram
  participant tool as Tool
  participant analyser as Analyser
  participant luau as Luau checker
  tool->>analyser: 1. gate.lua and definitions
  Note over analyser: 2. It can be read.<br/>Parameters are fine
  analyser->>luau: 3. Check
  luau-->>analyser: 4. No delta_secs in time
  analyser-->>tool: 5. S0503, line 14
```

1. The programmer saves `gate.lua`. A tool gives the text to the analyser, with
   the definitions of the engine that it works with.
2. The text can be read.
3. It is checked against the definitions.
4. `oxygen.time` has no `delta_secs`.
5. The tool shows `S0503` at this name, and says that `delta_seconds` may be
   meant.

**When it fails.** The definitions are damaged. The analyser says that types
could not be checked, with `S0510`, as a warning. It does not call every name of
`oxygen` unknown.

### What is not so yet

The code departs from this design in these places:

- **For vectors, the definitions allow `min`, `max` and `step`**, and the
  [declaration rules](script-parameters.md#reference) do not. A code editor
  offers them, and the cook refuses the script
  ([#248](https://github.com/abdes/DroidNet/issues/248)).

## Decisions

| #   | Decision                                                  | Why                                                                                                                                        | Rejected                                                                              |
| --- | --------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------- |
| D1  | Types are checked, and not only advice given              | Advice finds unknown global names, and not a misspelled member                                                                             | Lint only                                                                             |
| D2  | The definitions are generated                             | Nobody has to keep them. Without this, types would not have been worth it                                                                  | Write `oxygen.d.luau` by hand                                                         |
| D3  | A function cannot be added without its type               | It is one more word in the line that is written anyway                                                                                     | Describe them later. Later does not come                                              |
| D4  | Only what is certain is said, unless the script is strict | Most scripts have no types, and would be full of errors that are none                                                                      | Say all to all. Or let Luau check leniently: it does not find misspelled members then |
| D5  | The analyser is a library without the Lua machine         | The cook and tools can use it without the engine                                                                                           | A part of the scripting module                                                        |
| D6  | Wrong types do not stop a cook                            | The checker can be wrong, and the game cannot                                                                                              | Refuse the script                                                                     |
| D7  | The new solver of Luau                                    | It knows `read` and `write`, so what can only be read is found, and a script reads another type than it writes. Luau goes on with this one | The old one. It loads no such definitions, and Luau gives it up                       |
| D8  | What is always there has its plain type                   | [A thing that is gone](script-api.md#what-a-script-is-told) is an answer that a script need not expect in each line                        | An optional type for all that can be `nil`. `node.local_position + way` was an error  |
| D9  | The analyser looks for unknown settings itself            | It is the most common mistake with settings, and no solver reports it                                                                      | Wait until the script runs                                                            |
| D10 | One list of globals, for the sandbox and for the checker  | A script that passes the check finds what it uses                                                                                          | The list of Luau. `loadstring` passed, and was `nil` in the game                      |

## Limits

- **One file at a time** is checked. What another file does to `_G` is not
  known. What the others declare is, when a tool
  [hands it over](script-declarations.md#known-names).
- **Very large scripts** can be too much for the checker. It says so, with
  `S0510`, and other type errors can be missing.

## Reference

The definitions are `oxygen.d.luau` beside the programs of the engine, and in
`share/oxygen/scripting` of the SDK. The same file can be given to `luau-lsp`,
the language server that code editors use for Luau. It has to use the new solver
of Luau (the flag `LuauSolverV2`), since the old one does not know `read` and
`write` in definitions.

How a function is added is in the
[script API in the code](../../src/Oxygen/Scripting/Api/README.md).
