# Material asset

- **Purpose:** What a material says about a surface, and why it looks the same
  whoever made it and whatever file it came from.
- **Status:** Partly built. Part of what a material can say is
  [kept but not drawn](#kept-but-not-drawn):
  [#111](https://github.com/abdes/DroidNet/issues/111).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

An artist describes a surface once, and it looks the same wherever it is used. A
material holds the values and names the images of that surface, and it says how
each of them must be read. A model file that says the same thing in another way
is translated when it is imported, so nothing after the import has to guess. A
material describes only the surface: not the object that wears it, not the view,
and nothing of the GPU. Its parameters are a fixed set, and the renderer does
not draw all of them yet.

## Why

An artist makes an old brass lantern. The brass is worn: shiny on the edges,
dull in the dents, dark in the seams. The bulb glows. The artist paints this
into images: one for the colour, and one that packs three grey pictures into its
red, green and blue channels, for seams, roughness and metal.

The lantern reaches the engine by three roads. This artist exports it as glTF. A
second studio delivers the same lantern as FBX, and paints how _glossy_ the
brass is, not how rough. A third person writes the material by hand, in Oxygen's
own format.

Each file is right in its own words. But if the engine reads the glossy image as
a rough one, the polished edges turn dull and the dents shine. If it takes the
wrong channel of the packed image, the brass becomes plastic. Nothing fails and
no message appears. Somebody sees weeks later that one lantern looks wrong, and
cannot tell whether the file, the import or the renderer is to blame.

In scope: what a material can say, what each value means, how a value and an
image combine, which materials are refused, and how the set of parameters grows.

Out of scope, and who owns it:

- How source files are imported and cooked: the [Cooker](../cooking).
- How a material and its textures are loaded, and what a caller sees when that
  fails: the [asset loader](asset-loader.md).
- How a material is named, and how it names its textures:
  [portable references](portable-references/README.md).
- How light and surface interact, and the units of light:
  [physically based rendering](../vortex/physically-based-rendering.md).
- Which material a surface of an object wears: its geometry, or a
  [change of the scene](scene-asset.md#values-and-changes).

## What happens

| #   | Situation                                    | What the person sees                                             |
| --- | -------------------------------------------- | ---------------------------------------------------------------- |
| S1  | The glTF lantern is imported                 | Its brass looks as the file describes it                         |
| S2  | The FBX lantern, with its glossy image       | The same brass                                                   |
| S3  | The lantern is written by hand               | The same brass, from the same values                             |
| S4  | One image is used twice, tiled differently   | Each use is tiled as its author asked                            |
| S5  | The bulb is dimmed to zero, then lit again   | The colour of the glow was kept                                  |
| S6  | A hand-written value is out of range         | The cook refuses the material and names the value                |
| S7  | A value in a model file is out of range      | A warning, and the model imports with a valid value instead      |
| S8  | An image is missing when the material cooks  | A warning, and the material cooks                                |
| S9  | An image is missing when the material loads  | A warning, and the error texture in its place                    |
| S10 | A cooked material breaks a rule              | It is not loaded, nor is the geometry that needs it              |
| S11 | The lantern has a glass that lets light pass | The glass is kept in full, but drawn as an ordinary surface      |
| S12 | A file says what no material can hold        | A warning that names what was left out                           |
| S13 | One lantern of ten must be rusty             | Another material is assigned to it. The other nine do not change |
| S14 | A surface has no material                    | It wears the engine's default: white, dull, without images       |

A message of the cook names the material or its file and carries a code that a
tool can recognize. For a hand-written file that breaks the schema, it also
gives the place in the file.

## The idea

**A material says what each of its values means, so everything after it only
reads.**

What follows:

- There is one vocabulary. Every road into the engine ends in it, and the
  differences between file formats end there too.
- The renderer never asks where a material came from. It never concludes
  anything from its content, such as "these two images are the same, so they
  must be packed".
- Where images come in two conventions, the material keeps the image as it is
  and states the convention. Everywhere else there is only one.
- A new way to say something is a new statement. What existing materials say
  keeps its meaning.

```mermaid
flowchart LR
  gltf([glTF file]) --> words
  fbx([FBX file]) --> words
  hand([Descriptor]) --> words
  words["Material<br/>source"] -->|cook| cooked[("Cooked<br/>material")]
  cooked -->|load| asset["Material<br/>asset"]
  asset -->|read| renderer["Renderer"]
```

## Terms

- **Material**: the description of one kind of surface, as an asset that many
  objects share. It never changes once it is cooked.
- **Descriptor**: a material as a person or a tool writes it, in JSON. Its
  [schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.material-descriptor.schema.json)
  defines it.
- **Cooked material**: the binary form that the engine loads. How it is made is
  in [cooking materials](../cooking/materials.md).
- **Factor**: a number or a colour that holds for the whole surface.
- **Slot**: a place for one image with one purpose, such as the base colour or
  the normals. A slot is empty or names a texture.
- **Sample**: what a slot's image gives at one point of the surface.
- **Statement**: a part of the material that says how a factor or a sample is
  read. "This image holds glossiness" is one.
- **Surface mode**: _opaque_, _masked_ (each point is there or not) or _blended_
  (each point covers what is behind it by some amount).

## Design

### Parts

| Part                                                                        | Module  | It decides                                 | It refuses to                    |
| --------------------------------------------------------------------------- | ------- | ------------------------------------------ | -------------------------------- |
| [Model adapters](../../src/Oxygen/Cooker/Import/Internal)                   | Cooker  | What a glTF or FBX material means here     | Pass a convention on, unstated   |
| [Material source](../../src/Oxygen/Cooker/Import/Internal/MaterialSource.h) | Cooker  | Whether a material is valid                | Treat one origin differently     |
| [Material pipeline](../../src/Oxygen/Cooker/Import/Internal/Pipelines)      | Cooker  | The stored form, with every statement made | Leave a choice to the renderer   |
| [Format rules](../../src/Oxygen/Data/MaterialDescriptor.h)                  | Data    | Which cooked materials are well formed     | Repair one                       |
| [Material loader](../../src/Oxygen/Content/Loaders/MaterialLoader.h)        | Content | Which textures the material needs          | Touch the GPU                    |
| [Material asset](../../src/Oxygen/Data/MaterialAsset.h)                     | Data    | Nothing: it gives the values               | Change after it is published     |
| [Material residency](../../src/Oxygen/Vortex/Resources/MaterialResidency.h) | Vortex  | How the values reach the GPU               | Read meaning into slots or names |
| [Surface evaluation](../../src/Oxygen/Graphics/Direct3D12/Shaders/Vortex)   | Shaders | What the surface is at one point           | Know the source format           |

The adapters and the descriptor reader both produce a material source. From
there on, one pipeline cooks them all.

### How a factor and a sample combine

The rule is multiplication: the value at a point is the factor times the sample.
An empty slot leaves the factor alone. So an image carries the detail, and the
factor scales or tints it without a new image. Base colour, metalness, roughness
and emission follow this rule. The alpha of the base colour is the opacity.

Images of colour are converted to linear light by their texture format, as the
[units and working colour](../vortex/physically-based-rendering.md#units-and-working-color)
say. The factors are linear already.

Below, _F_ is the factor and _S_ the sample. Three values need more than the
rule.

**Roughness.** An image can hold roughness, or its opposite, glossiness. The
material states which:

| The image holds | Roughness of the surface |
| --------------- | ------------------------ |
| Roughness       | `F × S`                  |
| Glossiness      | `1 - (1 - F) × S`        |

The factor is a roughness in both cases. An author who works in glossiness gives
a glossiness _G_, and the cook stores `F = 1 - G`. The second line is then
`1 - G × S`: factor and image multiply as glossiness, and the result is turned
into roughness once.

**Occlusion.** This is how much of the light around it reaches a point. The
factor can mean two things, and the material states which:

| The factor is | Occlusion of the surface | With an empty slot |
| ------------- | ------------------------ | ------------------ |
| A multiplier  | `F × S`                  | `F`                |
| A strength    | `1 + F × (S - 1)`        | `1`, unoccluded    |

At strength 0 the image has no effect, and at 1 it has all of its effect. glTF
means strength. A strength without an image has nothing to scale, so the surface
is unoccluded.

**Normals.** The factor scales how far the image tilts the surface, not the
sample as a whole. When the image is rotated on the surface, the directions it
holds are turned back by the same angle, so a dent painted on the left still
catches the light from the left.

### Emission

Emission is light that the surface gives by itself. It is added to the light
that the surface reflects. It does not light other objects.

An author gives a colour, from 0 to 1, and an intensity. The cook multiplies
them once, and the cooked material holds only the product. The two are kept
apart in the descriptor because people change them apart: a bulb dimmed to zero
must not forget that it was orange.

The product is stored in full precision. It covers a wide range, and rounding it
would change what the author entered. The factors that stay between 0 and 1,
such as roughness, are stored in 16 bits.

### Packed images

A model often carries roughness in the green channel of an image and metalness
in the blue one. In an ordinary image, each of them would be in red. The cooked
material states which it is, and the renderer reads that statement only.

An author can state it in the descriptor: `force_packed` or `force_separate`.
Without either, the cook decides, by one rule. It is packed when a single image
fills both slots and is sampled the same way for both. An FBX file cannot say
that an image is packed, so its import takes one image in both slots as packed.
A person who uses one plain grey image for both slots states `force_separate`,
because an image with only a red channel has nothing in green and blue.

Occlusion is not part of this statement. It always reads the red channel,
through its own slot. An image that packs all three therefore fills three slots.
An image without occlusion leaves that slot empty, and nobody takes its unused
red channel for occlusion.

### Slots and how each is sampled

Each slot has its own sampling: which of the two UV sets of the mesh it follows,
how the image is scaled, rotated and moved, whether it repeats, mirrors or
clamps at its edges, and how it is filtered. The scale is applied first, then a
counter-clockwise rotation around the UV origin, then the offset:

```text
u' = scale.x × u × cos(a) - scale.y × v × sin(a) + offset.x
v' = scale.x × u × sin(a) + scale.y × v × cos(a) + offset.y
```

The sampling belongs to the slot, not to the image. The same brushed-metal image
can repeat eight times in one slot and once in another, and it is still one
texture in memory.

Three filters are stated apart: for an image that is seen enlarged, for one that
is seen small, and between its mips. An artist of a pixelated image wants hard
edges near and calm surfaces afar, and can say so. Without mips, the image is
always read at its full size. There is no setting for anisotropic filtering.

How the renderer carries this to the GPU is in
[bindless rendering](../vortex/bindless-rendering.md#how-a-material-samples).

### Missing images

A slot names a texture; it does not contain one. A missing image never stops a
material, because the rest of the surface is still worth seeing. What is shown
depends on when it is missed:

- **While a descriptor cooks:** the slot becomes empty, with a warning, and the
  factor stands alone. A reference to a mount that the cook does not have is an
  error instead: it is a fault of the setup, not a lost image.
- **While a model imports:** the slot shows the error texture, with a warning.
- **While the material loads:** the slot shows the error texture, with a warning
  ([optional textures](asset-loader.md#dependencies)).

The error texture is made to be seen in a slot that holds a colour. In a slot
that holds data, such as roughness, its pixels are read as data, and the log is
the better witness.

### Surface mode and sides

- **Opaque** ignores the opacity.
- **Masked** keeps a point when its opacity is at least the cutoff, and drops it
  otherwise. The cutoff is tested as authored: 0 keeps every point.
- **Blended** uses the opacity as the amount that covers what is behind.

A descriptor can give the mode as its `domain`, as its `alpha_mode`, or as both.
If one is absent, it follows the other. If they contradict each other, the cook
warns and stores a single answer, so all passes of the renderer cut the same
holes.

A material also states whether it is seen from both sides, and whether it is
unlit. An unlit material shows its base colour and its emission, whatever light
falls on it.

### Procedural grid

A material can carry a grid of lines in world space, for floors and test
surfaces that need a scale without an image. Its presence in the descriptor
turns it on. It is drawn over the base colour, and the lines also emit their
colour, so that they stay visible in the dark. Few materials use it, so the
renderer keeps its values in a buffer of their own, not in the record that every
material pays for.

### Shader references

A material can name a shader for each stage of the pipeline: a source path, an
entry point and defines. When a descriptor names none, the cook writes the
engine's own.

Each reference has one spelling, called canonical: a path relative to the shader
folder, and defines sorted by name. The cook rewrites an authored path or list
of defines into that spelling, and refuses what has none. One
[set of rules](../../src/Oxygen/Core/Types/ShaderRequestRules.h) serves the
cook, the loader and the shader system of the renderer. So what the last of them
would refuse, the author learns from the first.

### Kept but not drawn

A material can hold more than the renderer draws today. An import keeps what the
file says, and the picture completes when the renderer learns it.

| What a material can say                 | What is drawn today                   |
| --------------------------------------- | ------------------------------------- |
| Transmission, thickness and attenuation | An ordinary surface ([#111])          |
| Sheen and clearcoat                     | The surface without them ([#111])     |
| Specular level, index of refraction     | The default reflectance ([#111])      |
| Unlit, on an opaque or masked surface   | Direct light falls on it ([#152])     |
| Decal, user interface, post-process     | A blended surface                     |
| Shaders of its own                      | The shaders that the renderer chooses |

[#111]: https://github.com/abdes/DroidNet/issues/111
[#152]: https://github.com/abdes/DroidNet/issues/152

The images of these parameters are loaded with the material, but the renderer
never asks for them. No warning appears, because the cooked material has lost
nothing. The specular level already has its meaning: a surface that is not a
metal reflects `0.08 × level` of the light that meets it head-on, and the
default of 0.5 gives the usual 4%.

### What a material never holds

- **State of the GPU.** A material names textures as assets. Where they are in
  GPU memory is known to the
  [renderer](../vortex/bindless-rendering.md#materials) only, and changes while
  the material does not.
- **Facts of the object.** Whether it is visible, casts a shadow or receives one
  belongs to the object in the scene. Ten lanterns share one material, and one
  of them may be hidden.
- **Changes for one object.** To make one lantern rusty, the scene assigns
  another material to its surface. A material that changed for one object would
  change for all of them.

### Refusing and repairing

The same defect is treated in two ways, because the person who can correct it is
different:

- **A descriptor is refused.** Its author is there and can correct one line.
- **A model is repaired, with a warning.** Its file comes from another program,
  often from another person. A value that is not a number takes its default, an
  emission out of range is brought into range, and a third UV set becomes the
  first. The rest of the model is worth having.

What a model says and no material can hold is dropped, with a warning that names
it.

A cooked material is never repaired. The format rules refuse one with an unknown
surface mode, statement or shader stage, an emission out of range, a sampling
that does not exist, or shaders that are not canonical. A material is a required
dependency, so the geometry that needs it fails with it, and the
[failure contract](asset-loader.md#failure-contract) says what the caller gets.

### How it grows

Three rules let the set of parameters grow without changing how existing
materials look:

1. The default of a new parameter draws what was drawn before it existed.
2. A new way to read an existing value is a new statement. An existing statement
   never changes its meaning.
3. A parameter may be stored before the renderer draws it, when its meaning is
   defined. Authors and importers can then use it, and no file has to be
   imported again for the picture to improve.

The engine reads only the current cooked format. When the format changes, the
content is cooked again from its sources, so there is no second reading of old
files to keep alive.

### Walk through: two lanterns, one brass

One point of the brass, as the glTF and the FBX file describe it:

```mermaid
sequenceDiagram
  participant A as Adapter
  participant C as Cook
  participant L as Loader
  participant R as Renderer
  Note over A: 1. reads the file
  A->>C: 2. material source
  Note over C: 3. validates and<br/>states the packing
  C->>L: 4. cooked material
  Note over L: 5. checks it and<br/>binds its textures
  L->>R: 6. material asset
  Note over R: 7. combines factor<br/>and sample
```

1. The glTF file has a roughness factor of 0.8, a packed image whose channels
   are 0.6, 0.5 and 1.0 at this point, and an occlusion strength of 0.5. The FBX
   file has a glossy image, 0.6 at this point.
2. The glTF adapter puts the packed image in the slots for metalness, roughness
   and occlusion, and states that the occlusion factor is a strength. The FBX
   adapter puts its image in the roughness slot, states that it holds
   glossiness, and gives the factor 0. In FBX an image replaces the value, so
   the factor must have no effect.
3. In the glTF material, one image fills the metalness and roughness slots and
   is sampled the same way, so the cook states that it is packed.
4. From here on, both lanterns are the same kind of thing.
5. The loader refuses what breaks the format, then loads the images with the
   material.
6. The renderer gets an object that never changes, with a key for each texture.
7. The glTF roughness is `0.8 × 0.5 = 0.4`, from green, and its occlusion is
   `1 + 0.5 × (0.6 - 1) = 0.8`, from red. The FBX roughness is
   `1 - (1 - 0) × 0.6 = 0.4`. The two lanterns shine alike.

The bulb is as simple. The hand-written lantern has the emission colour
`(1, 0.6, 0.2)` and the intensity 500. Its cooked material holds
`(500, 300, 100)`.

### Walk through: a UV set that does not exist

A mesh has two UV sets, 0 and 1. Someone asks for set 2.

```mermaid
flowchart TD
  hand([Descriptor]) --> schema{"Cook:<br/>set exists?"}
  schema -->|no| error["1. Error with its<br/>place in the file"]
  model([Model file]) --> repair{"Import:<br/>set exists?"}
  repair -->|no| warn["2. Warning,<br/>first set used"]
  tool([Another tool]) --> rules{"Loader:<br/>set exists?"}
  rules -->|no| refuse["3. Material and<br/>geometry refused"]
```

1. **In a descriptor.** The author typed `"uv_set": 2` for the roughness image.
   The cook reports the value and its place in the file, and writes no material.
   The author corrects it and cooks again.
2. **In a model.** An image of the glTF file follows its third UV set. The
   import warns that vertices hold two, names the slot, and uses the first set.
   The lantern arrives, with one image that may lie wrongly on it.
3. **In a cooked file.** A tool that does not use the engine's cook wrote it. No
   author is there, and the shader would read set 0 without a word. The loader
   refuses the material and says that the UV set is unknown. The lantern's
   geometry fails with it, and the message names both.

The rule is the same each time. Only the answer changes, with who can correct
the fault.

## Decisions

**D1. The cooked material states every convention, and the renderer infers
none.** A statement can be read in a file and checked. _Rejected:_ let the
renderer conclude that an image is packed because several slots share it. It is
the simplest way, since it stores nothing. But it overrules an author who shares
an image for another reason, and the mistake shows only as a wrong picture.

**D2. File formats are translated at import.** One place for each format knows
its conventions. _Rejected:_ keep the source's own model beside ours and let the
renderer handle each. Every shader, tool and test would then deal with every
format, for ever.

**D3. A glossy image is kept, and the material says so.** _Rejected:_ invert the
image when it is cooked. An image that another material reads plainly would have
to be stored twice. _Rejected:_ invert the sample but multiply the factor as
roughness. The two do not multiply as the author meant: with a glossiness of 1,
the factor is 0 and the image has no effect.

**D4. Occlusion always reads its own slot.** It is right whatever the slots
share. It costs one more sample when the packed image also holds occlusion.
_Rejected:_ reuse the sample of the packed image. It is right only while both
are sampled the same way.

**D5. Sampling belongs to the slot.** _Rejected:_ one UV transform for the whole
material. Files give one to each image, and an import would lose them.
_Rejected:_ sampling as a property of the texture. An image used in two ways
would have to be stored twice.

**D6. A fixed set of parameters, not a graph.** The engine knows the meaning of
each value, so it can check and import materials, and all of them share the same
shaders. glTF and FBX describe materials this way too. _Rejected:_ a graph of
nodes that an author wires freely. It can express any surface, but each graph
becomes a shader to compile, and what a number in it means is known to its
author only.

**D7. Emission is stored as one product, in full precision.** _Rejected:_ store
colour and intensity in the cooked material too. The renderer needs only the
product, and would multiply the same two values for every point. _Rejected:_
16-bit floats. They turn an authored 9.7 into 9.703125.

**D8. Descriptors are refused, models are repaired.** _Rejected:_ refuse both.
Models from other programs often carry small errors, and one bad number would
lose the whole model. _Rejected:_ repair both. An author would not learn that
the file is wrong.

**D9. The cook, the loader and the shader system apply the same shader rules.**
_Rejected:_ a list of rules for each. A material could then cook and fail later,
in front of someone who cannot correct it.

**D10. Parameters are kept before they are drawn.** _Rejected:_ hold only what
the renderer draws. Each new shading feature would need every model to be
imported again, from files that may be gone. _Rejected:_ approximate, such as
glass as a blended surface. The approximation would stay in the content after
the renderer learned the real thing.

**D11. Two UV sets, and no more.** glTF asks for at least two, and most content
needs only those. _Rejected:_ as many as a file has. Each set makes every vertex
of every mesh larger.

**D12. Magnified, minified and mip filters are stated apart.** glTF states them
apart, too. _Rejected:_ one word for all three, such as point, linear or
trilinear. Hard texels near with smooth mips afar are common, and could not be
said.

**D13. The directions of a rotated normal map are turned back.** _Rejected:_ use
them as they are. glTF does not say what to do, and some viewers do that, but
the light would come from the wrong side.

## Limits

- **Emission** goes from 0 to 65504 in each channel, the largest value that a
  16-bit float can hold. It is a limit of what can be authored. It does not
  promise that the lit pixel, with all other light added, stays in that range.
- **Base colour and the other bounded factors** go from 0 to 1. A surface cannot
  reflect more light than it gets.
- **UV sets:** a vertex holds two. A mesh with one repeats it as the second, so
  a slot that follows the second still finds coordinates.
- **Slots** are fixed, one for each purpose. A material cannot name an image for
  a purpose that the engine does not know.
- **Drawing cost** depends on the filled slots. A material without any image
  samples nothing, and an empty slot beside filled ones costs a white pixel at
  most. The record that the GPU reads has the same size for every material.
- **Loading cost** depends on the images. The material itself is one small read
  ([reading and decoding](asset-loader.md#reading-and-decoding)).

## Reference

The record is `MaterialAssetDesc` in
[PakFormat_render.h](../../src/Oxygen/Data/PakFormat_render.h). A cooked
material is this record, then one reference for each shader stage in ascending
order, then the text that both name by its position. The bytes follow each other
without gaps. Textures are named by a slot in the
[list of references](asset-references.md), not by a row. The number of shaders
is the number of stages that the record names; no count is stored.

The header holds the hash over all of it, computed with the hash itself at zero.
Whoever stores the material adds it, and a reader refuses a material without
one.
