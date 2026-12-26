# Texture

- **Purpose:** What a cooked texture is, how it is named, and what the game may
  rely on when it reads one.
- **Status:** Built. The renderer shows [three of the shapes](#shapes) only.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A cooked texture is an image that needs no more work: the graphics card can take
its bytes as they lie there. It carries its smaller versions with it, and says
of itself how large it is, in which format, and where each part begins. A
texture is not an asset. It is a row in a table, and what uses it names the row,
or a key when the texture belongs to another source.

How an image becomes a texture is [cooking textures](../cooking/textures.md).
How a texture is found and loaded is [the asset loader](asset-loader.md). How
materials use one is [materials](material-asset.md).

## Why

A ship lies in the harbour. Its planks are 4,096 pixels wide, and on the screen
they cover forty. If the game only had the large image, the graphics card would
read millions of pixels to show a few, and the planks would glitter as the
camera moves. If the image were a PNG, it would first have to be unpacked, on
the computer of each player, at each start.

And the pixels alone do not say what they mean. In one image a number is a
colour as the eye sees it, in the next one a direction, in the third a
roughness. If the reader has to guess, the planks come out too dark, or the
light falls on them from the wrong side.

## What happens

| #   | Situation                                               | What happens                                                                                               |
| --- | ------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------- |
| S1  | The ship comes into view                                | Its planks are loaded once, with all their smaller versions, and copied to the graphics card as they are   |
| S2  | Two images of the project cook to the same bytes        | They are stored once. Both names lead to the same row                                                      |
| S3  | A slot of a material has no image                       | The plain value of the material is shown. No texture is involved                                           |
| S4  | An image was lost                                       | The [error texture](asset-references.md#absent-white-and-error) is shown, and the log says what is missing |
| S5  | A texture file is damaged                               | It is refused when it is read, with what is wrong. The slot shows the error texture                        |
| S6  | A sky is drawn, and a person stands in the middle of it | Writing in the sky can be read. It is not mirrored                                                         |
| S7  | A graphics card needs the bytes at other places         | The texture says where each part lies. Whoever copies it reads that, and computes nothing                  |
| S8  | Something names a volume, or an array of cubes          | It loads, and the renderer shows the error texture                                                         |

## The idea

**All that a reader must know stands in the texture itself.**

- No name says what an image is for, and no setting is needed to read it.
- What the cook decided is final. The game does not resize, convert or guess.
- What a texture says of itself is checked once, when it is read. After that,
  everyone can rely on it.

```mermaid
flowchart LR
  file(["Descriptor<br/>.otex"]) -->|names| row["Row in the<br/>table"]
  material(["Material"]) -->|names| row
  row -->|says where| payload
  subgraph payload ["Payload"]
    header["Header"] --> places["Places"] --> pixels["Pixels"]
  end
```

## Terms

- **Row**: the entry of a texture in the table of its source. It holds what a
  tool or the game wants to know without reading any pixels.
- **Payload**: the bytes of the texture: a header, the list of places, and the
  pixels.
- **Mip**: one of the smaller versions of the image. Mip 0 is the full size, and
  each following one is half as wide and half as high, down to one pixel.
- **Layer**: one image of several that share one size and format, such as a side
  of a cube.
- **Subresource**: one mip of one layer. It is what is copied at once.
- **Place**: where a subresource begins in the pixels, how many bytes one line
  takes, and how many it has in all. The code calls it a _subresource layout_.
- **sRGB**: numbers spaced as the eye sees brightness, so that dark shades have
  enough of them. **Linear**: numbers in proportion to the light.

## Design

### Parts

| Part                                                                       | It decides                                       | It refuses to                           |
| -------------------------------------------------------------------------- | ------------------------------------------------ | --------------------------------------- |
| [Format](../../src/Oxygen/Data/PakFormat_render.h) of row and payload      | Which bytes stand where                          | Say how they were made                  |
| [`TextureResource`](../../src/Oxygen/Data/TextureResource.h)               | Whether row and payload are true and fit         | Accept a part that lies                 |
| [`.otex`](../../src/Oxygen/Data/ResourceDescriptor.h)                      | Which row a virtual path means, in one source    | Hold pixels                             |
| [`TextureResidency`](../../src/Oxygen/Vortex/Resources/TextureResidency.h) | What is on the graphics card, and what stands in | Read a file, or compute where a part is |

What they promise:

- **`TextureResource`** exists only when everything in it is right. It owns the
  bytes it was given. It never touches the graphics card. If the bytes are
  wrong, it throws a `CookedFormatError` that says what is wrong, and nothing is
  left behind.
- **`TextureResidency`** gives a valid texture for every key at once: a stand-in
  while the texture loads, the texture when it is on the graphics card, the
  error texture when it cannot be had. Whoever uses a texture holds it, and so
  long it stays on the card.

### Row and names

A texture has no asset key and no type of its own. It is a resource, like a
buffer: stored once in its source, and named by its row. Three things lead to
it:

- **An own reference.** A material names the row of a texture in its own source.
- **A key.** An asset of another source names the texture by a key that comes
  from its virtual path. Only textures can be named in this way
  ([why](asset-references.md#own-texture-or-one-of-another-source)).
- **A descriptor.** A file with the ending `.otex` lies at the virtual path and
  holds the row and its number. It is what a person sees in the project. Several
  can name one row (S2).

Two textures are the same when every field of their rows is, except the place in
the data file. The row holds the SHA-256 of the payload, so this needs no
reading of pixels.

Row 0 is one white pixel that every source has. It belongs to nobody. An image
that happens to be one white pixel gets a row of its own, because row 0 also
says that no image was meant to change anything
([absent, white and error](asset-references.md#absent-white-and-error)).

### Payload

```mermaid
flowchart LR
  header["Header<br/>20 bytes"] --> places["Places<br/>12 bytes each"]
  places --> a["Layer 0<br/>mip 0"]
  a --> b["Layer 0<br/>mip 1"]
  b --> c["…"]
  c --> d["Layer 1<br/>mip 0"]
  d --> e["…"]
```

The order is fixed: all mips of the first layer, then all of the second. It is
the order in which Direct3D 12 counts subresources. The number of a subresource
is `layer × mips + mip`, and there is a place for each one.

**A reader takes the places as they are written.** It never computes where a
part begins from the size of the image, because the space between the parts
depends on how the texture was packed:

| Packing | A line begins at a multiple of | A subresource begins at a multiple of | For                                     |
| ------- | ------------------------------ | ------------------------------------- | --------------------------------------- |
| `d3d12` | 256 bytes                      | 512 bytes                             | Copying to the card without rearranging |
| `tight` | Nothing: the lines are dense   | 4 bytes                               | Tools, and the smallest file            |

Both can be read everywhere. The header says which one it is.

### Shapes

| Shape      | Layers          | Mips halve              | The renderer shows it |
| ---------- | --------------- | ----------------------- | --------------------- |
| 2D         | 1               | Width and height        | Yes                   |
| 2D array   | Any number      | Width and height        | Yes                   |
| Cube       | 6               | Width and height        | Yes                   |
| Cube array | A multiple of 6 | Width and height        | No (S8)               |
| Volume     | 1               | Width, height and depth | No (S8)               |

The cook does not warn about the last two yet
([#198](https://github.com/abdes/DroidNet/issues/198)).

A volume is one layer whose subresource holds all its slices, one after the
other. A texture with one dimension only is allowed by the format, but nothing
makes one.

### What the numbers mean

- **Colour.** The format says whether the numbers are sRGB or linear. The card
  turns sRGB into light while it reads, so a shader always gets light and never
  converts. Alpha is never sRGB.
- **Alpha** is separate from the colour: the colour of a half-transparent point
  is stored at full strength. The header has a flag for colour that was already
  multiplied by its alpha. Nothing writes the flag, and nothing obeys it.
- **A direction** in a normal map is stored in red, green and blue. Green points
  down in the image (`space::texture` in
  [Constants.h](../../src/Oxygen/Core/Constants.h)). There is one convention in
  the engine, so no material has a switch for it.
- **A single value**, such as roughness, is in red. In a texture that packs
  three, red is the occlusion, green the roughness and blue the metalness.
- **Light** that is brighter than white is stored as floating point numbers,
  always linear.

### Sides of a cube

The six layers are in the order that every graphics card expects. Its cube has
its own axes, with +Y up. The world of Oxygen has +Z up, and forward is −Y. So
the name of a side and its direction in the world are not the same:

| Layer | Side of the cube | Direction in the world |
| ----- | ---------------- | ---------------------- |
| 0     | +X               | +X                     |
| 1     | −X               | −X                     |
| 2     | +Y               | +Z, up                 |
| 3     | −Y               | −Z, down               |
| 4     | +Z               | −Y, forward            |
| 5     | −Z               | +Y, back               |

A direction `(x, y, z)` in the world looks up the direction `(x, z, −y)` in the
cube. This only turns the cube and never mirrors it, so what is written in the
sky can be read from inside (S6). The cook, the shaders and everything that
computes light from a sky use this one rule (`space::environment` in
[Constants.h](../../src/Oxygen/Core/Constants.h)).

### What is checked

`TextureResource` compares what the row says, what the header says, and what is
there:

- The shape, the format and the packing are known, and the compression fits the
  format.
- The sizes fit the shape: a cube is square and has six layers, only a volume
  has depth, and there are no more mips than halvings.
- There is one place for each subresource. Its lines are long enough for the
  image, and it lies inside the pixels.

So who holds a texture needs no check before copying. The SHA-256 is not
computed at each load. It is compared when a source is
[verified](loose-cooked-content.md) in full.

### Walk through: the planks load

```mermaid
sequenceDiagram
  participant loader as Asset loader
  participant residency as TextureResidency
  participant card as Graphics card
  Note over residency: The material<br/>gets a stand-in
  residency->>loader: Load it
  loader-->>residency: Checked texture
  residency->>card: Copy each subresource
  card-->>residency: Done
  Note over residency: The material<br/>gets the planks
```

1. The material asks by key and gets something to draw with at once.
2. The loader reads the row and the payload and checks them.
3. The residency creates the texture on the card and copies each subresource
   from its place.
4. When the copy is done, the next frame gets the planks (S1).

**When it fails (S5).** The payload was cut short by a full disk. The check in
step 2 finds that a place lies outside the pixels. No texture comes into being,
the log says why, and the residency gives the error texture from then on. The
ship is still drawn.

## Decisions

| #   | Decision                                     | Why                                                                                                     | Rejected                                                                                                                                      |
| --- | -------------------------------------------- | ------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | A texture is a resource, not an asset        | It names nothing else, and equal ones are stored once. Two assets are never one, however equal they are | An asset for each image: a key, a type and a list of references for each of forty images of a ship                                            |
| D2  | The places are stored                        | A reader cannot compute them wrongly, and another card can get another packing                          | Compute them from size and format. The cook and each reader would have the same rule twice, and a difference would show as noise in the image |
| D3  | All mips are in the texture                  | They need filters that are too slow for the game, and care for what the numbers mean                    | Make them on the card at load. A compressed image would have to be unpacked for that                                                          |
| D4  | The format says sRGB or linear               | The card converts for free, and filters correctly                                                       | A setting on the material. It could contradict the image, and each shader would have to convert                                               |
| D5  | One convention for cubes, and the cook turns | Skies of any origin look right, and no shader has a special case                                        | Keep each image as it was made, with a flag. Every reader would have to obey the flag                                                         |
| D6  | One convention for green in normal maps      | The same. A material cannot be set wrongly                                                              | A switch on the material                                                                                                                      |
| D7  | The reader refuses, and does not repair      | A texture with one wrong place shows other memory                                                       | Draw what can be drawn                                                                                                                        |

## Limits

- **One payload has less than 4 GiB**, because its places have 32 bits.
- **Two families of formats:** without compression, and BC7. The renderer
  refuses other compressed ones. BC4, BC5 and BC6H are
  [planned](https://github.com/abdes/DroidNet/issues/87).
- **A texture is loaded whole.** Its mips cannot be loaded one by one.

## Reference

The [row](../../src/Oxygen/Data/PakFormat_core.h) has 63 bytes:

| Field              | Bytes | Meaning                                              |
| ------------------ | ----- | ---------------------------------------------------- |
| `data_offset`      | 8     | Where the payload begins in its file                 |
| `size_bytes`       | 4     | Size of the payload                                  |
| `texture_type`     | 1     | The shape, a `TextureType`                           |
| `compression_type` | 1     | 7 for BC7, 0 for none. It follows from the format    |
| `width`, `height`  | 4 + 4 | Of mip 0, in pixels                                  |
| `depth`            | 2     | Slices of a volume, otherwise 1                      |
| `array_layers`     | 2     | Layers                                               |
| `mip_levels`       | 2     | Mips                                                 |
| `format`           | 1     | A [`Format`](../../src/Oxygen/Core/Types/Format.h)   |
| `alignment`        | 2     | 256, whatever the packing                            |
| `content_hash`     | 32    | SHA-256 of the whole payload, with header and places |

The [header](../../src/Oxygen/Data/PakFormat_render.h) of the payload has 20
bytes:

| Field                  | Bytes | Meaning                                         |
| ---------------------- | ----- | ----------------------------------------------- |
| `magic`                | 4     | `OTX1`                                          |
| `packing_policy`       | 1     | 1 for `d3d12`, 2 for `tight`                    |
| `flags`                | 1     | A flag that the reader does not know is refused |
| `subresource_count`    | 2     | Layers × mips                                   |
| `total_payload_size`   | 4     | Size with the header                            |
| `layouts_offset_bytes` | 4     | Where the places begin                          |
| `data_offset_bytes`    | 4     | Where the pixels begin                          |

A place has 12 bytes: `offset_bytes`, counted from the beginning of the pixels,
`row_pitch_bytes` and `size_bytes`. In a compressed format, a line is a line of
blocks of 4 by 4 pixels.

An `.otex` file has 73 bytes: `OTEX`, the number of the row, a version, and a
copy of the row. Where rows and payloads lie in a source is said by
[loose cooked content](loose-cooked-content.md) and the
[pak format](pak-format.md).
