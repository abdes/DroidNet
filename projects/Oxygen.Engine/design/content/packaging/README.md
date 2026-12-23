# Packaging content

- **Purpose:** How cooked content becomes the files that a game ships, and how a
  released game is changed without shipping it again.
- **Status:** Partly built. What is missing is in the status of each part.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [The parts](#the-parts) ·
[One release and one patch](#one-release-and-one-patch) ·
[Decisions](#decisions)

While a game is made, its cooked content is a folder of many files that changes
all day. What ships is one file that never changes: a pak. This design says how
the one becomes the other. The same step makes a patch, which is a pak with only
the difference to what the players already have. Whatever goes wrong on the way,
the files of the last release stay as they were.

## Why

A small studio finishes a game about a harbour. Its cooked folder holds four
years of work: the ships of today, but also meshes that nobody uses since the
second year. The crates on the quay use the box and the grey material of the
engine, which are not in the folder at all. And the crane is moved by a script
that is still a text file on the disk of one programmer.

The players must get one file with everything the game needs, and nothing else.

A week after the release, a sail shows the wrong image. The image has two
megabytes, the game has two gigabytes. The players should download the first,
not the second. And a player who still has the release of last month must not
end up with a new sail on an old ship.

In scope: everything between cooked content and the published files of a release
or a patch.

Out of scope, and who owns it:

| Subject                                              | Owner                                                                                                    |
| ---------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| How content is cooked                                | [Importing content](../importing/README.md)                                                              |
| How a cooked folder or a pak is read                 | [Cooked sources](../cooked-sources/README.md)                                                            |
| The bytes of a pak                                   | [Pak format](../pak-format.md)                                                                           |
| Which mounted pak wins, and which mounts are refused | [Patch resolution](../patch-resolution.md)                                                               |
| How an asset names other assets and its data         | [Asset references](../asset-references.md)                                                               |
| The commands and options of the tool                 | `Oxygen.Cooker.PakTool --help`, and its [user guide](../../../src/Oxygen/Cooker/Tools/PakTool/README.md) |

## What happens

| #   | Situation                                           | What the person does and sees                                                                                    |
| --- | --------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------- |
| S1  | The harbour is released                             | Packs the cooked folder. Gets one pak with all assets and only the data that they use.                           |
| S2  | The crates use a box of the engine                  | Names the engine's pak. Nothing of it is copied. The game's pak records that it needs that box.                  |
| S3  | One sail is wrong after the release                 | Builds a patch from the corrected folder and the released pak. It holds the assets that changed, and their data. |
| S4  | A boat is removed from the game                     | The patch records that the boat is gone. The released pak still has it, but the game no longer finds it.         |
| S5  | A second correction follows                         | Chooses: a patch on top of the first patch, or one that replaces it.                                             |
| S6  | A player has another release than the patch expects | The game refuses to mount the patch. It never mixes the two.                                                     |
| S7  | The engine's pak is replaced by a newer one         | The game still mounts, as long as the box is there.                                                              |
| S8  | An asset names another one that is nowhere          | No pak is written. The error names both assets.                                                                  |
| S9  | A script is still a file outside the cooked folder  | It is put into the pak. If it cannot be found, no pak is written.                                                |
| S10 | The disk is full, or anything else fails            | The errors say why. The pak, catalog and manifest of the last release are untouched.                             |
| S11 | The same content is packed twice                    | The two paks are identical, byte for byte.                                                                       |
| S12 | The game and its patches become one new release     | Packs the paks themselves, without the cooked folder.                                                            |
| S13 | The folder is cooked again while it is packed       | The pak holds the content of the moment at which packing began.                                                  |

## The idea

**The sources say what the content must be. The pak holds what the layers below
it do not already provide.**

- For a full pak nothing is below, so it holds everything.
- For a patch, the released paks are below. It holds the difference.
- Content of another mount, such as the engine's, is below as well. It is
  recorded as a need, and never copied.

One planner answers these three cases with the same steps, and one writer writes
the answer. A patch is not a second way to build a pak.

```mermaid
flowchart LR
  sources[("Sources:<br/>the content<br/>as it must be")] --> planner["Planner"]
  below[("Layers below:<br/>bases and<br/>dependencies")] --> planner
  planner -->|complete,<br/>checked plan| writer["Writer"]
  writer --> staged[("Staged<br/>files")]
  staged -->|all of them,<br/>or none| release[("Release")]
```

## Terms

- **Cooked source**: cooked content of one mount, as a loose cooked root (a
  folder) or as a pak.
- **Mount**: the first part of the virtual paths of some content, such as `Game`
  or `Engine`.
- **Pak**: one file with cooked content of one mount. It never changes once it
  is published.
- **Layer**: cooked content with a priority. Where two layers hold the same
  asset, the higher one wins.
- **Full pak**: a pak that holds all the assets of its sources.
- **Patch**: a pak that holds the difference between its sources and its bases.
- **Base**: a pak that a patch was compared with. The patch works only directly
  above exactly its bases.
- **Dependency**: another mount whose content a pak references without holding
  it. A **requirement** is one asset or texture that it needs from there.
- **Descriptor**: the small record of one asset. **Payload**: the large bytes of
  an image, a mesh, a script or a physics shape. The row of a **resource table**
  says where a payload lies.
- **Catalog**: the part of a pak that says what the pak holds, deletes and
  needs.
- **Source key**: the identity of a pak. **Content version**: a number that the
  studio gives to its content.
- **Plan**: every byte range of the pak that will be written, and where its
  bytes come from.
- **Sealing**: putting a script that is still an outside file into the content.
- **Release**: the files that belong together: a pak, the copy of its catalog,
  and its manifest.

## The parts

| Part                                                    | It decides                                                              | Where                          |
| ------------------------------------------------------- | ----------------------------------------------------------------------- | ------------------------------ |
| [Building a pak](building-a-pak.md)                     | What goes into the file, at which place, and how it is written          | [`Cooker/Pak`][pak]            |
| [Patches and dependencies](patches-and-dependencies.md) | What a pak may leave to the layers below it, and what it says of them   | [`Cooker/Pak`][pak]            |
| [Releasing](releasing.md)                               | When the files of a release become visible, and what is told of the run | [`Cooker/Tools/PakTool`][tool] |

The first two are a library in the Cooker. The third one is a program around it.
Whoever builds a pak uses the same library, so equal requests give equal paks.
The program never classifies, plans or writes anything of a pak itself.

The runtime does not know the Cooker. What both need, the format and the
catalog, is in [Data](../../../src/Oxygen/Data).

[pak]: ../../../src/Oxygen/Cooker/Pak
[tool]: ../../../src/Oxygen/Cooker/Tools/PakTool

## One release and one patch

1. The studio packs its cooked folder as version 1, and names `engine.pak` as a
   dependency.
2. The program finds the script of the crane outside the folder. It reads it
   from the source mount and puts it into a copy of the few files that change.
   The cooked folder itself is not touched.
3. The planner reads the sources. The meshes of the second year belong to no
   asset, so it leaves them out and says how many there were.
4. The box and the grey material are in `engine.pak`. The plan records them as
   requirements.
5. The plan is checked, then written next to the place of the release. When the
   pak, the catalog and the manifest are complete, they appear together.
6. A week later the sail is corrected and the ship is cooked again. The studio
   builds a patch: the whole folder is the source, and the released pak is the
   base.
7. The planner compares. The material of the sail has another image, so it is in
   the patch, with that image. Everything else is the same and stays below.
8. The game mounts the engine, the release and the patch, in this order. It
   finds the new sail first.

## Decisions

| #   | Decision                                                    | Why                                                                                                              | Rejected                                                                                              |
| --- | ----------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------- |
| D1  | Full paks and patches use one planner and one writer        | A second way to build would be a second set of errors, and the two would disagree in the end                     | A patch tool that edits or subtracts finished paks                                                    |
| D2  | A patch replaces whole assets                               | The runtime opens a patch like any other pak. Nothing is put together at load time                               | Differences inside a payload. The download is smaller, but every read would have to rebuild the bytes |
| D3  | The sources of a patch are all the content, not the changes | Only so can the planner see what was deleted, and check every reference of the content that the player will have | A list of changed files. What is missing in it would be found by a player                             |
| D4  | A published pak is never changed                            | Players, patches and other paks rely on its exact bytes                                                          | Changing a pak in place                                                                               |
| D5  | The rules are in a library, the program only arranges       | Another host packs with the same result                                                                          | Rules in the program                                                                                  |
