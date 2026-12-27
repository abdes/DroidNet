# Building a pak

- **Purpose:** How the planner and the writer turn cooked sources into the bytes
  of one pak.
- **Status:** Partly built. Two things differ from this design. A cook that runs
  between planning and writing can remove files that the plan still needs:
  [#191](https://github.com/abdes/DroidNet/issues/191). And two checks take time
  that grows with the square of the number of assets:
  [#192](https://github.com/abdes/DroidNet/issues/192).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Design](#design) · [When the format grows](#when-the-format-grows) ·
[Decisions](#decisions) · [Limits](#limits)

This is the part of [packaging](README.md) that knows what a pak is made of. It
gets sources in order of priority and gives back a pak, or the reasons why there
is none. First it plans the whole file, down to the position of every byte, and
checks that plan. Only then it writes, from the first byte to the last, without
deciding anything.

What a patch leaves out is the subject of
[patches and dependencies](patches-and-dependencies.md). The layout of the file
is in [pak format](../../content/pak-format.md).

## Why

The harbour comes from two folders: the game, and a folder with corrections that
the lighting artist made at the end. Both have a material for the water. The
corrected one must win, and the image of the old one must not be in the pak.

In its folder, the corrected water uses image 3. In the pak, image 3 is a rope.
Somebody has to change the number. If that is done inside the descriptor, the
packer must understand materials, meshes, scenes and every kind of asset that
will ever be added. One field forgotten, and the water shows a rope.

And if the pak turns out to be wrong after two gigabytes were written, the time
is lost, and a broken file lies there.

## What happens

The numbers `S` are those of the [introduction](README.md#what-happens).

| #   | Situation                                             | What the person sees                                                                                          |
| --- | ----------------------------------------------------- | ------------------------------------------------------------------------------------------------------------- |
| S1  | A folder is packed                                    | One pak. A note per source says how much unused data was left out.                                            |
| B1  | Two sources hold the same asset                       | The later one is in the pak, and only its data.                                                               |
| B2  | Two sources use one key for assets of different types | No pak: `pak.plan.asset_override_type_mismatch`.                                                              |
| B3  | The content lies under two mounts                     | No pak: `pak.plan.root_multiple`, with the names.                                                             |
| B4  | There is nothing to pack                              | No pak: `pak.plan.root_missing`. A pak is named after its content.                                            |
| S8  | A reference leads nowhere                             | No pak: `pak.plan.asset_reference_missing` or `pak.plan.texture_reference_missing`.                           |
| B5  | Assets need each other in a circle                    | No pak: `pak.plan.asset_reference_cycle`.                                                                     |
| B6  | Several things are wrong                              | All of them are reported in one run, not one after the other.                                                 |
| B7  | An unused buffer still has its own file in the folder | The pak is built without it. A warning names that file, because somebody may have expected it.                |
| S11 | The same request is made again                        | The same bytes.                                                                                               |
| S12 | The source is a pak                                   | It is treated like a folder. The result has the same rules and the same checks.                               |
| S13 | A source is cooked again meanwhile                    | The pak holds the content that was read first. Today the build can fail instead, with an error of the writer. |

## The idea

**Decide everything first. Then writing is only copying.**

```mermaid
flowchart TD
  request["Request"] --> collect["Collect the<br/>sources, lowest<br/>first"]
  collect --> resolve["Resolve all<br/>references"]
  resolve --> select["Select assets<br/>and payloads"]
  select --> place["Give everything<br/>a position"]
  place --> check{"Plan<br/>correct?"}
  check -->|no| errors["All errors,<br/>no file"]
  check -->|yes| write["Write,<br/>front to back"]
```

- The plan is complete and does not change any more once it was checked. The
  writer cannot choose anything, so it cannot disagree with the check.
- Descriptors are copied as they are. Only the list of what an asset uses is
  rewritten, and that list looks the same for every type of asset.

## Design

| Part                | It decides                                           | It refuses                                            |
| ------------------- | ---------------------------------------------------- | ----------------------------------------------------- |
| `PakBuilder`        | The order of the steps, and whether the build failed | A request that contradicts itself, before any reading |
| `PakPlanBuilder`    | The content of the pak and the place of every byte   | To understand the fields of a descriptor              |
| `PakValidation`     | Whether a plan can be read by the runtime            | To repair a plan                                      |
| `PakWriter`         | Nothing. It copies what the plan says                | A plan whose positions do not fit                     |
| `PakManifestWriter` | The JSON form of what the plan did                   | To compute it a second time                           |

All of them are in [`Cooker/Pak`](../../../src/Oxygen/Cooker/Pak). A build runs
on the thread of its caller. It reads and writes through the file port of the
[cooked sources](../cooked-sources/README.md#cooker-file-system), so tests build
paks in memory.

`PakBuilder::Build` always returns the diagnostics, the counts and the times,
also when it fails. An error has a stable code, a phase and, where they are
known, the asset, the table, the file and the offset. A caller asks for the
number of errors, never for a text. When warnings must fail the build, one more
error says so at the end.

### Sources are layers

The sources come in the order that the person gave, the lowest first. The later
one wins, for each asset, each texture with a path and each keyed physics
payload. The order is never changed to make the result stable: it means
something.

- Within one source a key appears once.
- A key keeps its type through all sources. A material cannot become a mesh.
- A pak that is a source brings its deletions. They hide the assets of the
  sources below it, until a later source holds the asset again.
- A patch as a source must directly follow its bases, as it must when it is
  mounted.

References are resolved after all sources are known. So an asset that was
replaced needs nothing any more, and does not keep its old data in the pak.

An asset may name an asset in the pak, or in a dependency. The target must have
the type that the reference expects. A physics payload is always in the same
pak. References must not form a circle, because an asset is loaded after the
assets that it needs.

The physics of a scene and the scene are checked as a pair: the physics were
cooked for exactly this scene. A pair that does not fit is an error. The packer
does not adapt one to the other.

### What goes into the pak

A cooked folder only grows. A cook adds rows and bytes, and leaves the old ones,
because somebody may be reading them. The pak is where this ends: packing is the
one place that throws unused data away.

A payload is packed when

- an asset in the pak uses it, or
- the game can reach it without an asset: a texture by its path, a physics
  payload by its key, and every audio payload.

What remains is counted and reported per source. Only an unused buffer that
still has its own descriptor file in the folder is a warning.

Row 0 of the texture, buffer, script and physics tables means "nothing", or the
neutral texture. It is never the payload of an asset. If selecting removes the
row 0 of a source, the place stays reserved. Otherwise the first real payload
would move to 0 and disappear.

### Numbers change, descriptors do not

A descriptor names its payloads by local slots, and its reference inventory says
which row each slot means. The planner rewrites the inventory for the tables of
the pak. It never opens the descriptor.

```mermaid
flowchart LR
  water["Water:<br/>color is slot 0"]
  water -->|in the folder| before["slot 0:<br/>texture row 3"]
  water -->|in the pak| after["slot 0:<br/>texture row 17"]
```

- The order of the slots stays, because the descriptor counts them.
- Two entries are not rows: "use the neutral texture" and "show the error
  texture". They stay as they are and bring no payload. An asset whose image was
  missing when it was cooked shows the same checkerboard from the pak.
- References by key, to an asset or a texture, need no change.
- A slot whose row is not in the pak is an error
  (`pak.plan.binding_target_unpacked`), never a wrong picture.

This is why a new type of asset needs no change here, as long as it uses the
[reference inventory](../../content/asset-references.md).

### Checked before it is written

The plan is compared with what the runtime relies on, before the output file
exists:

- each region, table, descriptor and index lies inside the file, at its
  alignment, and none overlaps another one;
- sizes and counts fit their fields, and no sum overflows;
- every table has the row size of the current format;
- the directory, the catalog and the header agree about identity, assets and
  types;
- virtual paths are canonical and appear once;
- for a patch, each action fits the bases: only what exists can be replaced or
  deleted, and only what does not exist can be created.

The writer checks its own position before each section. If it is not where the
plan says, the build fails.

### Written once, front to back

The sections follow the order of the [format](../../content/pak-format.md):
header, payloads, tables, descriptors, reference inventories, directory, browse
index, catalog, footer. The runtime finds the footer at the end of the file, and
everything else through it.

- **Gaps are zeros.** Alignment leaves gaps, and they are written as zeros.
  Leftover memory in them would make every pak different.
- **The checksum is made on the way.** The CRC32 of the file is computed while
  its bytes are written. Its own four bytes in the footer are skipped, not
  counted as zeros, and filled in at the end. The runtime computes it the same
  way. A second pass over a file of many gigabytes is not needed.
- **The checksum can be left out.** Then nothing is computed and the field is 0,
  which means that the pak has none. Opening such a pak with verification fails,
  since there is nothing to verify.
- **The file appears complete, or not at all.** It is written through a
  [publication](../cooked-sources/README.md#cooker-file-system) that takes its
  place only at the end.

The manifest contains a SHA-256 of the finished pak. This one does need a second
read: it covers the checksum in the footer, which is known only when all else is
written.

### Same request, same bytes

Assets are in the order of their keys, payloads in the order of their sources
and rows, paths in alphabetical order. No time, no random number and no path of
the machine goes into a pak. The source key is given by the caller, and the
builder never makes one up: it would be another one each time.

Diagnostics have a fixed order too, so two reports can be compared.

This is what makes a patch small. If packing changed bytes by accident, every
asset would look changed.

### The sources stay as they were read

A folder can be cooked again at any time. A reader protects itself with a
[lease](../cooked-sources/root-publication.md#readers): as long as it is held,
no writer removes a file of the state that was read. A build holds the leases of
all its folders from the first read to the last byte written, so its pak shows
one state.

Today ([#191](https://github.com/abdes/DroidNet/issues/191)) each lease ends
when its source has been collected, before the writer copies the files. If the
folder is cooked exactly then, a file can be gone, and the build fails. Its
content is never mixed: a changed file has another name, and data files only
grow.

## When the format grows

**A new type of asset** that uses the existing tables:

1. Add its records to the header of its domain in
   [`Data`](../../../src/Oxygen/Data), by the
   [packing rules](../../content/binary-packing.md).
2. Let its cook step list what it uses in the reference inventory.
3. Nothing changes in the planner's layout or in the writer. Add checks only for
   a rule that concerns several assets, as for a scene and its physics.

**A new kind of payload**, with a table and a region of its own, touches
everything: the footer, the planner's regions and tables, the writer, the
opening of a pak in the runtime, and the reading of cooked sources. Raise the
format version. Paks of the old version are packed again, never read by a second
path.

The records of each domain live in their own header, `PakFormat_<domain>.h`. A
record names a type of another domain in full, for example
`core::ResourceTable`, without giving it a second name. So the reader of a
record always sees who owns its parts.

## Decisions

| #   | Decision                                                      | Why                                                                                                       | Rejected                                                                                                  |
| --- | ------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------- |
| D6  | A complete plan, then a writer without choices                | All errors are found before the first byte. The check and the file cannot differ                          | Planning while writing. It needs less memory, but finds a mistake after gigabytes, and leaves half a file |
| D7  | Payload rows are changed in the inventory, not in descriptors | One mechanism for all types. The descriptor and its hash survive, so a patch can see that nothing changed | A rewriting function per type. Each new field would be a chance to forget it                              |
| D8  | A pak as a source takes the same way as a folder              | Its references, digests and unused data are checked like all others                                       | Copying its directory. The payloads that the new pak needs would be missing                               |
| D9  | Unused data is removed by packing, not by cooking             | A folder may be in use while it is cooked. A pak is new, so nobody reads it yet                           | Compacting folders in place                                                                               |
| D10 | One mount per pak                                             | A pak can be named by its mount. Another pak can say "I need this from `Engine`"                          | Paks with content of several mounts. A need could then not be tied to a name                              |
| D11 | Only the current version of the format                        | One reader and one writer to keep correct. Packing again is cheap                                         | Reading old versions                                                                                      |
| D12 | The checksum can be left out, but nothing else                | During development, time counts more. Order and zeros cost nothing                                        | An option for builds that are not repeatable                                                              |

## Limits

- **Size of a pak.** Positions have 64 bits. A payload and a descriptor must be
  smaller than 4 GiB, and a table has at most 2³² rows.
- **Memory.** The plan holds records, not payloads. The writer reads one payload
  at a time, so the largest payload decides, not the pak.
- **Reading.** Each payload is read twice: once for its digest, once to copy it.
  With a manifest, the finished pak is read once more.
- **Time.** It grows with the content, and must not grow with its square. The
  examples of the engine, 360 assets and 151 payloads in 209 MB, are planned in
  0.3 seconds and written in 0.3 seconds. Two checks of `PakValidation` search
  the whole list for each entry: that of the directory, and that of the payloads
  of a patch. With hundreds of thousands of assets they would dominate:
  [#192](https://github.com/abdes/DroidNet/issues/192).
- **Duplicates.** Within one folder the cook stores equal payloads once. Equal
  payloads of two sources are both stored.
- **Audio.** The format has a table for audio, but nothing cooks audio yet. When
  a pak with audio is packed again, its payloads are copied, but not the fields
  of their rows, such as the sample rate:
  [#193](https://github.com/abdes/DroidNet/issues/193).
