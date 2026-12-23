# Reading sources

- **Purpose:** How an import knows that what it made belongs to the files as
  they are, and how a tool learns what an import would read.
- **Status:** Built.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

This is the part of [importing content](README.md) that reads files. An import
remembers each thing that it learns from the disk: which bytes it read, which
file it asked for and did not find. Before it publishes, it asks all the same
questions again. If one answer has changed, it publishes nothing. The same
memory tells a build tool which files an import depends on, and lets a host hand
in copies that nobody can change any more.

## Why

The import of the ship takes half a minute. It reads `Ship.glb` first and
`Sail.png` near the end. In between, the artist saves both. The import now has
the old hull and the new sail. Each file was read correctly, and the ship that
they make together never existed.

A missing file is a fact of the same kind. The import finds no `Sail.png`, and
gives the sail the error texture. One second later the artist copies the file
into place. The ship is published without a sail, although its image is there.
Nothing would tell anybody to import again.

A build tool has the opposite question. Before it starts anything, it wants to
know which files the ship is made of, so that it can tell tomorrow whether the
ship must be cooked again. It cannot find out by itself. Only the import knows
what the name in the ship's file means.

## What happens

The numbers `S` are those of the [introduction](README.md#what-happens).

| #   | Situation                                                 | What the person sees                                                             |
| --- | --------------------------------------------------------- | -------------------------------------------------------------------------------- |
| S7  | A file changes after it was read                          | The import fails with `import.source_changed` and names the file.                |
| R1  | A file that was missing appears                           | The same.                                                                        |
| R2  | A file is deleted after it was read                       | The same.                                                                        |
| R3  | A file is saved again with the same content               | Nothing. The bytes are what counts.                                              |
| S3  | An image of a model is missing                            | A warning, and the error texture in its place.                                   |
| R4  | A file is there but may not be read                       | An error, never "missing".                                                       |
| R5  | A file is larger than the import reads                    | `import.source_too_large`, before any memory is taken for it.                    |
| R6  | A model names a file on a server that it is not on itself | The file is not read, and the report says so.                                    |
| R7  | A tool asks what a batch depends on                       | A report for each job: outputs, references, files. Nothing is cooked or written. |
| R8  | A host hands in copies of the sources                     | The copies are read. The result and the messages name the originals.             |
| R9  | A file is needed that is not among the copies             | It counts as missing, also when the original exists.                             |

## The idea

**An import does not trust the disk to stand still. It writes down each answer,
and asks again before it publishes.**

```mermaid
sequenceDiagram
  participant W as Work of the job
  participant M as Memory of the job
  participant D as Disk
  W->>M: read Ship.glb
  M->>D: read
  D-->>M: bytes
  Note over M: remember the digest
  M-->>W: bytes
  W->>M: is there a Sail.png?
  M->>D: ask
  D-->>M: no
  Note over M: remember "no"
  M-->>W: no
  Note over W: all results are written
  M->>D: ask everything again
  D-->>M: the same answers
  Note over M: may be published
```

## Terms

- **Observation**: one answer of the disk: these bytes, this size and date, this
  file exists, this file does not exist.
- **Source snapshot**: all observations of one job. It copies nothing.
- **Verify**: ask for every observation again and compare.
- **Captured source**: a private copy that a host made of a source before it
  started the import.
- **Source analysis**: finding out what a job would read and make, without
  cooking.

## Design

### One way to the disk

A job reads sources through its
[snapshot](../../../src/Oxygen/Cooker/Import/Internal/ImportSourceSnapshot.h)
and in no other way. It looks like the
[reader](../../../src/Oxygen/Cooker/Import/IAsyncFileReader.h) of the service,
so the code that reads does not know that it is watched, and cannot forget to
say what it read.

The program that parses glTF opens the buffer files of a model by itself. It is
given an opening that goes through the snapshot too.

What it promises:

- Whoever reads gets the bytes, and the snapshot has their SHA-256. The digest
  is computed on the thread pool.
- Two answers that contradict each other, such as different bytes for the same
  place of a file, spoil the snapshot. The job can then no longer publish.
- A file that is not there is an answer. A file that may not be read, or a disk
  that fails, is an error and stays one.
- A read that would return more than the limit is refused before it takes
  memory. It is never cut.

Cooked content that a job looks up, such as a material in another mount, does
not go through the snapshot. It has its own protection: a reader of a cooked
root
[holds the state that it opened](../cooked-sources/root-publication.md#readers).

### Checking again

When all results are written, the snapshot takes no more reads. Then it checks:

| What was observed        | What is compared                         |
| ------------------------ | ---------------------------------------- |
| Bytes, whole or in part  | The digest of the same bytes, read again |
| Size and date were asked | Size, date and kind of the file          |
| Only whether it exists   | Whether it exists                        |

Only what the import used is compared. A job that read the first part of a large
file does not fail because the end has changed.

The date of a file is compared only if the import asked for it. So saving a file
without changing it does no harm.

The check is the last thing that a job does alone. After it, the job may still
wait for others of its [cohort](publishing-results.md#the-cohort) before the
index is written. A change in this time is not found. The result is still
correct: it belongs to the sources as they were at the check.

### Which files a model may read

The file of a model can name any path, and it can come from anywhere. So a name
is not followed blindly:

- A path on a server is refused by its text alone, unless the model lies on the
  same server. Merely asking whether such a file exists makes the machine
  introduce itself to that server.
- When the import has a [mount table](../../content/source-mounts.md), the file
  must lie in a mount of sources.
- Without one, local paths are allowed: the person imported a file of their own
  machine.

### Captured sources

A host that wants to be independent of the artist's saving makes copies first,
and hands in a list. For each source it says: the path of the original, and
either the copy with its size and digest, or that the original does not exist.

Then these rules hold:

- Reads go to the copies. Names, identities and messages use the originals, so
  the result does not depend on where the copies lie.
- The import never looks at an original, also not for the check at the end.
- A file that is not in the list counts as missing. The host decided what
  belongs to the import, and a file that slips in unseen would break that.
- A copy that does not match its size or digest, or cannot be read, fails the
  import. This is a fault of the host, not a missing file.

### Asking without cooking

A [source analysis](../../../src/Oxygen/Cooker/Import/ImportSourceAnalysis.h)
prepares every job of a manifest just as an import does, and stops before
cooking. It knows every kind of job. For each one it reports:

| It reports  | For the ship                                                                           |
| ----------- | -------------------------------------------------------------------------------------- |
| Outputs     | What the job is asked to make, by identity                                             |
| References  | What it needs from other jobs: the text as written, where it stands, and what it means |
| Files       | Which files it reads, and whether it can do without them                               |
| Facts       | What it observed, once verified                                                        |
| The model   | Its scenes, units, axes, materials and textures                                        |
| Diagnostics | What the import would say about the source itself                                      |

A job whose source is damaged is reported as incomplete, and the others are
still analysed. Files that were touched are listed even then, so that a tool
does not write its report over one of them.

Analysis and import use the same code to understand a source. If a tool had its
own idea of what a ship refers to, the two would disagree one day, and the build
would skip a ship that had changed.

The report does not say how large the results will be, or that cooking will
succeed. Only cooking knows that.

The usual use is a circle that closes: analyse, copy what was reported, compare
the copies with the reported digests, import from the copies.

## Decisions

| #   | Decision                                               | Why                                                                                                  | Rejected                                                                  |
| --- | ------------------------------------------------------ | ---------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------- |
| D1  | Compare digests of the bytes, not dates                | Dates change without a change of content, and stay the same when an older file is copied into place. | Compare size and date. It is faster, and wrong in both directions.        |
| D2  | Remember what was missing                              | A file that appears changes the result as much as one that changes.                                  | Remember only what was read.                                              |
| D3  | Fail when something changed, instead of starting again | The artist may still be saving. The host knows when it is quiet again.                               | Try again until it works. An import could then run for ever.              |
| D4  | Copies are possible, never required                    | Most imports meet no change, and a copy costs time and space for gigabytes of images.                | Copy always, or lock the files. A lock would stop the artist from saving. |
| D5  | Analysis runs the code of the import                   | There is one truth about what a source needs.                                                        | A second, lighter reader for each format in the build tool.               |

## Limits

- At most 2,147,483,647 bytes in one read, or less when the host says so. The
  documents that describe a single asset are always read up to that number.
- Each source is read twice.
- Size, date and existence are asked on the import thread. On a slow network
  drive this can hold up other jobs for a moment.
