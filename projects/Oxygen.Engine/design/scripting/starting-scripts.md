# Starting scripts

- **Purpose:** How the scripts of a loaded scene get ready to run.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-29

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

The harbour is loaded, and its nodes are there. Now each crane gets its script:
a slot on the node, with its order and its values, and then the code. Bytecode
is ready at once. A text is compiled first, and the game waits for it, as it
waits for the files of the scene. A script that cannot be had leaves its own
crane standing, and nothing else.

What happens then is [script instances](script-instances.md). Which text or
bytes a script runs is chosen by the [script asset](../content/script-asset.md).
How the nodes got there is
[scene instantiation](../runtime/scene-instantiation.md).

## Why

A cooked harbour says "crane 2 runs `crane`, with a speed of 2 and the load
`crate`". It cannot say more, since nothing exists yet. Which node is `crate`,
now that the harbour was put into a larger scene, twice?

Between this sentence and a crane that turns, much can go wrong. The script is
missing from the patch. The programmer's file has no `end`. Each of these is one
crane, and must not be the reason why a level does not load.

And if a hundred lamps run the same script, nobody wants to wait while it is
compiled a hundred times.

## What happens

| #   | Situation                                              | What happens                                                                                                   |
| --- | ------------------------------------------------------ | -------------------------------------------------------------------------------------------------------------- |
| B1  | The cooked scripts have bytecode, and no file is there | All cranes start in the next gameplay phase                                                                    |
| B2  | The programmer works with files                        | The scene appears when all its scripts are compiled. Then all cranes start together                            |
| B3  | A hundred lamps run one script                         | It is compiled once                                                                                            |
| B4  | The game is started again, and no file has changed     | Nothing is compiled. The results of the last time are taken                                                    |
| B5  | The script asset is missing                            | The slot fails, with a message that names the crane and the key of the script. All others run                  |
| B6  | The file has an error                                  | As B5, with the line. Nobody waits for it. The crane starts when the file is [corrected](reloading-scripts.md) |
| B7  | A value does not fit the script any more               | The script runs with its [usual value](script-parameters.md#which-value-counts)                                |
| B8  | The harbour is in a scene twice                        | Each crane finds the load of its own harbour                                                                   |
| B9  | The crane is destroyed while its script is compiled    | Nothing. The result is not used                                                                                |

## The idea

**A scene plays when each of its scripts is ready or has failed. It never fails
because of one.**

- Each slot ends in one of three states: ready, being compiled, or failed.
- The host gets a list of what became of each one, and can show it.
- The host shows the scene and lets it tick only when no slot is being compiled
  any more. Meanwhile it says that it is loading. So all scripts start in the
  same tick, and the game begins in the same way on every machine.

```mermaid
flowchart LR
  slot(["Cooked slot"]) --> add["Slot on<br/>the node"]
  add --> values["Check values,<br/>find nodes"]
  values --> code{"Which<br/>code?"}
  code -->|bytecode| ready(["Ready"])
  code -->|text| compile["Compile<br/>beside the frames"]
  code -->|none| failed(["Failed"])
  compile --> ready
  compile --> failed
```

## Terms

- **Attach**: give a node the script slots that its scene asks for.
- **Host**: the program that runs the engine and shows the scene.
- **Occurrence**: one of the scenes that a
  [composed scene](../runtime/scene-composition.md) is made of. The harbour that
  is there twice has two of them.

## Design

### Parts

| Part                                                                                | It decides                                                                                       | It refuses to                |
| ----------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------ | ---------------------------- |
| [Scene attachment](../../src/Oxygen/Scripting/Attachment/SceneScriptAttachment.h)   | Which slots a node gets, with which values, and what became of each                              | Create nodes, or load assets |
| [Slot code](../../src/Oxygen/Scripting/Attachment/SlotCodeProvider.h)               | How a slot gets its code, also one that [a script adds](scene-scripting-api.md#scripts-on-nodes) | Mark a slot as failed        |
| [Resolver](../content/script-asset.md#choosing-what-runs)                           | Whether file, bytecode or text is taken                                                          | Compile                      |
| [Compilation service](../../src/Oxygen/Engine/Scripting/ScriptCompilationService.h) | When something is compiled, and whether it has to be                                             | Know Lua, or a scene         |
| [Luau compiler](../../src/Oxygen/Scripting/Compilers/LuauScriptCompiler.h)          | The bytecode, or the errors                                                                      | Know who asked               |

Whoever makes the nodes calls the attachment, after all nodes are there. The
scripts are loaded by then, because the scene depends on them.

What the attachment promises:

- Every slot of the scene is on its node, also one that failed. So positions are
  those of the scene, and a corrected script finds its place.
- Every value that was not taken, and every slot that failed, has a
  [diagnostic](script-diagnostics.md) in the result.
- What fails later, in the compiler, goes to a function that the host has given.

### One slot after the other

For each slot, in the order of the scene:

1. **Find the script**, by its key. If it is not loaded, the slot fails (B5).
2. **Put the slot on the node**, with its execution order.
3. **Check its values**, and take those that
   [fit](script-parameters.md#which-value-counts).
4. **Find the nodes** that its values name. A value names a node of the scene
   that has set it. That can be the harbour, or a scene around it that has
   changed the harbour's crane. So the node is looked for among those that were
   made for exactly this occurrence (B8).
5. **Get the code.** Bytecode makes the slot ready. A text goes to the
   compilation service. If there is nothing, or a file that cannot be read, the
   slot fails.

### Compiling

The service compiles on worker threads. The frames go on, so a loading screen
can move, and the results come at the start of a frame, on the main thread.

- **The same work is done once.** A job is known by the script, its text, the
  compiler and its mode. Who asks for a job that is running waits for the same
  result (B3).
- **What was compiled is kept**, in memory and in a file (B4). A changed text is
  another job, so an old result is never taken for it. If the file is damaged,
  it is not used, and all is compiled again.
- **An error is not kept.** The next one who asks has it compiled again.

Scripts that are compiled in the game always keep their line numbers.

### Changing a value later

A tool can change a value of one slot while the scene runs. The attachment does
steps 3 and 4 again, for this one parameter. If the change is taken back, the
value of the scene counts again, or else the usual one. What the running
instance sees is said in [script instances](script-instances.md#what-happens).

### Walk through: two cranes, one text

```mermaid
sequenceDiagram
  participant attach as Attachment
  participant slot as Slots
  participant service as Compilation service
  attach->>slot: 1. Crane 1: speed 0.5
  attach->>service: 2. Compile crane.lua
  attach->>slot: 3. Crane 2: speed 2
  attach->>service: 4. Compile crane.lua
  Note over service: 5. One job
    service->>slot: 6. Bytecode for both
  Note over slot: 7. The harbour<br/>is shown
  Note over slot: 8. Both start
```

1. Crane 1 gets its slot and its speed.
2. The programmer has the file, so it goes to the service.
3. Crane 2 gets its slot, and the crate that hangs on it.
4. Its script is the same text.
5. The service sees that this is the same job.
6. A few frames later, the bytecode comes, and both slots are ready.
7. No slot is being compiled any more, so the harbour is shown.
8. In its first tick, both cranes start.

**When it fails (B6).** The file has no `end`. In step 6, both slots get the
error instead, with file, line and column, and the host gets a diagnostic for
each crane. The lamps, the gate and the ships run. The programmer adds the
`end`, saves, and both cranes start.

### What is not so yet

The code departs from this design in these places:

- **At the start of a run, the cooked parameters count**, even if the file is
  taken. A parameter that was added since the last cook is `nil`, and a changed
  usual value is not used, until the file is saved again while the game runs
  ([#236](https://github.com/abdes/DroidNet/issues/236)).

## Decisions

| #   | Decision                                                | Why                                                                                                                                                                                                             | Rejected                                                                                                                                     |
| --- | ------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | The engine attaches scripts                             | Every host needs it, and gets it right                                                                                                                                                                          | Each host does it. The first examples did, and each new host had to copy them                                                                |
| D2  | A failed slot does not fail the scene                   | One crane that stands is easier to find than a level that does not load                                                                                                                                         | Refuse the scene                                                                                                                             |
| D3  | A scene waits for the compiler                          | A player sees a loading screen, and never a scene that stands still or begins in pieces. The game begins in the same way on every machine. What was compiled is kept, so a programmer waits once after a change | Show the scene at once, and start each crane when its script is ready. The programmer sees the harbour sooner, but each start is another one |
| D4  | Values are checked again, although the cook has done it | A script can be cooked, patched or edited after the scene                                                                                                                                                       | Trust the cook. A text would come where the script expects a number                                                                          |
| D5  | Failed slots stay on the node                           | Positions stay right, and a reload can repair the slot                                                                                                                                                          | Leave them out                                                                                                                               |
| D6  | One service compiles, for scenes and for reloads        | One place knows what was compiled already                                                                                                                                                                       | Compile where the text is found                                                                                                              |

## Limits

- **In memory**, the service keeps 8 MiB of bytecode, unless the setting
  `scripting.cache_budget_mb` says otherwise.
- **The file with the results only grows.** Every text that was ever compiled is
  in it. It can be deleted at any time.
- **Only the scripts are waited for.** The
  [pipelines of the graphics card](../../ROADMAP.md#vx-pipeline-01) are made
  when they are first drawn with, in the middle of a picture.

## Reference

| Setting or command               | What it does                                         |
| -------------------------------- | ---------------------------------------------------- |
| `scripting.cache_budget_mb`      | Memory for compiled scripts, in MiB                  |
| `scripting.deferred_persistence` | Write the file only at the end, or after each script |
| `scripting.stats`                | Tells what was compiled, and what was kept           |
| `scripting.flush_cache`          | Writes the file now                                  |

The place of the file is `ScriptBytecodeCachePath` of the
[path configuration](../../src/Oxygen/Config/PathFinderConfig.h), and
`bin/Oxygen/scripts.bin` if the host says nothing.
