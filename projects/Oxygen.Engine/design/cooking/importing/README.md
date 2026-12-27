# Importing content

- **Purpose:** How a source file becomes cooked content that a game can load,
  and what everyone who starts an import can rely on.
- **Status:** Built. Two small faults are open:
  [#186](https://github.com/abdes/DroidNet/issues/186) and
  [#187](https://github.com/abdes/DroidNet/issues/187).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [The parts](#the-parts) ·
[One import, from start to end](#one-import-from-start-to-end) ·
[Decisions](#decisions) · [Limits](#limits)

An artist saves a file in the format of their own program. The game cannot use
it: it needs content that is checked, converted and ready to load. An import
does that work once, before the game runs. It reads the sources, cooks them in
memory, writes the results beside the published content, and makes them visible
in one last step. Until that step nobody sees anything of it, so an import that
fails, is cancelled or dies leaves the published content as it was.

## Why

An artist has made a ship. The file `Ship.glb` holds the hull, the masts, a
lantern and their materials. The canvas of the sail is an image of its own,
`Sail.png`, beside it. A designer has placed the ship in a harbour and is
looking at it in a running preview.

The artist changes the hull, saves and imports again. That takes work: images
are compressed, meshes are optimised, and thousands of small decisions are
checked. Meanwhile the preview keeps drawing the ship. The artist sees that the
mast is wrong and cancels. A minute later the image of the sail is saved while
the next import is reading it.

Each of these moments can leave half a ship behind: a new hull with old masts, a
table that names bytes which were never written, or a sail that is half the old
image and half the new one. Nobody would see it at the import. It would show up
days later as a wrong picture, or as a crash in a game that was fine yesterday.

In scope: everything between the request to import and the published result.

Out of scope, and who owns it:

| Subject                                            | Owner                                                                                            |
| -------------------------------------------------- | ------------------------------------------------------------------------------------------------ |
| What makes a good texture, mesh, material or scene | The [cooking designs](..)                                                                        |
| How a published folder changes under its readers   | [Loose root publication](../cooked-sources/root-publication.md)                                  |
| Where sources live and how a file is named         | [Source mounts](../../content/source-mounts.md), [virtual paths](../../content/virtual-paths.md) |
| How a reference in a source file becomes a key     | [Reference resolution](../../content/portable-references/reference-resolution.md)                |
| Reading and writing files without blocking         | [Serio](../../../src/Oxygen/Serio/README.md)                                                     |
| The commands and manifests of the import tool      | [ImportTool](../../../src/Oxygen/Cooker/Tools/ImportTool/README.md)                              |
| Packing cooked folders into a pak                  | [Packaging content](../packaging/README.md)                                                      |

## What happens

| #   | Situation                                               | What the person does and sees                                                           |
| --- | ------------------------------------------------------- | --------------------------------------------------------------------------------------- |
| S1  | The artist imports the ship                             | Sees progress, then a report: what was made, and what was odd about the file.           |
| S2  | The ship is imported again after a change               | The preview shows the old ship until the new one is complete.                           |
| S3  | `Sail.png` is missing                                   | The ship is imported with the error texture on the sail, and a warning names the file.  |
| S4  | The file is not a ship at all, or is damaged            | The report says what is wrong. The published ship is untouched.                         |
| S5  | The artist cancels                                      | The report says cancelled, with what was found so far. The published ship is untouched. |
| S6  | The artist cancels in the last instant                  | The import may still succeed. The report says which of the two happened, never both.    |
| S7  | A source is saved while it is being imported            | The import fails and says which file changed. Running it again takes the new file.      |
| S8  | A build agent imports two hundred files into one folder | They run side by side. What failed is listed, and the others are published.             |
| S9  | One of these files needs another one of them            | It waits until that one is published, and is skipped when that one failed.              |
| S10 | Two programs import into the same folder                | The second one is refused at once, with the name of the folder.                         |
| S11 | The machine loses power in the middle of an import      | The folder still holds what was published before. The next import cleans up.            |
| S12 | More is asked for than fits                             | The request is refused at once, and can be made again when something has finished.      |
| S13 | A program is closed while imports run                   | Each of them ends with a report before the program goes.                                |
| S14 | The file was moved, or a mast got another name          | The ship stays the same ship. See [model imports](model-imports.md).                    |

## The idea

**Everything is prepared out of sight, and one last step makes it visible.**

- An import only ever adds: new files, and new rows at the end of the tables. It
  changes nothing that is already published.
- What can fail, comes before the last step. After it, nothing can turn the
  import into a failure.
- What was read is checked again before the last step, so the result belongs to
  one state of the sources.

```mermaid
flowchart LR
  source[("Source<br/>files")] -->|read, and<br/>remembered| cook["Cook<br/>in memory"]
  cook -->|new files,<br/>new rows| hidden[("Written,<br/>not listed")]
  hidden --> check{"Sources<br/>unchanged?"}
  check -->|yes| index[("Index:<br/>published")]
  check -->|no| fail["Failed,<br/>nothing changed"]
```

## Terms

- **Source**: a file that a person or another program made. An import reads it
  and never writes it.
- **Import request**: what to import, with which settings, and under which
  identity the result is known.
- **Job**: one request at work. It ends exactly once: succeeded, failed or
  cancelled.
- **Cook**: turn a source into the form that the game loads.
- **Cooked root**: the folder that receives the cooked content of one mount.
- **Index**: the file that lists what a cooked root holds. What it does not
  list, does not exist for a reader.
- **Commit**: writing the index. This is the last step.
- **Cohort**: the jobs that work on one cooked root at the same time. They share
  one commit.
- **Descriptor**: the small file of one asset. **Payload**: the large bytes of
  an image or a mesh. Payloads lie one after the other in a data file, and a row
  of a **resource table** says where each one is.
- **Pipeline**: the workers that cook one kind of content.
- **Diagnostic**: something the import noticed, with a stable code: a note, a
  warning or an error.

## The parts

| Part                                        | It decides                                                               |
| ------------------------------------------- | ------------------------------------------------------------------------ |
| [Import jobs](import-jobs.md)               | When a job runs, on which thread, and how it ends                        |
| [Reading sources](reading-sources.md)       | What counts as read, and whether it is still true                        |
| [Cooking a model](cooking-a-model.md)       | In which order the parts of a model are cooked, and what a failure costs |
| [Publishing results](publishing-results.md) | When the work of a job becomes visible, and with whose work together     |
| [Model imports](model-imports.md)           | Which model a file is, and which of its imports counts                   |

All of it lives in the Cooker module, in
[`Import`](../../../src/Oxygen/Cooker/Import). The Cooker is a library. The
import tool, the demo shell and other hosts use the same one, so they get the
same result from the same source and settings.

## One import, from start to end

The artist imports the changed ship.

1. The host makes a request: the file, the settings and the identity
   `/Content/Models/Ship.glb`. It hands it to the import service and gets a
   number back.
2. The job starts when there is a free place. It reads `Ship.glb` and remembers
   the digest of what it read.
3. The file is parsed. The job now knows the images, materials, meshes and nodes
   of the ship, and plans them.
4. Pipelines cook them side by side. `Sail.png` is read when its turn comes.
5. Each result is written as soon as it is there: payloads behind the committed
   end of the data files, descriptors under new names.
6. When all is written, the job reads its sources again and compares.
7. The job adds its results to the index in memory. When the last job of the
   cohort has done so, the index is written.
8. The host gets the report. The preview loads the new ship when it chooses to.

```mermaid
sequenceDiagram
  participant H as Host
  participant J as Job
  participant R as Cooked root
  H->>J: request
  Note over J: read and plan
  Note over J: cook in memory
  J->>R: payloads and descriptors
  Note over J: check the sources again
  J->>R: index
  J-->>H: report
```

If `Sail.png` was saved again in the meantime, step 6 finds it. The job ends
with `import.source_changed`. The payloads and descriptors of step 5 are there,
but no index lists them, and they are cleaned away. The preview has not noticed
anything.

## Decisions

| #   | Decision                                                | Why                                                                                                              | Rejected                                                                                                                                                                |
| --- | ------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | One last step publishes everything                      | A reader needs one rule: what the index lists is complete.                                                       | Write each result in its final place when it is ready. Every failure would then need its own repair.                                                                    |
| D2  | Sources are checked again before the last step          | An artist saves while an import runs. Without the check, the result can be a mix of two files.                   | Copy all sources first. It costs the time and the space of a copy at each import. A host that wants it can still [hand in copies](reading-sources.md#captured-sources). |
| D3  | A missing file does not stop a model                    | The artist wants to see the ship. A sail in the colour of the error texture says what is missing.                | Refuse the model. One forgotten image would hide hundreds of good parts.                                                                                                |
| D4  | A job cooks what it was asked for, and nothing else     | A scene that also cooks its missing geometry does work that nobody asked for, once for each scene that uses it.  | Cook what is missing on the way. The order between jobs is stated by [who runs them](import-jobs.md#order-between-jobs).                                                |
| D5  | The same sources give valid results, not the same bytes | Results are written in the order in which they are ready. A fixed order would make fast work wait for slow work. | Identical files at every cook. Nothing in the engine needs it. What a row holds is known by its digest, never by its number.                                            |
| D6  | The Cooker is a library with one entrance               | The tool and the demo shell must not disagree about what a ship is.                                              | Each host with its own import code.                                                                                                                                     |

## Limits

- One source file, or one range that is read from it, has at most 2,147,483,647
  bytes. A host can set less. A larger one fails with `import.source_too_large`
  and is never cut.
- A service has room for 64 jobs that are waiting or running, unless the host
  sets another number.
- As many jobs run at the same time as the machine has hardware threads, and as
  many threads do the heavy work. Both can be set.
- A cooked root has one writing process at a time.
- Each source is read twice: once to cook it, and once to check it.
