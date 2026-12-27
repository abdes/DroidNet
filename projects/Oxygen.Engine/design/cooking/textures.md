# Cooking textures

- **Purpose:** How an image becomes a texture: what an author states, what
  follows from it, and what happens to the pixels.
- **Status:** Partly built. BC7 is the only compression, and coverage in alpha
  is not kept in small mips
  ([#87](https://github.com/abdes/DroidNet/issues/87)). A bump map does not
  become a normal map yet
  ([#117](https://github.com/abdes/DroidNet/issues/117)). Where the code departs
  from this page, [the last section of the design](#what-is-not-so-yet) says so.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

Artists make images for people to look at. A game needs them smaller, in many
sizes, and in a form that a graphics card reads. How to get there depends on
what the image means: a photo of planks and a map of directions are both three
numbers per pixel, and what is right for one ruins the other. So the author says
what the image is, and the cook knows the rest.

What comes out is explained in [texture](../content/texture.md). How a cook runs
and publishes in general is [importing](importing/README.md). This page has only
what is special when images are cooked.

## Why

The ship needs forty images. For its planks, the artist painted a colour, made a
normal map in another program, and packed roughness and metalness into a third
file. For the harbour, there is a photo of the whole sky, taken in one turn.

Each needs other care. Shades of brown must be averaged as light, or the planks
turn darker with every smaller size. Directions must be averaged and then made
to the right length again, or the wood looks polished from afar. Roughness must
not be treated as a colour at all. The sky must be cut into the six sides of a
cube, and it holds a sun that is thousands of times brighter than the water.

Nobody should have to know all this forty times. And who does know it must be
able to say it for the one image where the usual way is wrong.

## What happens

| #   | Situation                                                        | What the author does and sees                                                                                    |
| --- | ---------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------- |
| S1  | The colour of the planks is cooked                               | Says `albedo`. Nothing else is needed                                                                            |
| S2  | A normal map comes from a program that points green up           | Says `flip_normal_green`. In a glTF model this is known, and nothing is said                                     |
| S3  | The planks look blurred from afar                                | Chooses a sharper filter for this image. The rest stays as it was                                                |
| S4  | The images of a bought model are 8,192 pixels wide               | Sets a largest size for the whole model. Each larger image is halved until it fits                               |
| S5  | The sky is one photo, or six files, or one image with six fields | Says which it is. All three become the same cube                                                                 |
| S6  | The sun in the sky is brighter than the format can hold          | A warning says how many values were cut, and how bright the brightest was                                        |
| S7  | A bright image is cooked for a format that ends at white         | It is toned down like a photo. Who wants an error instead, or the full range, can say so                         |
| S8  | A sky of six files lacks one                                     | The cook refuses. The old sky is still there                                                                     |
| S9  | An image of a model is damaged or missing                        | A warning. The ship is imported, with the [error texture](../content/asset-references.md#absent-white-and-error) |
| S10 | A leaf has its shape in another file than its colour             | In an FBX model the two are put together. If they differ in size, a warning, and the leaf keeps its own alpha    |
| S11 | The same image is used as a colour and as a mask                 | Two textures, because each needs other care                                                                      |
| S12 | An import is cancelled while a large image is compressed         | It stops within the image. Nothing is written                                                                    |

## The idea

**The author says what the image means. How it is filtered and stored follows
from that.**

- Every setting has a value that follows from the meaning. An author states only
  what departs from it.
- The settings say what the picture _is_, never which steps to take. So a better
  filter or a new format changes the cook, and no file of an author.
- There is one way through the cook. A single image, a sky and an image inside a
  model differ in how they come in, not in what happens to them.

```mermaid
flowchart LR
  image(["Image files"]) --> decode["Decode"]
  decode --> build["Put<br/>together"]
  build --> care["Care by<br/>meaning"]
  care --> mips["Make<br/>mips"]
  mips --> store["Store<br/>format"]
  store --> texture[("Texture")]
  meaning(["What it<br/>means"]) --> care
  meaning --> mips
  meaning --> store
```

## Terms

_Mip_, _layer_, _subresource_, _sRGB_ and _linear_ are explained in
[texture](../content/texture.md#terms). This page adds:

- **Meaning**: what the numbers of an image stand for: a colour, a direction, a
  roughness. Files and commands call it the _intent_.
- **Preset**: a name for a meaning together with the settings that usually go
  with it.
- **Bright image**: one that holds light beyond white, as floating point
  numbers. Files and commands call it _HDR_.
- **Tone mapping**: pressing a bright image into the range up to white, as film
  does.
- **Panorama**: an image of everything around a point, twice as wide as high.
- **Coverage**: how much of a pixel is there, between nothing and all. A texture
  holds it in its alpha.

## Design

### Parts

| Part                                                                                            | It decides                                          | It refuses to                 |
| ----------------------------------------------------------------------------------------------- | --------------------------------------------------- | ----------------------------- |
| [Settings](../../src/Oxygen/Cooker/Import/Internal/Utils/ImportSettingsUtils.cpp)               | What the words of an author mean, and what follows  | Open an image                 |
| [Presets](../../src/Oxygen/Cooker/Import/TextureImportPresets.h)                                | What usually goes with a meaning                    | Overrule the author           |
| [Job](../../src/Oxygen/Cooker/Import/Internal/Jobs/TextureImportJob.h) for a texture of its own | Which files make up the texture                     | Change pixels                 |
| [Model textures](../../src/Oxygen/Cooker/Import/Internal/ModelTextureSource.h)                  | What an image of a model means, from its use        | Know the format of the model  |
| [Pipeline](../../src/Oxygen/Cooker/Import/Internal/Pipelines/TexturePipeline.h)                 | When an image is cooked, and what a failure becomes | Write files, or choose a row  |
| [Decoder](../../src/Oxygen/Cooker/Import/Internal/ImageDecode.h)                                | What the bytes of a file show                       | Reduce their precision        |
| [Assembly](../../src/Oxygen/Cooker/Import/TextureSourceAssembly.h)                              | Whether several images make one texture             | Fill a gap, or resize a part  |
| [Cook](../../src/Oxygen/Cooker/Import/Internal/TextureCooker.h)                                 | The order of the steps, and each pixel              | Know where an image came from |
| [Emitter](../../src/Oxygen/Cooker/Import/Internal/Emitters/TextureEmitter.h)                    | The row, and whether the texture is there already   | Look at pixels                |

What they promise:

- **The cook** returns a complete texture or one reason why not. The same image
  and settings give a texture that looks the same. It reads no file and writes
  none, so a program can also call it for an image that it made itself.
- **The pipeline** runs decoding and cooking on the thread pool. While one image
  is compressed, the import goes on with others. It listens to a cancellation
  within an image (S12).
- **The emitter** stores equal textures once. It is the only part that knows
  rows.

### Three ways in

| Way                                         | The meaning comes from        | Settings are in                           |
| ------------------------------------------- | ----------------------------- | ----------------------------------------- |
| A job of kind `texture`, or the command     | The author                    | The manifest, or the command              |
| A job of kind `texture-descriptor`          | The author                    | A file beside the image, `*.texture.json` |
| An import of a [model](importing/README.md) | What its materials do with it | The settings of the model's import        |

The first is for trying something. The second is for a project: the file is kept
with the image, so the texture can be cooked again years later by someone who
was not there. What it states goes before what the manifest states.

In a model, nobody has to say anything. The material uses the image as base
colour, so it is a colour. Settings for the whole import apply to all its
images. `texture_overrides` names single ones, by the name that the texture has
in the project. They can state another meaning, but then for that image only: a
meaning stated for all would treat the normal maps as colours too.

An image that is used in two ways becomes two textures (S11), with the use in
their names: `Paint.base_color` and `Paint.normal`.

### What follows from the meaning

| Preset      | Numbers are | Stored as          | Special care                                    |
| ----------- | ----------- | ------------------ | ----------------------------------------------- |
| `albedo`    | sRGB        | BC7, sRGB          | Averaged as light                               |
| `emissive`  | sRGB        | BC7, sRGB          | Averaged as light                               |
| `ui`        | sRGB        | BC7, sRGB          | Averaged as light, with the sharpest filter     |
| `normal`    | Linear      | BC7                | Directions keep their length in the mips        |
| `roughness` | Linear      | BC7                |                                                 |
| `metallic`  | Linear      | BC7                |                                                 |
| `ao`        | Linear      | BC7                |                                                 |
| `orm`       | Linear      | BC7                | Occlusion, roughness and metalness in one image |
| `data`      | Linear      | RGBA, 8 bits       | Nothing is lost to compression                  |
| `height`    | Linear      | R, 16 bits         | 8 bits would show as steps                      |
| `hdr-env`   | Linear      | RGBA, 16-bit float | A cube. Light cannot be negative                |
| `hdr-probe` | Linear      | RGBA, 16-bit float | Light cannot be negative                        |

An image whose meaning is not stated is cooked as a colour. The cook never
guesses: neither a name nor the pixels say for certain what an image is.

All presets make all mips. The meaning `opacity` has no preset; it is stored
like roughness.

Settings are applied in this order, and the later one wins: the usual values,
the preset, what the author states. A setting that contradicts the others is
refused, and not dropped. A quality of BC7 for a format without compression is
an example.

### What can be read

The decoder looks at the first bytes of a file, not at its name.

| File                            | Becomes                                           |
| ------------------------------- | ------------------------------------------------- |
| PNG, JPEG, BMP, TGA, PSD, PNM   | 8 bits. A PNG, PSD or PNM with 16 bits keeps them |
| WebP, not moving                | 8 bits                                            |
| KTX2, compressed with Basis     | 8 bits, from its largest size                     |
| DDS with BC1 to BC5, or 32 bits | 8 bits, from its largest size                     |
| OpenEXR, Radiance               | Bright, 32-bit float                              |

**An image is bright if its file holds floating point numbers.** Neither its
name nor the wanted format decides that. An image with 16 bits per channel is
precise, not bright, and is never toned down.

A file that is compressed already is unpacked first. Its smaller sizes are not
used, because they were filtered by rules that nobody here knows.

### Several files, one texture

| Wanted                  | How the author says it                                     |
| ----------------------- | ---------------------------------------------------------- |
| Sky, six files          | Names one of them. The other five are found by their names |
| Sky, six fields         | `cube_layout`: a strip or a cross, or `auto`               |
| Sky, one panorama       | `equirect_to_cube`, and the width of a side                |
| Array, volume, own mips | `sources`: each file with its layer, mip or slice          |

The names of the six files end in `_px _nx _py _ny _pz _nz`, in `_posx _negx …`,
or in `_right _left _top _bottom _front _back`.

With `sources`, the list is the whole texture. It must fill every place up to
the largest that it names, and each only once. All images have one format, and
the size that their mip asks for. A gap is refused (S8), because the author
would otherwise find it in the game, as a black field in the sky.

**The six sides are turned by the cook.** Programs that make skies draw the
sides for a cube that is seen from the other hand. Taken as they are, writing in
the sky would be mirrored. So each side is mirrored, and the left and the right
one change places. After that, the cube follows
[the one convention](../content/texture.md#sides-of-a-cube). A panorama has its
centre in front, and its right half lies to the right of who looks there.

### The order of the steps

1. **Decode and put together**, with the precision of the files.
2. **Room to work.** Grey becomes red, green and blue. 16 bits become floating
   point, so that no step rounds them.
3. **Largest size.** An image that is too large is halved until its longer side
   fits. This comes early, so that all later work is done on fewer pixels.
4. **Tone mapping**, if the image is bright and the format is not. First the
   exposure is applied, then the curve of the ACES film.
5. **Green and red.** Green is turned round if it points up. If a single value
   lies in another channel, it is moved to red: glTF has its specular in alpha.
6. **Mips.** Each is made from the one above. Colours are averaged as light.
7. **sRGB or linear**, as the format wants it. The author's numbers are
   converted to light at most once, and back at most once. If nothing has to be
   averaged and both sides are the same, they are not touched at all.
8. **Format.** Here, and only here, precision is lost.
9. **Pack and hash.** The order and the space between the parts are
   [the ones of the format](../content/texture.md#payload).

Tone mapping comes before the mips on purpose. A single point of sun would
otherwise light up its whole neighbourhood in every smaller size.

### Making mips

| Filter    | Looks                                        | Used for              |
| --------- | -------------------------------------------- | --------------------- |
| `box`     | Even, the fastest                            | The presets           |
| `kaiser`  | Sharper                                      | Images seen from afar |
| `lanczos` | The sharpest, with faint rings at hard edges | Letters, `ui`         |

A normal map always uses `box`: rings would be false bumps. After averaging,
each direction is brought to length one again. An author can turn this off.

### Bright images

| `handling`       | A bright image for a format that ends at white       |
| ---------------- | ---------------------------------------------------- |
| `tonemap`, usual | Is toned down (S7)                                   |
| `keep`           | Is stored bright, whatever format was asked for      |
| `error`          | Is refused, unless `bake_hdr` says that it is wanted |

The sky presets use `keep`. In a model, a bright image stays bright although its
use asks for BC7: the artist gave it that range for a reason.

The usual format for a sky has 16 bits per channel and ends at 65,504. The sun
can be brighter. Such a value becomes 65,504, one that is no number becomes 0,
and light below 0 becomes 0. The import succeeds with a warning that says how
many there were (S6). Who needs them stores 32 bits.

### Coverage

A texture has its coverage in alpha. Some models have it in a file of its own.
An FBX material names one image for the colour and one for the opacity, or even
for the transparency, which is the opposite. The cook makes one texture of the
two: the colour from the first, the alpha from the second, turned round if it
was transparency (S10).

The second image is a help, not a need. If it is missing, damaged or of another
size, a warning says so, and the colour keeps the alpha that it had.

### When something is wrong

| What                                        | In a job for one texture | In a model                                     |
| ------------------------------------------- | ------------------------ | ---------------------------------------------- |
| A setting is unknown, or contradicts others | Refused before reading   | Refused before reading                         |
| A file is missing                           | Refused                  | Looked for near the model, then a warning (S9) |
| A file cannot be decoded, or does not fit   | Refused                  | A warning (S9)                                 |
| A file is larger than the import may read   | Refused                  | A warning (S9)                                 |

A texture that is cooked by itself has an author who sees the message, so
nothing takes its place, and the texture from the last cook stays. In a model
the image is one of forty, and the ship is worth having without it. This is the
[rule of all model imports](importing/cooking-a-model.md).

### Walk through: a sky from six files

The author names `Harbour_px.hdr` and says `hdr-env`.

1. The settings give the preset: a cube, bright, 16-bit float.
2. The job sees a cube and no other files. It looks for `Harbour_nx.hdr` and the
   other four beside the first, finds them, and reads all six.
3. The pipeline hands them to the thread pool. Each is decoded. The assembly
   checks that they are square and of one size, turns them and puts them
   together.
4. The cook leaves them bright, makes the mips of each side, and narrows the
   numbers to 16 bits. The sun has 90,000 at its centre. Eleven values are cut,
   and are counted.
5. The emitter stores the texture. The descriptor `Harbour.otex` names its row.
   The author gets the sky and one warning.

**When it fails (S8).** `Harbour_ny.hdr` was never exported. Step 2 finds no
complete set of names, and the job ends there, with
`texture.cubemap_faces_missing`. Nothing was written, so the harbour still has
its old sky.

### What is not so yet

The code departs from this design in these places:

- **A bright image under a preset for colours** is taken for sRGB, and all its
  numbers change. Floating point images hold light and must be read as linear,
  unless the author states otherwise
  ([#195](https://github.com/abdes/DroidNet/issues/195)).
- **Tone mapping rounds to 8 bits before the change to sRGB**, so dark shades
  are lost ([#196](https://github.com/abdes/DroidNet/issues/196)).
- **A panorama in sRGB** is averaged as it is, not as light
  ([#197](https://github.com/abdes/DroidNet/issues/197)).
- **The usual filter is not one filter:** `box` with a preset, `kaiser` with the
  same meaning without one
  ([#201](https://github.com/abdes/DroidNet/issues/201)).
- **What the renderer cannot show** is cooked without a warning: volumes, arrays
  of cubes, sides above 16,384 pixels, and BC7 with a side that is no multiple
  of 4, which only some cards accept
  ([#198](https://github.com/abdes/DroidNet/issues/198)).
- **Settings that get lost:** a largest number of mips above 255 starts again
  from 0, and `cubemap: false` does not undo a preset for a sky. The command
  drops a `--source` that it cannot read, and any with a drive letter
  ([#199](https://github.com/abdes/DroidNet/issues/199)).
- **The descriptor file cannot state a largest size**, though a manifest can
  ([#202](https://github.com/abdes/DroidNet/issues/202)).
- **The `batch` command does not show the warnings** of a job that succeeds, so
  nobody hears that a sun was cut (S6). They are only in the report
  ([#200](https://github.com/abdes/DroidNet/issues/200)).
- **`force_rgba` changes nothing**, since every image is worked on in RGBA
  ([#203](https://github.com/abdes/DroidNet/issues/203)).

## Decisions

| #   | Decision                                              | Why                                                                                | Rejected                                                                                                                                    |
| --- | ----------------------------------------------------- | ---------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | The author states the meaning, not the steps          | Forty images need one word each. The steps can improve without touching any file   | A list of steps in the author's file. It would be exact, and wrong as soon as one step is forgotten                                         |
| D2  | The meaning is stated, not read from the file         | A PNG says little about its colours, and often the wrong thing                     | Trust the colour profile of the file                                                                                                        |
| D3  | Colours are averaged as light, always                 | It is what the eye would see from afar                                             | A setting for it. There was one, `mip_filter_space`; it was removed with the maintainer's consent, because only one of its values was right |
| D4  | Bright is what the file holds                         | A dark photo in OpenEXR has the full range, and a 16-bit PNG has not               | The ending of the file name, or the wanted format. Both called precise images bright and toned them down                                    |
| D5  | A bright image is toned down when the format needs it | An author who tries an image wants to see it                                       | Refuse by default. It is there for who wants it                                                                                             |
| D6  | One assembler for all that has several files          | A sky, an array and own mips have the same rules: no gap, nothing twice, sizes fit | One for each shape. Each would forget another rule                                                                                          |
| D7  | One cook for single images and for models             | An image looks the same wherever it came from                                      | An importer for each format cooks its own images                                                                                            |
| D8  | Largest size by halving only                          | It uses the filter of the mips, and the sides stay easy to halve                   | Resize to the exact number. The image would be filtered twice                                                                               |
| D9  | The packing is chosen by the cook, not by the meaning | It depends on the card, and never on the picture                                   | Make it part of a preset                                                                                                                    |
| D10 | A texture of its own fails, one in a model warns      | In the first case it is the only result, in the second it is one of forty          | The same for both: either a ship is lost for one image, or a wrong sky is published in silence                                              |

## Limits

- **An image is held whole in memory** while it is cooked, and must stay below 4
  GiB there. A sky with sides of 4,096 pixels takes 1.5 GiB as floating point.
  The number of images cooked at once is set with the
  [concurrency](importing/import-jobs.md) of the import.
- **Compression takes most of the time.** `bc7_quality` trades it for quality:
  `fast` while working, `high` for a release.
- **BC7 is the only compression.** A sky stays uncompressed.

## Reference

The fields of a texture's own file are in its
[schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.texture-descriptor.schema.json),
those of a job in the
[manifest schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.import-manifest.schema.json).
The command explains its options with `texture --help`. A file for the colour of
the planks:

```json
{
  "source": "Planks.png",
  "preset": "albedo",
  "mips": { "filter": "kaiser" },
  "output": { "bc7_quality": "high" }
}
```

The paths in it are virtual paths, or relative to the file, and stay
[in its mount](../content/portable-references/reference-resolution.md). The file
states no path for its result; the job does.

Formats that can be asked for: `r8`, `rg8`, `r16`, `rg16`, `rgba8`,
`rgba8_srgb`, `rgba16`, `bc7`, `bc7_srgb`, `rgba16f` and `rgba32f`. In a model,
`output_format` is for its colours and `data_format` for everything else. For
one texture, `output_format` is enough.
