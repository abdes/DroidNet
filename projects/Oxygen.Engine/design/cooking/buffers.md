# Cooking buffers

- **Purpose:** How bytes that a program has written become buffers.
- **Status:** Partly built. Some faults are
  [reported without saying where](#what-is-not-so-yet), and formats are written
  as numbers.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

Not all data for the graphics card comes out of a model. A program computes a
terrain, a table for a shader, or the arguments of a draw. It writes plain
bytes, and a small text beside them says what they are. The cook checks what the
text says, stores the bytes without changing one of them, and gives each buffer
a name. Whoever needs the buffer uses that name, such as a
[geometry](geometry-cooking.md).

What a buffer is, is explained in [buffer](../content/buffer.md). How a cook
runs and publishes in general is [importing](importing/README.md). This page has
only what is special when buffers are cooked.

## Why

The quay of the harbour was not modelled. A program of the studio computed it
from a map, and wrote two files: `quay_vb.bin` with the vertices and
`quay_ib.bin` with the indices. They are already in the form that the graphics
card reads.

To go through a model format, the program would have to write a glTF file, and
the cook would take it apart again. That is work for nothing, and it may move
the vertices. All that is missing is what bytes cannot say about themselves: how
long one vertex is, which file holds the indices, and by what name the geometry
finds them.

The quay is only one example. In the same way come

- vertices in a layout that no model format has;
- indices, constants or dispatch arguments that were computed before;
- data that a tool made for a compute shader.

So buffers are cooked by themselves, and not as a part of geometry.

## What happens

| #   | Situation                                                | What the author sees                                                                       |
| --- | -------------------------------------------------------- | ------------------------------------------------------------------------------------------ |
| S1  | The quay is cooked for the first time                    | Describes both files in one text. After the cook, the geometry finds them by name          |
| S2  | The program has computed a new quay                      | Cooks again, and the geometry with it. Until the geometry is cooked, the old quay is shown |
| S3  | A file was cut short                                     | The cook refuses, because its size is not a whole number of vertices                       |
| S4  | One of the two files is missing                          | The cook refuses. The other one is not published either                                    |
| S5  | Three things are wrong in the text                       | All three are reported at once                                                             |
| S6  | Two buffers have the same bytes and the same description | They are stored once. Both names work                                                      |
| S7  | The buffer belongs to one geometry only                  | Describes it in the file of the geometry. One job cooks both                               |
| S8  | A geometry of another cooked folder names the buffer     | Is refused. It has to name the geometry there, or cook the bytes into its own folder       |
| S9  | Nothing uses the buffer when the game is packed          | It is left out, with a [warning](packaging/building-a-pak.md)                              |

## The idea

**The author describes, the cook checks, and the bytes stay as they are.**

- The cook adds nothing and repairs nothing. It does not know whether a number
  is a height or a colour.
- What it can know, it checks: that the description holds together, and that the
  bytes fit it.

```mermaid
flowchart LR
  text(["Description"]) --> check["Check the<br/>text"]
  check --> read["Read the<br/>bytes"]
  bytes(["Bytes"]) --> read
  read --> fit["Do they fit?"]
  fit --> hash["Hash"]
  hash --> store[("Row, bytes,<br/>name")]
```

## Terms

_Element_, _stride_, _view_ and _row_ are explained in
[buffer](../content/buffer.md#terms). This page adds:

- **Container**: the text that describes one or more buffers, `*.buffers.json`.
  It is only a list. Nothing of it is in the cooked content.
- **Description**: the part of a container, or of the file of a geometry, that
  is about one buffer.

## Design

### Parts

| Part                                                                                     | It decides                                         | It refuses to                   |
| ---------------------------------------------------------------------------------------- | -------------------------------------------------- | ------------------------------- |
| [Reader](../../src/Oxygen/Cooker/Import/Internal/BufferSource.h)                         | Whether a description is valid by itself           | Open the file with the bytes    |
| [Container job](../../src/Oxygen/Cooker/Import/Internal/Jobs/BufferContainerImportJob.h) | That all buffers of one container succeed, or none | Cook a buffer itself            |
| [Submitter](../../src/Oxygen/Cooker/Import/Internal/Jobs/BufferImportSubmitter.h)        | Whether the bytes fit their description            | Know who asked for the buffers  |
| [Views](../../src/Oxygen/Cooker/Import/Internal/Utils/BufferViews.h)                     | Which bytes a named part covers                    | Round a range that is not whole |
| [Pipeline](../../src/Oxygen/Cooker/Import/Internal/Pipelines/BufferPipeline.h)           | When a buffer is hashed                            | Change a byte, or write a file  |
| [Emitter](../../src/Oxygen/Cooker/Import/Internal/Emitters/BufferEmitter.h)              | The row, and whether the buffer is there already   | Hash                            |

What they promise:

- **The reader** opens no file of bytes. A tool can ask it about a text that was
  never saved, and gets the answer that the cook would give.
- **The submitter** hands back the buffers that were stored, each with its row
  and its views. What did not fit is reported and left out, so its caller must
  look for errors before it publishes. Both callers do.
- **The pipeline** hashes on the thread pool. It gives back the same bytes.
- **The emitter** stores a buffer once for each different description of the
  same bytes.

### Who uses this

| Bytes come from               | Described in                | Goes through the submitter                         |
| ----------------------------- | --------------------------- | -------------------------------------------------- |
| A file, for any use           | A container                 | Yes                                                |
| A file, for one geometry (S7) | `buffers` in the geometry   | Yes                                                |
| A mesh of a model             | Nowhere: the cook builds it | No. The mesh is built, hashed and stored elsewhere |

The first two have the same form and the same rules, because the same reader
reads both. The third meets them at the emitter, so equal buffers are one, no
matter where they come from.

One container describes many buffers, because a program usually writes several
files at once. This makes its job different from most others: it has no
[path](../content/virtual-paths.md) of its own for a result. Each buffer states
its own, relative to the container and in the same mount.

### What the author states

| Field            | Says                              | If it is absent                                 |
| ---------------- | --------------------------------- | ----------------------------------------------- |
| `source`         | The file with the bytes           | Refused                                         |
| `virtual_path`   | The name, ending in `.obuf`       | Refused                                         |
| `usage_flags`    | What the buffer is for            | Nothing. A geometry does not take such a buffer |
| `element_stride` | How many bytes an element has     | 1, unless there is a format                     |
| `element_format` | A format, in place of a stride    | None                                            |
| `views`          | Names for parts                   | Only the whole buffer has a name                |
| `alignment`      | Where the bytes may begin on disk | 16                                              |

A view is given in bytes or in elements, whichever the program knows. It is
stored in both. `__all__` always exists and cannot be stated.

`alignment` is about the data file of the cooked folder and nothing else. The
game copies the bytes to memory, and a pak has
[one alignment](../content/pak-format.md) for everything.

### What is checked, and when

1. **The text by itself.** Its form, the names, no two buffers with one name, no
   two views with one name, the use of a stride or a format but not both.
2. **The text against the bytes.** The file exists and is not empty. The row is
   one that [the game accepts](../content/buffer.md#parts). Each view lies
   inside, and begins and ends at an element.
3. **The buffer against the mesh.** Only the cook of the geometry can do this:
   the length of a vertex, no value that is not a number, each index leading to
   a vertex.

Step 1 reports all its faults at once and then stops, because step 2 would only
repeat them in other words. In step 2, every buffer is looked at, also after one
has failed (S5).

Whatever the step, one fault keeps the whole container from being published
(S4). Half a mesh helps nobody.

### Walk through: the quay

```mermaid
sequenceDiagram
  participant pool as Pipeline
  participant submitter as Submitter
  participant emitter as Emitter
  Note over submitter: The job hands in<br/>two descriptions
  submitter->>pool: Bytes of the vertices
  submitter->>pool: Bytes of the indices
  pool-->>submitter: Vertices, hashed
  submitter->>emitter: Store them
  pool-->>submitter: Indices, hashed
  submitter->>emitter: Store them
  Note over submitter: The job gets two<br/>rows with names
```

1. The job reads `quay.buffers.json` and finds two descriptions.
2. The submitter reads the first file, sees that its size is a multiple of 80,
   and hands the bytes over. Then it does the same with the second.
3. At the same time, it takes back what is hashed and stores it. It must do both
   at once: the pipeline holds a limited number of buffers, and with a hundred
   files, handing in first and collecting later would wait for ever.
4. Both names are published together. The geometry `quay.ogeo` names
   `quay_vb.obuf` and `quay_ib.obuf`, and gets their rows (S1).

**When it fails (S3).** The program was stopped while it wrote the vertices.
80,000 whole vertices and 13 bytes are there. Step 2 refuses the file with
`buffer.container.row_invalid`. The indices are still read and checked, and then
the job ends. The cooked folder has the old quay, and the geometry still fits
it.

### The quay changes

A geometry names a row, not a file. When the new vertices are cooked, they get a
new row, and the old one stays where it is. So the geometry goes on with the old
quay until it is cooked itself (S2). It is never drawn with new vertices and old
indices. A manifest that states that the geometry depends on the container cooks
both. The old rows are left out when the game is packed.

### What is not so yet

The code departs from this design in these places:

- **A fault does not say which buffer or which view it is in.** "Buffer of 241
  bytes holds part of a 16-byte element" is all that the command shows, also for
  a container with twenty buffers. The report has the place of the buffer, but
  for a view only the place of the list
  ([#204](https://github.com/abdes/DroidNet/issues/204)).
- **Uses and formats are numbers.** `"element_format": 10` is a number from a
  list in the engine's code. Nobody can read it, and it would mean something
  else after a change of that list. They should be names, as for textures
  ([#205](https://github.com/abdes/DroidNet/issues/205)).
- **Two names that differ only in case** are found when the folder is published
  and not in step 1. By then, the other jobs that were running
  [fail with this one](importing/publishing-results.md#when-one-job-of-a-cohort-ends-badly)
  ([#206](https://github.com/abdes/DroidNet/issues/206)).

## Decisions

| #   | Decision                                       | Why                                                                             | Rejected                                                                                         |
| --- | ---------------------------------------------- | ------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------ |
| D1  | The bytes are never changed                    | Their author made them for the card. A silent change could not be found         | Optimise them like the meshes of a model. The cook does not know what they hold                  |
| D2  | One container for many buffers                 | A program writes several files at once, and they belong together                | A file and a job for each buffer. Half of a mesh could be published                              |
| D3  | The description is a text beside the bytes     | The bytes stay as the program wrote them, and any program can write such a text | A header inside the file. Each program would have to know a format of ours                       |
| D4  | One submitter for containers and geometries    | The same description means the same in both places                              | A second path in the geometry. They would soon differ                                            |
| D5  | No command for a single buffer                 | A buffer cannot be described with a few options, and seldom comes alone         | A `buffer` command with an option for each field                                                 |
| D6  | A geometry uses buffers of its own folder only | It names a row, and rows belong to a folder (S8)                                | Copy the bytes over. The same vertices would be in two places, and each would grow old by itself |
| D7  | Buffers are cooked apart from geometry         | They hold any data for the card, and vertices are one case                      | Describe buffers only inside a geometry. Every other use would need a way of its own             |

## Limits

- **A file may have up to 2 GiB**, the usual limit for one source. It can be set
  higher, but never above 4 GiB.
- **Several buffers are in memory at once:** all that are waiting, being hashed
  or being written. Their number is set with the
  [concurrency](importing/import-jobs.md) of the import.

## Reference

The
[schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.buffer-container.schema.json)
has the fields and their ranges. The container of the quay:

```json
{
  "buffers": [
    {
      "source": "quay_vb.bin",
      "virtual_path": "quay_vb.obuf",
      "usage_flags": 1,
      "element_stride": 80,
      "views": [{ "name": "steps", "element_offset": 0, "element_count": 512 }]
    },
    {
      "source": "quay_ib.bin",
      "virtual_path": "quay_ib.obuf",
      "usage_flags": 2,
      "element_stride": 4
    }
  ]
}
```

Its job in a manifest has the kind `buffer-container`, and no `virtual_path`.
The values of `usage_flags` are in [buffer](../content/buffer.md#reference).
