# Buffer

- **Purpose:** What a cooked buffer is, how it is named, and what the game may
  rely on when it reads one.
- **Status:** Built.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A buffer is a run of bytes that the graphics card reads as a list: the vertices
of a mesh, the constants of a shader, the arguments of a draw. It holds the
bytes as they were given, and says how long one element of the list is. It is a
row in a table, like a [texture](texture.md), and never an asset.

A buffer is a subject of its own. Geometry is one that uses it.

How bytes become a buffer is [cooking buffers](../cooking/buffers.md). How a
buffer is loaded is [the asset loader](asset-loader.md).

## Why

The stone quay of the harbour is a list of 40,000 points and a list of 200,000
numbers that connect them. The graphics card takes both lists as they are. So
the game should only have to find them, know that they are complete, and copy
them.

What a point holds is known to whoever draws the quay. The buffer does not have
to know it. But it must say how long one point is: with a wrong length, the card
reads the middle of one point as the beginning of the next, and the quay becomes
a tangle of triangles across the screen.

## What happens

| #   | Situation                                                  | What happens                                                                       |
| --- | ---------------------------------------------------------- | ---------------------------------------------------------------------------------- |
| S1  | The quay comes into view                                   | Its two buffers are loaded with it, and once only                                  |
| S2  | Two meshes have the same indices                           | They are stored once, and both meshes name the same row                            |
| S3  | A buffer is damaged, or has another size than its row says | It is refused, and so is what needs it: a mesh cannot be drawn without its indices |
| S4  | A tool asks which part of a buffer holds the steps         | It reads the views in the descriptor of the buffer                                 |
| S5  | An asset of another source would need this buffer          | It cannot name it. It names the geometry instead                                   |

## The idea

**A buffer knows how long its elements are, and nothing about what they mean.**

- So every kind of list uses the same row, the same loader and the same checks.
- The meaning is with the one who names the buffer. A geometry says: this row
  holds my vertices.
- A new use of buffers needs no new kind of buffer.

```mermaid
flowchart LR
  file(["Descriptor<br/>.obuf"]) -->|names| row["Row in the<br/>table"]
  geometry(["Geometry"]) -->|names| row
  row -->|says where| bytes[("Bytes")]
```

## Terms

- **Row**: the entry of a buffer in the table of its source.
- **Element**: one entry of the list, such as a vertex. All elements of a buffer
  have one length.
- **View**: a named range of whole elements in a buffer. `__all__` is the view
  of everything, and each buffer has it.
- **Descriptor**: the file with the ending `.obuf` that gives a buffer a name
  and holds its views.

## Design

### Parts

| Part                                                       | It decides                                     | It refuses to                           |
| ---------------------------------------------------------- | ---------------------------------------------- | --------------------------------------- |
| [Row](../../src/Oxygen/Data/PakFormat_core.h)              | Which bytes stand where                        | Say what they mean                      |
| [`BufferResource`](../../src/Oxygen/Data/BufferResource.h) | Whether the row makes sense and fits the bytes | Look at a value inside                  |
| [`.obuf`](../../src/Oxygen/Data/ResourceDescriptor.h)      | Which row a path means, and the names of parts | Hold the bytes. The game never reads it |
| [Mesh rules](../../src/Oxygen/Data/MeshBufferRules.h)      | Whether a buffer can serve a mesh              | Change it                               |

What they promise:

- **`BufferResource`** exists only when its row is right and its bytes are
  complete. It owns them, and never touches the graphics card. Otherwise it
  throws a `CookedFormatError` that says what is wrong, and nothing is left
  behind.
- **The rule for a row** is one function, `CheckBufferRow`. The cook uses it
  too, so it never writes a row that the game refuses.

### The length of an element

There are three kinds of buffer. The row says which, by its format and its
stride:

| Kind       | Format   | Stride      | An element is           |
| ---------- | -------- | ----------- | ----------------------- |
| Raw        | None     | 1           | One byte                |
| Structured | None     | More than 1 | That many bytes         |
| Formatted  | A format | 0           | One value of the format |

A row never has a format and a stride, because they could contradict each other.
The bytes are always whole elements. A format that is compressed in blocks is
refused: a block is not an element.

### Names and views

Two buffers are the same when every field of their rows is, except the place in
the data file. The row holds the SHA-256 of the bytes, so this needs no reading.
The same bytes with another stride or another use are another buffer.

A view names a part: the steps of the quay, or the wall. It begins and ends at
an element. Views are for tools, and for authors. They are in the descriptor and
not in the row, so the game does not carry them, and two buffers with one row
can have different views (S2, S4).

An asset names a buffer by its row, so both are in one source (S5). It was
cooked with the buffer, checked its values, and would be wrong with any other
one. [References](asset-references.md#own-texture-or-one-of-another-source) says
why this differs from textures.

Row 0 is never content. It means that there is no buffer.

### What a buffer is for

The row says what the buffer was made for: vertices, indices, constants, storage
or indirect arguments. It also says whether the processor may reach it, and how
often it changes. Who names a buffer can hold it to that. A geometry takes its
vertices only from a buffer for vertices, and its indices only from one for
indices.

### Walk through: the quay loads

1. The geometry names the rows of its vertices and its indices. The loader reads
   both rows and their bytes.
2. Each becomes a `BufferResource`, which checks the row and the size.
3. The mesh rules check that the indices have 16 or 32 bits, and that each one
   leads to a vertex.
4. The renderer copies the bytes to the card and draws (S1).

**When it fails (S3).** The table says 800,000 bytes for the indices, and the
file ends before that. Step 2 refuses the buffer. The geometry is not loaded and
the log says why. A texture has a stand-in; a mesh without its indices is
nothing that could be shown.

## Decisions

| #   | Decision                                    | Why                                                                      | Rejected                                                                                                                     |
| --- | ------------------------------------------- | ------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------- |
| D1  | A buffer is a resource, not an asset        | It means nothing alone, and equal ones are stored once                   | An asset for each: hundreds of keys for one harbour, which nobody would ever use by themselves                               |
| D2  | The bytes are kept as they are              | They are ready for the card, and whoever made them knows why             | A form of our own that is unpacked at load                                                                                   |
| D3  | A format or a stride, never both            | One of them would be the truth, and nobody could say which               | Store both and compare                                                                                                       |
| D4  | Views are in the descriptor, not in the row | The game does not need them                                              | A table of views for each buffer in each pak                                                                                 |
| D5  | A buffer is bound to its source             | What needs a buffer cannot do without it, so sharing would be a hard tie | A key, as textures have. A library that replaced its vertices would break geometries whose bounds were made for the old ones |

## Limits

- **A buffer has less than 4 GiB**, because its size has 32 bits.
- **It is loaded whole**, and held in memory until the renderer has it.

## Reference

The [row](../../src/Oxygen/Data/PakFormat_core.h) has 53 bytes:

| Field            | Bytes | Meaning                                                  |
| ---------------- | ----- | -------------------------------------------------------- |
| `data_offset`    | 8     | Where the bytes begin in their file                      |
| `size_bytes`     | 4     | How many there are                                       |
| `usage_flags`    | 4     | The use, see below                                       |
| `element_stride` | 4     | Length of an element, or 0 if there is a format          |
| `element_format` | 1     | A [`Format`](../../src/Oxygen/Core/Types/Format.h), or 0 |
| `content_hash`   | 32    | SHA-256 of the bytes                                     |

| Flag                              | Value                     |
| --------------------------------- | ------------------------- |
| Vertices, indices                 | `0x001`, `0x002`          |
| Constants, storage, indirect      | `0x004`, `0x008`, `0x010` |
| The processor may write, may read | `0x020`, `0x040`          |
| Dynamic, static, immutable        | `0x080`, `0x100`, `0x200` |

At most one of the last three may be set. A flag that is not in this table is
refused.

An `.obuf` file has `OBUF`, the number of the row, a version, a copy of the row,
and the views with their names. Where rows and bytes lie in a source is said by
[loose cooked content](loose-cooked-content.md) and the
[pak format](pak-format.md).
