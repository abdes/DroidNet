# Releasing

- **Purpose:** What the packaging program does around the library: complete the
  sources, publish the files of a release together, and report the run.
- **Status:** Partly built. A run that is refused while it is prepared writes no
  report, so the report of the run before stays there:
  [#189](https://github.com/abdes/DroidNet/issues/189). And the error for a
  script that cannot be found does not name the script:
  [#190](https://github.com/abdes/DroidNet/issues/190).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Design](#design) · [Decisions](#decisions) · [Limits](#limits)

This is the part of [packaging](README.md) that a build machine meets. The
library builds a correct pak, or none. The program takes care of what lies
before and after it. Before: scripts that are still outside files are brought
into the content. After: the pak, its catalog and its manifest take the place of
the last release together, and a report says what happened.

How it is used is told by `Oxygen.Cooker.PakTool --help` and by its
[user guide](../../../src/Oxygen/Cooker/Tools/PakTool/README.md).

## Why

The build machine packs the harbour every night, into the same folder. At night
nobody is watching.

One night the disk is full. The new pak is complete, but the manifest could not
be written. In the morning a script uploads the folder: a pak of today with a
manifest of yesterday. The digests do not match, and no player can update.

In another night everything works, but the crane does not move. Its script lies
in the folder of the programmer who wrote it. On their machine the game finds
it.

## What happens

The numbers `S` are those of the [introduction](README.md#what-happens).

| #   | Situation                                 | What the person sees                                                                              |
| --- | ----------------------------------------- | ------------------------------------------------------------------------------------------------- |
| R1  | The build succeeds                        | Pak, catalog and manifest are replaced. Exit code 0.                                              |
| R2  | A path is wrong, or a base cannot be read | Refused before anything is built. Exit code 2.                                                    |
| R3  | Two options name the same file            | Refused with `paktool.prepare.path_conflict`, also when the two are spelled differently.          |
| R4  | The content has an error                  | The errors are listed. The last release is untouched. Exit code 3.                                |
| S9  | A script is still an outside file         | It is in the pak. The cooked folder is not changed.                                               |
| R5  | The mount of the script is not known      | Refused with `paktool.script_seal.external_source_mount_unbound`. Exit code 2.                    |
| S10 | The manifest cannot take its place        | The pak and the catalog are taken back. The last release is whole again. Exit code 4.             |
| R6  | And one of them cannot be taken back      | Its last version stays beside it as `.previous`. A warning and the report say so.                 |
| R7  | Only the report cannot be written         | The release is published, but the exit code is 4: the machine would otherwise read an old report. |
| R8  | A program reads the result of the night   | It reads one JSON file, also after a failure. It never reads the text of the console.             |
| R9  | The program is started without a command  | It says so, and how to get help. Exit code 1.                                                     |

## The idea

**Everything is finished beside the release. Then it takes its place, all of it
or none.**

```mermaid
sequenceDiagram
  participant L as Library
  participant P as Program
  participant R as Release
  Note over P: check paths,<br/>read bases,<br/>seal scripts
  P->>L: build
  L-->>P: staged pak, manifest
  Note over P: stage the catalog
  P->>R: move the old files aside
  P->>R: move the new files in
  Note over P: delete the old files,<br/>write the report
```

## Design

| Part                                                                                      | It decides                                               | It refuses                                           |
| ----------------------------------------------------------------------------------------- | -------------------------------------------------------- | ---------------------------------------------------- |
| [`RequestPreparation`](../../../src/Oxygen/Cooker/Tools/PakTool/RequestPreparation.cpp)   | Whether the options make a request that can be tried     | To repair an option                                  |
| [`ScriptSealing`](../../../src/Oxygen/Cooker/Tools/PakTool/ScriptSealing.cpp)             | Which scripts must be brought in, and from where         | To compile, and to change a cooked folder            |
| `PakBuilder`                                                                              | Everything about the pak, see [there](building-a-pak.md) |                                                      |
| [`ArtifactPublication`](../../../src/Oxygen/Cooker/Tools/PakTool/ArtifactPublication.cpp) | In which order files take their place, and come back     | To delete the last copy of a file                    |
| [`BuildReportJson`](../../../src/Oxygen/Cooker/Tools/PakTool/BuildReportJson.cpp)         | The form of the report                                   | To compute anything that the library already counted |
| [`CommandExecution`](../../../src/Oxygen/Cooker/Tools/PakTool/CommandExecution.cpp)       | The order of these steps, and the exit code              | To go on after a failure                             |

### Prepare

All that can be known without building is checked first: the sources exist and
are of the right kind, the outputs can be files, the source key is a UUID of
version 7, the bases and dependencies are readable paks.

All paths are compared with each other, including those of the staged files and
of the files that are moved aside. They are compared after links and relative
parts are resolved, so no spelling lets an output overwrite an input.

### Seal

While the game is made, a cooked script may name its source instead of holding
it, so the programmer sees a change at once. At the player's there is no such
file. The runtime does not look for scripts outside a pak. So the program closes
this gap for each cooked folder, before the library sees it:

- A script that names an outside source, and has neither a source nor bytecode
  in the content, gets the text of that source.
- A script that already has one of the two keeps what it has. Nothing is
  compiled, and nothing is said about a script being up to date.
- In each case the path of the outside source is removed. A shipped file does
  not tell where things lay on somebody's disk.

The source is found by its mount path, `/<Mount>/<path in the mount>`, in the
folder of that [source mount](../../content/source-mounts.md). There is one
folder for a name, and no search. A path that leaves its mount is refused.

The cooked folder is never written. What sealing changes, a few descriptors, the
script tables and the index, goes into a staged folder beside the output. For
all other files, that folder shows those of the original. So a large folder is
not copied. Two programs that pack at the same time use two staged folders.

The library compares and lists the sealed content. So a patch sees a script that
changed, although it changed outside the cooked folder.

### Publish

1. The library writes the pak and the manifest under staged names beside their
   final places. The program adds the copy of the catalog. The same folder means
   the same disk, so moving is one step and copies nothing.
2. If the build has an error, the staged files are removed. That is all.
3. Else the pak, the catalog and the manifest take their places, in this order.
   A file that is replaced is first moved aside, as `<name>.previous`.
4. When one of them fails, those before it are taken back in reverse order: the
   old file returns, and where there was none, the new one is removed.
5. At the end the files that were moved aside are deleted. A file whose return
   failed is kept, since it is the last copy.

A step that fails while taking back or cleaning up is a warning and is listed in
the report, but it does not hide the first error.

### Report

The report is not a part of the release. It describes how the publication went,
so it is written after it, whatever the outcome.

It holds the request, the paths, whether each final file is the one of this run,
the counts, the times, the diagnostics, the error of the program itself, and the
steps of the clean-up that failed. Its form is given by a
[schema](../../../src/Oxygen/Cooker/Tools/PakTool/Schemas/oxygen.pak-build-report.schema.json)
with a version. It is information only: nothing that is built depends on it.

Every run that was asked for a report leaves one, or its exit code is 4. Today a
run that fails while it is prepared leaves none. Whoever reads the file then
finds the result of the run before.

### Tell

- The console is for people: what is asked, what went wrong with its code, the
  counts and the times. Errors and warnings go to the error stream.
- The log of the engine is for whoever works on the program. It never replaces a
  line of the console.
- The exit code tells who must act: the caller (1), the one who set up the
  machine (2), the one who made the content (3), or the one who looks after the
  disk and the program (4).

## Decisions

| #   | Decision                                                    | Why                                                                      | Rejected                                                                                       |
| --- | ----------------------------------------------------------- | ------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------- |
| D19 | The files of a release change together                      | A pak and a manifest of two builds are worse than no new build           | Writing each one when it is ready                                                              |
| D20 | A failed build publishes nothing, not even what is correct  | The last release is known to work                                        | Publishing the pak without its manifest                                                        |
| D21 | Scripts are sealed when packing, not when cooking           | During the work they must stay outside, so that a change is seen at once | Always cooking the source into the folder. Or loading outside scripts at the player's          |
| D22 | Sealing works on a staged view of the folder                | The folder may be in use, and it is large                                | Changing the folder, or copying it                                                             |
| D23 | The report comes last, and outside of the release           | It must tell whether the publication worked                              | Publishing it with the other files. It would have to claim a success that has not happened yet |
| D24 | Everything that decides about a pak is an option of the run | The command line of a build says all that went into it                   | Finding dependencies or bases by looking into folders                                          |

## Limits

- **A power cut** between two moves leaves a mix: the pak is new, the manifest
  still the old one, or a file exists only as `.previous`. Nothing repairs this
  by itself. Running the same build again does.
- **Two runs with the same outputs** at the same time use the same staged names,
  and disturb each other. Give each one its own place.
- **One pak per run.** Packing several paks, only planning, or only checking,
  are [ideas for later](../../../ROADMAP.md#more-from-paktool).
