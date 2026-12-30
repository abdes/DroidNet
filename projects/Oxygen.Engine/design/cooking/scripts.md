# Cooking scripts

- **Purpose:** How a Lua file becomes a script that scenes can use.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A programmer writes a script that turns a crane. The cook reads it without
running it, finds out which settings it offers, such as the speed, and stores
them. The text itself can stay where it is, so that the next change is seen at
once, or go into the cooked content. If wanted, it is compiled too.

What a cooked script holds, and which text the game runs in the end, is
explained in [script asset](../content/script-asset.md). Giving the script to
the crane is [another step](scene-scripts.md). How a cook runs and publishes in
general is [importing](importing/README.md). This page has only what is special
when a script is cooked.

## Why

A designer wants two cranes, a fast one and a slow one, from one script. So
somebody must know that this script has a speed, that it is a number, and what
it is when nobody says anything. Only the script can say so. But a designer's
tool cannot run it to ask: it would start to look for a crane.

Also, a missing `end` should not be found when a player presses a key.

And while the programmer tries out how the crane should brake, they change the
script every minute. To wait for a cook each time would take the joy out of it.

## What happens

| #   | Situation                                              | What the programmer sees                                                              |
| --- | ------------------------------------------------------ | ------------------------------------------------------------------------------------- |
| C1  | The script is cooked                                   | A script asset with its parameters. Scenes can use it                                 |
| C2  | An `end` is missing                                    | The cook refuses, with file, line and column                                          |
| C3  | A usual value is computed: `default = base * 2`        | The cook refuses, and points at the expression. The value must be written out         |
| C4  | The script shall be changed while the game runs        | Cooks it as an external one. The game reads the file itself                           |
| C5  | The script shall be in the pak, and nobody reads files | Cooks it as an embedded one, or lets [PakTool](packaging/releasing.md#seal) put it in |
| C6  | The crane is wanted without a compiler in the game     | Has it compiled. The bytes are stored in both cases                                   |
| C7  | An external script lies outside every mount            | The cook refuses. The game could not find it either                                   |
| C8  | A file has no parameters and is used by other scripts  | It is cooked like any other                                                           |
| C9  | The script is cooked again after a change              | It replaces the old one. What scenes have set for it stays with the scenes            |

## The idea

**The script says what it offers. The cook reads that, and never runs it.**

- What it offers is written so that it can be read without running.
- So a tool, the cook and the game get the same answer from the same text.

```mermaid
flowchart LR
  file(["crane.lua"]) --> analyse["Read<br/>parameters"]
  analyse --> compile["Compile,<br/>if wanted"]
  compile --> keep["Take in the<br/>text, or its path"]
  keep --> asset[("crane.oscript")]
```

## Terms

- **Parameter**: a value that a scene can set for a script. **Declaration**: the
  place in the script that says which there are.
- **Embedded**: the text is in the cooked content. **External**: only the path
  of the file is.
- **Bytecode**: the compiled script.

## Design

### Parts

| Part                                                                                      | It decides                                       | It refuses to      |
| ----------------------------------------------------------------------------------------- | ------------------------------------------------ | ------------------ |
| [Analyser](../../src/Oxygen/Scripting/Analysis/ScriptAnalyzer.h)                          | Which parameters there are, and what is wrong    | Run the script     |
| Compiler                                                                                  | The bytecode                                     | Know about files   |
| [Pipeline](../../src/Oxygen/Cooker/Import/Internal/Pipelines/ScriptAssetImportPipeline.h) | What is stored, and where                        | Understand Lua     |
| [Job](../../src/Oxygen/Cooker/Import/Internal/Jobs/ScriptAssetImportJob.h)                | When the file is read, and when all is published | Know what is in it |

The compiler is not a part of the Cooker. The program that uses the Cooker hands
one in, as the [import tool](../../src/Oxygen/Cooker/Tools/ImportTool) does.
Whoever compiles without one gets `script.asset.compiler_unavailable`.

### Reading the parameters

A script declares its parameters in a table of plain values:

```lua
local Crane = oxygen.script {
  params = {
    speed = oxygen.param.float { default = 0.5, min = 0, unit = "rad/s" },
    load = oxygen.param.node { description = "What hangs on the hook" },
  },
}
```

The [rules](../scripting/script-parameters.md#the-declaration) are made so that
a parser can read this. The analyser gives name, kind and usual value of each
parameter, and what else the script
[declares](../scripting/script-declarations.md). These are cooked. What only
helps a person, such as the unit, is not: a tool reads it from the text.

A fault is reported as `script.` and the code that the
[analyser](../scripting/script-diagnostics.md) gives it, with file, line and
column. With an error, nothing is cooked. So a script with a missing `end` never
becomes an asset, whether it is compiled or not (C2).

### Where the text goes

| Storage    | Compiled | The cooked script has     | Good for                                  |
| ---------- | -------- | ------------------------- | ----------------------------------------- |
| `external` | No       | The path                  | Daily work                                |
| `external` | Yes      | The path and the bytecode | Work, and running where the files are not |
| `embedded` | No       | The text                  | Content that needs no file                |
| `embedded` | Yes      | The text and the bytecode | Content that starts without compiling     |

The path is a [mount path](../content/source-mounts.md), such as
`/Content/Scripts/crane.lua`, and never one of a disk. So it is right on every
machine (C7).

Text and bytecode are payloads. They go into the table and the data file for
scripts of the cooked folder, like the
[rows of other resources](importing/publishing-results.md). Equal bytes are
stored once.

### Walk through: a crane that turns

```mermaid
sequenceDiagram
  participant analyser as Analyser
  participant pipeline as Pipeline
  participant compiler as Compiler
  Note over pipeline: 1. Gets the text
  pipeline->>analyser: 2. What does it offer?
  analyser-->>pipeline: speed, load
  pipeline->>compiler: 3. Compile
  compiler-->>pipeline: Bytecode
  Note over pipeline: 4. Store bytecode<br/>and path
  Note over pipeline: 5. crane.oscript
```

1. The job reads `crane.lua` and gives the text to the pipeline.
2. The analyser finds two parameters: a speed of 0.5, and a load that each scene
   must choose.
3. The programmer wants the bytecode, so the script is compiled.
4. The script is external. The bytecode gets a row, and the path is noted.
5. The asset is stored, and published with the row.

**When it fails (C3).** The programmer writes `default = base * 2`. Step 2 stops
at this expression, with `script.S0302` and its line and column. The cook does
not guess, and does not run the script to find out. The old crane stays, and the
scenes that use it go on working.

### What is not so yet

The code departs from this design in these places:

- **The script table is replaced in place.** A cook that is interrupted leaves a
  folder that cannot be mounted
  ([#140](https://github.com/abdes/DroidNet/issues/140)).
- **Each cook of an embedded or compiled script adds its bytes again**, also if
  nothing has changed. What was there before is never removed
  ([#235](https://github.com/abdes/DroidNet/issues/235)).

## Decisions

| #   | Decision                                             | Why                                                                           | Rejected                                                                             |
| --- | ---------------------------------------------------- | ----------------------------------------------------------------------------- | ------------------------------------------------------------------------------------ |
| D1  | Parameters are read, not asked for                   | Reading is safe, and always gives the same answer                             | [Run the script](../scripting/script-parameters.md#who-could-declare-the-parameters) |
| D2  | A script with an error is not cooked                 | The author is there. The old script still works                               | Cook it, and let the game report. A player would see it                              |
| D3  | External scripts keep their path                     | A change is seen while the game runs                                          | Always take the text in. Each try would need a cook                                  |
| D4  | Bytecode is always embedded                          | It belongs to one version of the compiler, and nobody edits it                | A file beside the script. It would soon be older than the script                     |
| D5  | The compiler is handed in                            | The Cooker needs no Lua machine. Programs that never compile need none either | Link it into the Cooker                                                              |
| D6  | Units, limits and texts of parameters are not cooked | The game has no use for them                                                  | Store them. Each script would carry its manual into the pak                          |

## Limits

- **A script** can have up to 64 MiB. The cook itself has only the
  [limit for all sources](importing/reading-sources.md).
- **Lua files** are cooked one by one. The cook does not follow what a script
  loads from another file.

## Reference

| Setting          | Values                 | Usual value |
| ---------------- | ---------------------- | ----------- |
| `script_storage` | `embedded`, `external` | `embedded`  |
| `compile`        | `true`, `false`        | `false`     |
| `compile_mode`   | `debug`, `optimized`   | `optimized` |

```json
{
  "id": "crane",
  "type": "script",
  "source": "/Content/Scripts/crane.lua",
  "virtual_path": "/Content/Scripts/crane.oscript",
  "script_storage": "external"
}
```

The
[`script` command](../../src/Oxygen/Cooker/Tools/ImportTool/README.md#script)
cooks a single file.
