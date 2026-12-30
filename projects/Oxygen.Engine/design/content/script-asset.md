# Script asset

- **Purpose:** What a cooked script holds, and which text the game runs in the
  end.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A cooked script is a small asset with a name, the parameters that it offers, and
up to three ways to get at the program: a file on the programmer's disk, the
bytecode, and the text. The game takes the first one that is there. So a
programmer sees a change at once, and a player needs no files, with the same
scene.

How a script is cooked is [cooking scripts](../cooking/scripts.md). How a scene
gets its scripts is [scripts of a scene](../cooking/scene-scripts.md). How
scripts run is [script instances](../scripting/script-instances.md).

## Why

The crane runs on two kinds of machines. On the programmer's, its script is a
file that changes every few minutes. On the player's, there is a pak and nothing
else.

If scenes named the file, the player's game would look for a folder that does
not exist. If they named the cooked bytes, the programmer would have to cook
after each change. The scene should not have to know which of the two it is.

And before the script runs at all, others want to know what it offers: the cook,
to check the speed that a scene sets, and a tool, to show a field for it.

## What happens

| #   | Situation                                                   | What happens                                                                                       |
| --- | ----------------------------------------------------------- | -------------------------------------------------------------------------------------------------- |
| R1  | The programmer runs the harbour, with the folder of scripts | The file is read and compiled. A change to it is [seen at once](../scripting/reloading-scripts.md) |
| R2  | A player runs it from a pak                                 | The bytecode runs, or the text is compiled at the start                                            |
| R3  | The folder is there, and this one file is not               | As R2                                                                                              |
| R4  | The file is there, and cannot be read                       | The script does not run, and the message names the file. An old copy is not run instead            |
| R5  | There is nothing: no file, no bytecode, no text             | The script does not run, and the scene does. The message says what is missing                      |
| R6  | A scene sets no speed                                       | The crane turns at the usual speed that the script declares                                        |
| R7  | A patch brings a new crane script                           | It has the same key, so every scene runs it                                                        |

## The idea

**A scene names a script. What runs is found out where it runs.**

- The nearest to the author wins: the file, then the bytecode, then the text.
- What a script offers is part of the asset. Nobody has to read the program to
  learn it.

```mermaid
flowchart LR
  scene(["Scene"]) -->|names| asset["Script asset:<br/>parameters"]
  asset --> file{"File<br/>there?"}
  file -->|yes| source["Run the file"]
  file -->|no| byte{"Bytecode<br/>there?"}
  byte -->|yes| run["Run it"]
  byte -->|no| text["Run the text"]
```

## Terms

_Parameter_, _embedded_, _external_ and _bytecode_ are explained in
[cooking scripts](../cooking/scripts.md#terms).

## Design

### Parts

| Part                                                                   | It decides                       | It refuses to         |
| ---------------------------------------------------------------------- | -------------------------------- | --------------------- |
| [Records](../../src/Oxygen/Data/PakFormat_scripting.h)                 | What a cooked script can say     | Hold a path of a disk |
| [Loader](../../src/Oxygen/Content/Loaders/ScriptLoader.h)              | Whether an asset is well formed  | Choose what runs      |
| [Resolver](../../src/Oxygen/Scripting/Resolver/ScriptSourceResolver.h) | Which of the three ways is taken | Compile               |

The loader is the only reader of the format. The cook uses it as well, when it
checks what a scene sets.

### What it holds

- **Its name**, for people.
- **Its parameters**: for each one the name, the kind and the usual value. A
  parameter that is an asset has the kind of asset instead of a value, since
  only a scene can choose one. One that is a node has none.
- **What else it declares**: its state, and the messages that it hears and says,
  with their values. For each value of a message, it says whether there is a
  usual one.
- **The path of its file**, if it is external. It is a
  [mount path](source-mounts.md), so it means the right file on every machine
  that has the mount.
- **Two payloads**, both optional: the bytecode and the text. They are rows of
  the [resource table](content-model.md) for scripts, and are loaded with the
  asset.

It does not hold which scenes use it, or the values that they set. Those are in
the [scene](scene-asset.md).

### Choosing what runs

1. **The file.** It is taken if the asset has a path, this run knows the mount,
   and the file is there. If only one of these is missing, the next way is
   tried, without a message: at a player's this is normal (R2).
2. **The bytecode.**
3. **The text**, which is compiled first.

One case is different. If the file is there but cannot be read, nothing else is
tried (R4). The programmer has just changed it, and would otherwise look at an
old crane, and wonder why the change does nothing.

When the file is taken, its parameters count too, and not those that were
cooked. So a new parameter works before anybody cooks.

A pak has [no path of a file](../cooking/packaging/releasing.md#seal). There,
only the second and the third way are left.

### Walk through: the crane on two machines

1. The harbour is loaded, and the crane script with it. It is external, and was
   compiled.
2. **At the programmer's**, the run was given the folder of the mount `Content`.
   The resolver finds `Scripts/crane.lua` there. The file is compiled and runs.
   The bytecode is not used.
3. **At the player's**, the script comes from a pak and has no path. The
   bytecode runs.

**When it fails (R4).** Another program holds `crane.lua` locked. The resolver
says that it cannot open the file, with its path. The crane stands still, and
the rest of the harbour runs.

### What is not so yet

- **At the start of a run, the cooked parameters count**, even if the file is
  taken. A parameter that was added since the last cook is missing until the
  file is saved again while the game runs
  ([#236](https://github.com/abdes/DroidNet/issues/236)).

## Decisions

| #   | Decision                                    | Why                                                            | Rejected                                                                              |
| --- | ------------------------------------------- | -------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| D1  | One asset with several ways to the program  | Scenes are the same on every machine                           | One asset for work and one for players. Each scene would have to be cooked for both   |
| D2  | The file wins                               | It is the newest                                               | The bytecode wins, because it starts faster. The programmer's change would do nothing |
| D3  | A file that cannot be read stops the search | An old crane that runs hides the fault                         | Take the bytecode. It works, and is wrong                                             |
| D4  | A path is a mount path                      | It is right on each machine, and tells nobody how a disk looks | A path of the disk                                                                    |
| D5  | Parameters are in the asset                 | They can be checked without the text, which may not be there   | Read them from the text each time. A script with bytecode only would have none        |

## Limits

- **A script** has up to 64 MiB.
- **Luau** is the only language. The format has a field for it.
- **Payloads are not compressed**, although the format could say so.

## Reference

The records are in
[PakFormat_scripting.h](../../src/Oxygen/Data/PakFormat_scripting.h):

```text
ScriptAssetDesc           78 bytes
ScriptDeclarationRecord   27 bytes, one row for each parameter, state, message
                          and value of a message: a ScriptParamRecord, what the
                          row is, and whether it has a usual value.
                          The values of a message follow its row
text                      names, values that are texts, the path of the file

ScriptResourceDesc        47 bytes, one row for each payload:
                          where it is, its size, whether it is bytecode or text,
                          and its SHA-256
```

`ScriptParamRecord`, of 25 bytes, is also used in scenes, for the values that
they set. There, a node is a real one, and an asset has a key.
