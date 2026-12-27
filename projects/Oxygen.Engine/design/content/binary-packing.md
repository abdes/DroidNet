# Binary packing

- **Purpose:** How every record of a cooked file is laid out, and why.
- **Status:** Partly built. Some records do not follow rules 2, 3 and 7 yet:
  [#147](https://github.com/abdes/DroidNet/issues/147),
  [#148](https://github.com/abdes/DroidNet/issues/148).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [The nine rules](#the-nine-rules) ·
[Decisions](#decisions) · [Limits](#limits)

A cooked file is written by one program and read by another, perhaps built by
another compiler. Both must see the same bytes. So a record is declared once, in
a header that both include. It has no hidden bytes, the compiler checks its
size, and every byte without a meaning is zero. There is no room kept for later.
When a layout changes, its version goes up, readers refuse the old files, and
the author cooks again.

## Why

A crate has a collision shape: a box of one metre. The cooker writes it on a
build machine. A game reads it on the player's machine, and must find the box.

If each program describes the record in its own way, the two descriptions drift
apart. If the compiler places the fields, it can leave gaps between them, and
another compiler or another setting leaves other gaps. The gaps hold whatever
was in memory, so the same crate cooked twice gives two different files. Then an
engineer adds a field. An old file still opens, and its next bytes are taken for
the new field. The crate falls through the floor, and no message says why.

In scope: the records of paks, of loose cooked folders, and of the small files
beside them. Other documents say where the parts of a [pak](pak-format.md) or of
a [loose cooked folder](loose-cooked-content.md) are, how an asset
[lists what it refers to](asset-references.md), and what a caller does about
[an error](content-model.md#admitting-cooked-content). What a field means is in
the design of its asset, and beside its declaration.

## What happens

| #   | Situation                                      | What the person does and sees                                           |
| --- | ---------------------------------------------- | ----------------------------------------------------------------------- |
| S1  | An author cooks the crate, a player loads it   | The box is the same, whatever compiled the two programs                 |
| S2  | An engineer adds a field to a record           | The build stops until the stated size is changed                        |
| S3  | The content is older or newer than the program | It is refused as an unsupported version; the author cooks again         |
| S4  | The file was damaged after the cook            | It is refused, with the rule it breaks; the author replaces it          |
| S5  | A writer leaves something in unused bytes      | The asset is refused while it cooks; the engineer corrects the writer   |
| S6  | An importer gives a better result              | Old content still loads, and the tools show that it can be cooked again |

## The idea

**The bytes of the record in memory are the bytes in the file.**

What follows:

- A record is copied in one piece. Nothing has to be converted, so no conversion
  can be wrong.
- One declaration serves the writer, the reader and every tool.
- The compiler can check the format, because the format is a type.
- Gaps, byte order and unused bytes are decided here, and not by a compiler or a
  machine.

## Terms

- **Record**: a structure of fixed size whose bytes are its form in the file.
- **Descriptor**: the cooked form of an asset. It is a record, often followed by
  other records and by its strings.
- **Reserve**: bytes of a record that have no meaning.
- **Union arm**: one of several forms that the same bytes can take. Another
  field, the tag, says which one is active.

## Design

### Who promises what

| Part                                                        | Module  | It decides                         | It refuses to          |
| ----------------------------------------------------------- | ------- | ---------------------------------- | ---------------------- |
| [Format headers](../../src/Oxygen/Data/PakFormat.h)         | Data    | The layout of each record          | Describe an old layout |
| [Version list](../../src/Oxygen/Data/PakFormatVersions.inc) | Data    | Current versions and revisions     | List an old version    |
| [Record copy](../../src/Oxygen/Serio/Record.h)              | Serio   | Whether a type can be copied whole | Judge its values       |
| Writers                                                     | Cooker  | The values                         | Leave a byte undefined |
| Readers                                                     | Content | Whether the bytes are acceptable   | Repair or guess        |

The records of the [loose index](../../src/Oxygen/Data/LooseCookedIndexFormat.h)
and of the
[texture and buffer sidecars](../../src/Oxygen/Data/ResourceDescriptor.h) follow
the same rules. The catalog of a pak and the lists of references are written
value by value, without a structure: same byte order, no gaps, no reserve.

### Bytes and numbers

These hold in every cooked file:

- Integers are little-endian, and floating-point numbers are IEEE-754. The
  engine compiles only for little-endian machines, so no reader swaps bytes.
- Every number and enumeration has a stated size. There is no pointer, no
  `size_t` and no C++ `bool`. A yes or no is an integer that is 0 or 1, because
  reading any other byte as a `bool` has no defined result.
- A string is outside the record, which holds its offset in a table of UTF-8
  text.
- A field can lie at any address. So a reader copies the record and does not
  point into the file.

### A value that can be absent

A record cannot leave a field out. Each optional value has one stated way to say
"none", which is never a valid value:

| Field                               | None is                               |
| ----------------------------------- | ------------------------------------- |
| A key or an ID                      | All bytes zero                        |
| A string of a descriptor            | Offset 0, the empty text              |
| A range of records                  | Offset 0 and count 0                  |
| A position where 0 is valid         | The largest number, all bits set      |
| A number where all values are valid | A second field says whether it is set |

A reader never replaces a damaged value by "none".

### What a reader trusts, and what it refuses

A reader trusts one thing: the layout, once the version is the one it was built
for. Everything else in the file is a claim. It refuses:

- a file or a descriptor of another kind, or of another version;
- a size, a count or an offset that leads outside what holds it;
- a row size that is not the size of the record;
- a reserve that is not zero, in the record or in its active arm;
- a kind, a type or a flag that the format does not define;
- a descriptor whose bytes do not give the hash that it records.

Copying a record checks none of this, and cannot. The bytes are then in the
right fields, and whoever uses a field checks its value. The refusal says which
rule is broken; the
[families of errors](content-model.md#admitting-cooked-content) say what to do.

### Unused bytes

A reserve makes a record a round size, or the arms of a union equal. It never
means "later".

Writers set it to zero, so the same values give the same bytes and the same
hash, and nothing from the memory of the cooker ends in a shipped file. Readers
refuse any other value, because a byte that nobody checks fills with things that
nobody knows about. Only the active arm of a union is checked. A tag that
selects no arm is refused itself.

### How a format changes

1. The engineer changes the record. The compiler stops at the size check, and
   the engineer states the new size.
2. The engineer raises the version of that format in the
   [version list](../../src/Oxygen/Data/PakFormatVersions.inc). Writers, readers
   and tools all take it from there.
3. Readers refuse all older files. Nothing converts them.
4. The author cooks the content again from its source.

A version covers what can change together. Each type of asset has its own, so a
new field in the collision shape makes only the shapes old. The version of the
pak, and that of the loose index, cover their tables and the lists of
references. The catalog, the browse index and each kind of sidecar have one too.

There is no reader for an old version. Cooked content is a product: its source
exists, and cooking it again is the ordinary way to get it. An old reader would
be a second truth about the format, to be tested for ever.

**An importer revision** answers another question. The format says how the bytes
are read. The revision says how the values were found. When an importer computes
better normals, an old file is still read correctly, but it is no longer what
the cook would give. So each importer has a number of its own. It goes up when
the importer gives another result for the same input while all formats stay the
same. The engine does not check it at a load. The tools that cook report it with
the command `versions`, and the host that keeps the content decides what to cook
again.

### Walk through: the crate's box

The same steps show where a damaged or an outdated shape stops.

```mermaid
flowchart TD
  bytes["Descriptor<br/>of the crate"] --> hash{"Hash fits?"}
  hash -->|no| damaged["Refused:<br/>damaged"]
  hash -->|yes| version{"Version is<br/>current?"}
  version -->|no| old["Refused:<br/>cook again"]
  version -->|yes| kind{"Kind is known,<br/>reserve is zero?"}
  kind -->|no| corrupt["Refused:<br/>corrupt"]
  kind -->|yes| box["A box"]
```

1. The cooker fills the shape: a box, with half a metre on each side of its
   centre. The parameters are a union with arms of 80 bytes. A box uses 12,
   three times the number 0.5, which is `00 00 00 3F`. The other 68 are zero.
2. The cooker records the hash of the descriptor in it, and reads the shape with
   the engine's own decoder before it publishes it.
3. The engine compares the hash. A bit that changed on the disk stops here.
4. It compares the version. A shape of older tools stops here, although its hash
   is correct. If the format of the whole pak or folder changed, the mount has
   refused it already.
5. It reads the kind, which selects the arm, and checks the 68 bytes. A writer
   that left something there made a correct hash too, but is refused here, and
   at step 2 already.
6. The box is one metre wide, as authored.

## The nine rules

They hold for every packed structure of a cooked file. Other documents cite them
by number.

### Rule 1: One-byte packing

Every structure is declared with `#pragma pack(1)`.

```cpp
#pragma pack(push, 1)
struct MyFormatStruct {
  // fields
};
#pragma pack(pop)
static_assert(sizeof(MyFormatStruct) == EXPECTED_SIZE);
```

Otherwise the compiler adds gaps, and their size and content are its own choice.
A structure inside another one is packed too: the outer one does not pack it.

### Rule 2: The size is checked

Every packed structure MUST have `static_assert(sizeof(...) == N)`. A change of
a layout is then deliberate, and visible in a review.

The size does not show that two fields of equal size changed places. The records
that locate all others, in
[`PakFormat_core.h`](../../src/Oxygen/Data/PakFormat_core.h), therefore state
the offsets of their fields as well.

### Rule 3: No reserve without a reason

A reserve MUST NOT be added without an explicit justification. Two are valid:

1. It fills a union arm, as [rule 7](#rule-7-union-arms-have-one-size) demands.
2. It rounds the record to a power of two (64, 128 or 256 bytes), or aligns it
   to a cache line of 64 bytes.

"We might need space later", "forward compatibility" and "it makes the size look
nice" are not valid. The default is no reserve. A format evolves through its
[version](#how-a-format-changes).

### Rule 4: One name for a reserve

A justified reserve is named `_reserved`, and a comment says why it is there.

```cpp
uint8_t _reserved[48] = {};  // Round to 64-byte cache line
```

`reserved`, `reserved0`, `reserved1`, `_padding`, `_pad`, and a reserve without
its comment are forbidden. With one name, a search finds every reserve, and one
check serves them all.

### Rule 5: A reserve is at the end

It comes after all active fields, so that the fields stay together and the
comment covers all that follows.

The one exception is `PakFooter`. Its `_reserved` precedes `pak_crc32` and
`footer_magic`, because the magic must be the last 8 bytes of the file and the
CRC32 is at a fixed distance from the end.

### Rule 6: A reserve is zero

Every reserve MUST be initialized to zero with `= {}`. A writer that does not
think about it is then correct. [Unused bytes](#unused-bytes) says why it
matters.

### Rule 7: Union arms have one size

All arms of a union MUST be padded to the same size, with `_reserved` at the end
of each arm.

```cpp
#pragma pack(push, 1)
union ShapeParams {
  struct { float radius; float _reserved[19] = {}; } sphere;    // 80 bytes
  struct { float extents[3]; float _reserved[17] = {}; } box;   // 80 bytes
};
#pragma pack(pop)
static_assert(sizeof(ShapeParams::sphere) == sizeof(ShapeParams::box));
```

Without it, the bytes after a short arm belong to nobody: no writer sets them,
and no reader can name them to check them.

### Rule 8: Alignment padding has its own name

When a field inside a record must be aligned, which is rare in a packed one, the
padding is named `_pad_<reason>`:

```cpp
uint8_t _pad_for_alignment[3] = {};
```

It is allowed only for alignment, and MUST NOT serve as a reserve. The two names
keep apart a gap that the layout needs and a tail that rounds it.

### Rule 9: Large fields first

Fields are ordered by descending size when possible. Large fields then tend to
lie on their natural boundaries, although nothing guarantees it.

## Decisions

| #   | Decision                                     | Reason                                         | Rejected                                          |
| --- | -------------------------------------------- | ---------------------------------------------- | ------------------------------------------------- |
| D1  | The record in memory is the form in the file | One declaration cannot disagree with itself    | Text or a tagged format: parsed at each load      |
| D2  | Packed records                               | The layout is ours, not a compiler's           | Explicit padding: a misplaced field opens a gap   |
| D3  | A version, no room for later                 | One layout cannot be misread as another        | Spare fields: an old reader ignores their meaning |
| D4  | Exactly one version is read                  | Content can be cooked again                    | Old readers or a converter: a second truth        |
| D5  | A reserve that is not zero is refused        | The fault is found where it was made           | Ignore it: unknown data reaches the player        |
| D6  | Importer revisions apart from versions       | Better values do not make old bytes unreadable | One number: readable content would be refused     |
| D7  | Little-endian only                           | Every supported machine is                     | Swap on reading: code that nothing runs           |

## Limits

- The size of a payload and the number of a row have 32 bits, so one payload is
  smaller than 4 GiB. A position in a file has 64 bits.
- The version of an asset has 8 bits.
