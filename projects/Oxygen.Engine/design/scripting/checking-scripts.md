# Checking scripts

- **Purpose:** How a mistake in a script is found before the script runs.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A script asks for `oxygen.scene.fnd_one`. Nobody has to start the game to find
out that there is no such function: the engine can say it as soon as the file is
saved, and a code editor while it is typed. For this, the engine gives away a
list of everything that `oxygen` offers, with its types. The list is made from
the same lines that make the functions available to scripts. So it cannot be
wrong for long.

What a problem looks like when it is shown is
[script diagnostics](script-diagnostics.md).

## Why

Lua says nothing about a misspelled name. `oxygen.scene.fnd_one` is `nil`, and
the crane fails when somebody calls it: perhaps only when the player opens the
third gate.

There are more than two hundred functions. A list of them that somebody keeps by
hand is right on the day when it is written. After a month, it lacks the newest
functions, and those are the ones that people look up. A checker that complains
about a function that does exist is switched off, and does not come back.

## What happens

| #   | Situation                                           | What the person sees                                                                  |
| --- | --------------------------------------------------- | ------------------------------------------------------------------------------------- |
| K1  | A name of `oxygen` is misspelled                    | An error at this place, and where to look up the right name                           |
| K2  | A text is given where a number is needed            | An error that says what is expected                                                   |
| K3  | A variable is never used, or a loop never runs      | A warning                                                                             |
| K4  | The script has an `end` too few                     | Only this. Nothing else is checked until it can be read                               |
| K5  | The programmer writes types nowhere                 | Errors only where there is no doubt                                                   |
| K6  | The programmer writes `--!strict` in the first line | Everything is checked, also what a [parameter](script-parameters.md) is inside a hook |
| K7  | Somebody adds a function to the engine              | It is in the list with the next build. Without its type, it cannot be added           |
| K8  | The programmer uses a code editor that knows Luau   | It completes names of `oxygen`, and shows the same errors while they type             |

## The idea

**The line that makes a function available also says its type. The list is
written by the build.**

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
- **Lint**: advice about code that is allowed, and probably not what was meant.

## Design

### Parts

| Part                                                                                             | It decides                                        | It refuses to             |
| ------------------------------------------------------------------------------------------------ | ------------------------------------------------- | ------------------------- |
| [Analyser](../../src/Oxygen/Scripting/Analysis/ScriptAnalyzer.h)                                 | What is wrong with a text, as far as it was asked | Run it, or read a file    |
| [Packs](../../src/Oxygen/Scripting/Bindings/README.md#64-descriptions-and-generated-definitions) | Which functions there are, and their types        | Offer one without a type  |
| [Definitions writer](../../src/Oxygen/Scripting/Bindings/LuauDefinitions.h)                      | How the list looks                                | Know a function by itself |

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

A pack lists its functions in tables, one line for each:

```cpp
constexpr auto kTimeFunctions = std::to_array<BindingFunction>({
  { "delta_seconds", LuaTimeDeltaSeconds, "() -> number" },
  { "is_paused", LuaTimePaused, "() -> boolean" },
});
```

The same line does both: it makes the function available, and describes it. The
build runs a small program that takes all packs and writes `oxygen.d.luau`, next
to the programs and into the SDK. Types that several functions share, such as a
node, are described once, by the pack that has them.

Three things keep the list true, and the build of the engine checks each:

1. **It is complete.** Everything that is found in the table `oxygen` of a
   running engine is in the list, and the other way round.
2. **It is valid.** Luau can read it.
3. **It is right.** The scripts of the examples, and those that try each pack,
   are checked against it, and are run. A type that is wrong fails in one of the
   two.

Physics is not described yet. It is there as something without a type, so that
nothing false is said about it.

### Strict or not

Usually, only what is certainly wrong is an error (K5). `self` in a hook has no
type then, so a wrong use of `self.params.speed` is not seen. With `--!strict`,
the checker knows it: `oxygen.param.float` says "number", and `oxygen.script`
hands this on to `self.params`. A code editor uses the same knowledge to
complete names, strict or not.

Strict also means that the script must help. Where it adds a field of its own to
`self`, or takes a `dt`, the checker can ask for its type.

### Walk through: a misspelled name

```mermaid
sequenceDiagram
  participant tool as Tool
  participant analyser as Analyser
  participant luau as Luau checker
  tool->>analyser: 1. gate.lua and definitions
  Note over analyser: 2. It can be read.<br/>Parameters are fine
  analyser->>luau: 3. Check
  luau-->>analyser: 4. No fnd_one in scene
  analyser-->>tool: 5. S0503, line 14
```

1. The programmer saves `gate.lua`. A tool gives the text to the analyser, with
   the definitions of the engine that it works with.
2. The text can be read.
3. It is checked against the definitions.
4. `oxygen.scene` has no `fnd_one`.
5. The tool shows `S0503` at this place, and the advice to compare the name with
   the definitions.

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

| #   | Decision                                          | Why                                                                       | Rejected                                 |
| --- | ------------------------------------------------- | ------------------------------------------------------------------------- | ---------------------------------------- |
| D1  | Types are checked, and not only advice given      | Advice finds unknown global names, and not a misspelled member            | Lint only                                |
| D2  | The definitions are generated                     | Nobody has to keep them. Without this, types would not have been worth it | Write `oxygen.d.luau` by hand            |
| D3  | A function cannot be added without its type       | It is one more word in the line that is written anyway                    | Describe them later. Later does not come |
| D4  | Not strict, unless the script asks for it         | Most scripts have no types, and would be full of errors that are none     | Strict for all                           |
| D5  | The analyser is a library without the Lua machine | The cook and tools can use it without the engine                          | A part of the scripting module           |
| D6  | Wrong types do not stop a cook                    | The checker can be wrong, and the game cannot                             | Refuse the script                        |

## Limits

- **One file at a time** is checked. What another file does to `_G` is not
  known.
- **Very large scripts** can be too much for the checker. It says so, with
  `S0510`, and other type errors can be missing.

## Reference

The definitions are `oxygen.d.luau` beside the programs of the engine, and in
`share/oxygen/scripting` of the SDK. The same file can be given to `luau-lsp`,
the language server that code editors use for Luau.

How a function is added to a pack is in the
[guide for bindings](../../src/Oxygen/Scripting/Bindings/README.md).
