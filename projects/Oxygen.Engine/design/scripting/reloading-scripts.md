# Reloading scripts

- **Purpose:** How a script that is saved gets into the running game.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

The programmer changes how the crane brakes, and saves. A moment later, every
crane in the running harbour brakes the new way. If the file has an error, the
cranes go on as before, and the error is shown. This works for scripts whose
file is on the machine. A game that was shipped has no such files.

How a script is compiled and gets its slot the first time is
[starting scripts](starting-scripts.md).

## Why

How hard a crane should brake cannot be calculated. It must be seen. Whoever
tries twenty values, and has to cook and start the harbour for each, loses the
feeling for the difference between two of them.

While somebody types, the file is wrong most of the time. They save with a
missing bracket, look up, and all cranes have fallen over? Then nobody would
save before they are sure, and that is the end of trying.

## What happens

| #   | Situation                                                       | What the programmer sees                                                                                                  |
| --- | --------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| S1  | A script is saved                                               | Within a fraction of a second, all nodes that use it run the new one. They [start anew](script-instances.md#what-happens) |
| S2  | It is saved with an error                                       | The error, with its line. The old script goes on                                                                          |
| S3  | It is saved again without the error                             | As S1                                                                                                                     |
| S4  | A crane stands still because its script failed                  | It starts with the next save that has no error                                                                            |
| S5  | A parameter is new in the text                                  | It has its usual value at once. Nothing must be cooked                                                                    |
| S6  | A parameter is gone, or of another kind, and a scene sets it    | The value is dropped, and this is reported for each node. The script runs                                                 |
| S7  | The file was missing when the scene started, and is created now | The crane starts                                                                                                          |
| S8  | A script is saved that no node uses                             | Nothing                                                                                                                   |
| S9  | Folders are moved or deleted, or another version is checked out | What changed is reloaded, and the game goes on                                                                            |
| S10 | Everything shall be read again                                  | The command `scripting.reload_all`                                                                                        |

## The idea

**The new script goes only where the old one ran, and only when it is known to
be good.**

- It is read, checked and compiled beside the running one. Then it takes its
  place in one step.
- For the slot, this is the same as getting its code the first time.

```mermaid
flowchart LR
  save(["Saved"]) --> who["Which scripts<br/>use this file?"]
  who --> read["Read<br/>parameters"]
  read --> compile["Compile"]
  compile --> install["Put into<br/>each slot"]
  read -->|error| keep(["Old one<br/>goes on"])
  compile -->|error| keep
```

## Terms

_External_, _mount_ and _parameter_ are used as in the
[script asset](../content/script-asset.md). A **source folder** is the folder on
this machine that belongs to a [mount](../content/source-mounts.md).

## Design

### Parts

| Part                                                                    | It decides                                                                  | It refuses to              |
| ----------------------------------------------------------------------- | --------------------------------------------------------------------------- | -------------------------- |
| [Watcher](../../src/Oxygen/Engine/Scripting/ScriptHotReloadService.h)   | Which file has changed                                                      | Know which script it is    |
| [Source reload](../../src/Oxygen/Scripting/Module/ScriptSourceReload.h) | Which scripts of the scene that concerns, and whether they get the new code | Look at files by itself    |
| [Compilation service](starting-scripts.md#compiling)                    | The bytecode                                                                | Know that it is a reload   |
| [Scripting module](script-instances.md)                                 | When the old instance ends and the new one starts                           | Keep anything between them |

What they promise:

- A slot has always the old code or the new one, and the parameters that belong
  to it.
- An error changes nothing in the scene, whatever its kind.
- The file is only read, and other programs can go on writing it.

### Noticing a change

The watcher looks at the source folders of all mounts, ten times in a second,
and at the time of each `.lua` and `.luau` file in them. A file that is new, or
has another time, has changed. It waits another tenth of a second, so that the
program that saves can finish.

Folders and files can come and go while it looks. What it cannot read, it leaves
out until the next time (S9).

The host decides whether there is a watcher at all. The player, for example, has
one if it was started with source folders.

### From the file to the slots

1. **Which scripts?** All scripts of the scene are asked for their file, as at
   the [start](../content/script-asset.md#choosing-what-runs). It is compared as
   a file, not as a text, so it does not matter how a path is written.
2. **Read.** The analyser takes the parameters from the new text. With an error,
   it ends here.
3. **Compile**, beside the game, in the
   [service](starting-scripts.md#compiling). With an error, it ends here.
4. **Put it into each slot** of the script, at the start of a frame: first the
   new parameters, then the code. Values that no longer
   [fit](script-parameters.md#which-value-counts) are dropped, one diagnostic
   for each.
5. **Start anew.** The old instance gets its `on_destroy`, and the new one
   starts in the gameplay phase.

A slot that had failed is treated like all others. For it, this is the first
start (S4).

The script asset on the disk does not change. Who starts the game again gets the
text of the file again, and a player gets the
[cooked one](../cooking/scripts.md).

### Walk through: brakes

```mermaid
sequenceDiagram
  participant watcher as Watcher
  participant reload as Source reload
  participant service as Compilation service
  participant slot as Crane's slots
  watcher->>reload: 1. crane.lua changed
  Note over reload: 2. crane uses it.<br/>Parameters are fine
  reload->>service: 3. Compile
  Note over slot: 4. Cranes turn on
  service-->>reload: 5. Bytecode
  reload->>slot: 6. New parameters,<br/>new code
  Note over slot: 7. Old instances end,<br/>new ones start
```

1. The programmer saves. The watcher sees the new time.
2. One script of the harbour has this file. Its parameters can be read.
3. The text goes to the compiler.
4. Meanwhile, nothing has changed for the cranes.
5. The bytecode is there.
6. Both cranes get it.
7. They start from their first position, and brake the new way.

**When it fails (S2).** A bracket is missing. Step 2 ends with `S0101`, its line
and its column. The cranes turn as before, with the old brakes. The programmer
adds the bracket and saves, and it goes through to step 7.

### What is not so yet

The code departs from this design in these places:

- **A file that is created is not noticed (S7).** The crane starts only when the
  file is saved a second time
  ([#244](https://github.com/abdes/DroidNet/issues/244)).
- **A folder that goes while the watcher looks ends the game (S9).** This can
  happen when another version is checked out
  ([#243](https://github.com/abdes/DroidNet/issues/243)).
- **Scripts that a script has put on a node are mixed up.** If the file of one
  is saved, all of them get its code
  ([more about them](script-instances.md#what-is-not-so-yet))
  ([#240](https://github.com/abdes/DroidNet/issues/240)).

## Decisions

| #   | Decision                                                | Why                                                                           | Rejected                                                                                    |
| --- | ------------------------------------------------------- | ----------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------- |
| D1  | The text is reloaded, not the cooked script             | Nobody waits for a cook                                                       | Cook again, and reload the asset. It takes longer, and needs a cook that runs with the game |
| D2  | An error keeps the old script                           | People save files that are not finished                                       | Stop the cranes until the file is right                                                     |
| D3  | The code is replaced, never changed in place            | Two slots can share it. And an instance always has one text from start to end | Change the bytes that the slots share. Instances would notice by accident, or not at all    |
| D4  | The new parameters come with the new code               | A script that reads `rate` must find it                                       | Keep the cooked ones until the next cook                                                    |
| D5  | The watcher asks for the times of files again and again | It works on every disk and in every folder that a machine can mount           | Be told by the system. It is quicker, and says less on network folders                      |

## Limits

- **Everything the instances knew is lost.** See
  [the decision](script-instances.md#decisions).
- **Only the scene that is shown** is reloaded.
- **The watcher works on the main thread.** It took 2.5 ms for 5,000 files on
  the machine where this was measured. Source folders with very many files make
  this noticeable. Then the setting for the time between two looks helps.
- **Only the text** is reloaded. A material that a script uses is not.

## Reference

| Setting or command                | What it does                                         |
| --------------------------------- | ---------------------------------------------------- |
| `ngin.scripting.hot_reload`       | Switches the watcher on and off                      |
| `ngin.scripting.poll_interval_ms` | Time between two looks. Usually 100                  |
| `scripting.reload_all`            | Reads all scripts of the scene that have a file      |
| `scripting.list_mounts`           | Shows the source folders, and whether they are there |
