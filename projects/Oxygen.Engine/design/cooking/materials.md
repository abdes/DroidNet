# Cooking materials

- **Purpose:** How a material that somebody wrote, or that came with a model,
  becomes one that the game reads.
- **Status:** Partly built. Where the code departs from this page,
  [the last section of the design](#what-is-not-so-yet) says so. Some of what a
  model says has no field yet
  ([#114](https://github.com/abdes/DroidNet/issues/114)).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A material is small: some numbers, and the names of a few images. Cooking it is
quick. The care goes into meaning. Each program that writes models says the same
thing in another way, and a person who writes a material by hand leaves out what
seems obvious. The cook translates the first, completes the second, finds the
images, and writes down one clear answer to every question.

What a material can say and how its values combine is explained in
[material asset](../content/material-asset.md). How a cook runs and publishes in
general is [importing](importing/README.md). This page has only what is special
when materials are cooked.

## Why

The ship has a brass lantern, a sail and a wooden deck. The deck is written by
hand: its author wants the planks exactly so, and names three images that were
cooked before. The lantern and the sail come with the model, from a program that
the author has never seen.

The deck's author writes twelve lines and expects the rest to be sensible. If a
number is wrong, they want to hear it now, with the line, and not find a black
deck in the game.

The model's artist writes no lines at all. Their file says that the sail has a
_transparency_ map, white where the sail has holes. Another program writes the
opposite into the same place. A third states an opacity of zero for every
material that is solid. Nobody in the studio knows these habits, and nobody
should have to.

## What happens

| #   | Situation                                                    | What the author or artist sees                                                                               |
| --- | ------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------ |
| S1  | The deck is cooked with its images                           | Names the images by their paths in the project. All that was not said has a sensible value                   |
| S2  | Three things in the deck's file are wrong                    | All three are reported at once, each with its place. The old deck stays                                      |
| S3  | An image of the deck was deleted                             | A warning. The deck is cooked, and the plain value stands where the image was                                |
| S4  | An image is in a place that the cook was not given           | The cook refuses: this is a fault of the setup, and the image is not lost                                    |
| S5  | The deck's image is changed and cooked again                 | The deck shows it when the deck is cooked too. For an image of another cooked folder, the deck needs no cook |
| S6  | The lantern comes as glTF or as FBX                          | The same brass, as far as the file says the same                                                             |
| S7  | The sail has its holes in an image of their own              | They become part of the sail's colour image, and the sail is blended                                         |
| S8  | An FBX file says that a solid material is not there          | A warning. It is taken as solid                                                                              |
| S9  | A value in the model is out of range                         | A warning, and the nearest valid value, or the usual one for what is no number                               |
| S10 | The model says what no material can hold                     | A warning that names the material and what is missing                                                        |
| S11 | The studio has better brass of its own                       | States once that the model's `Brass` is replaced by it. The model's brass and its images are not cooked      |
| S12 | The studio's brass was deleted                               | A warning, and the model's own brass is cooked and used again                                                |
| S13 | A model is imported without its images                       | The materials have only their plain values                                                                   |
| S14 | A file states a mode and a domain that contradict each other | A warning that says which one is used                                                                        |

## The idea

**Whoever reads a file settles what it means. After that, all materials are
cooked in the same way.**

- A reader exists for each way of writing a material. Each knows the habits of
  its own format, and hands over one common form, the
  [material source](../../src/Oxygen/Cooker/Import/Internal/MaterialSource.h).
- What the common form cannot say is reported by the reader. Nobody after it
  could know that something was lost.
- What nobody stated is settled by one rule, the same for all, and written into
  the cooked material. The renderer finds no question left.

```mermaid
flowchart LR
  hand(["Descriptor"]) --> own["Reader"]
  gltf(["glTF"]) --> ag["glTF<br/>adapter"]
  fbx(["FBX"]) --> af["FBX<br/>adapter"]
  own --> source["Material<br/>source"]
  ag --> source
  af --> source
  source --> find["Find the<br/>images"]
  find --> settle["Settle<br/>the rest"]
  settle --> cooked[("Cooked<br/>material")]
```

## Terms

_Descriptor_, _factor_, _slot_, _sample_, _statement_ and _surface mode_ are
explained in [material asset](../content/material-asset.md#terms). This page
adds:

- **Material source**: a material in memory, in the engine's words, wherever it
  came from.
- **Repair**: change a value that a model states to one that is allowed, and
  warn.
- **Packed**: one image holds roughness in green and metalness in blue.
- **Replacement**: a material of the project that a model uses in place of one
  of its own.

## Design

### Parts

| Part                                                                                         | It decides                                             | It refuses to                                |
| -------------------------------------------------------------------------------------------- | ------------------------------------------------------ | -------------------------------------------- |
| [Reader and rules](../../src/Oxygen/Cooker/Import/Internal/MaterialSource.h)                 | What a descriptor means, and which sources are valid   | Open an image, or repair a descriptor        |
| [glTF adapter](../../src/Oxygen/Cooker/Import/Internal/gltf/GltfAdapter.h)                   | What a glTF material means                             | Cook                                         |
| [FBX adapter](../../src/Oxygen/Cooker/Import/Internal/fbx/FbxAdapter.h)                      | What an FBX material means                             | Cook                                         |
| [FBX shading models](../../src/Oxygen/Cooker/Import/Internal/fbx/FbxShadingModel.h)          | What one family of shaders means by its values         | Know another family                          |
| [Report of what is dropped](../../src/Oxygen/Cooker/Import/Internal/DroppedSourceFeatures.h) | What a file says that is not imported                  | Change the import                            |
| [Descriptor job](../../src/Oxygen/Cooker/Import/Internal/Jobs/MaterialDescriptorImportJob.h) | When a descriptor is cooked, and where the result goes | Know what the values mean                    |
| [Finder of images](../../src/Oxygen/Cooker/Import/Internal/Utils/TextureReferenceResolver.h) | Which cooked texture a name means, and how it is bound | Look for image files                         |
| [Replacements](../../src/Oxygen/Cooker/Import/Internal/ModelSettings.h)                      | Which materials of a model are not cooked              | Change the replacement                       |
| [Pipeline](../../src/Oxygen/Cooker/Import/Internal/Pipelines/MaterialPipeline.h)             | All that nobody stated                                 | Know the origin, find images, or write files |
| [Encoder](../../src/Oxygen/Data/MaterialEncoder.h)                                           | The order of the bytes                                 | Judge a value                                |

What they promise:

- **The reader** opens no image and needs no cooked folder. A tool can give it a
  text that was never saved, and gets the answer that the cook would give.
- **An adapter** hands over only sources that pass the rules. It repairs first,
  and warns.
- **The pipeline** checks the source by the same rules again, so it does not
  depend on who called it. The same source always gives the same bytes.
- **The encoder** is the only place that lays out a material. The program that
  stores the result adds the hash over it.

### Three ways to a material

| Way                                       | Who states the meaning | Its path in the project        | A wrong value |
| ----------------------------------------- | ---------------------- | ------------------------------ | ------------- |
| A descriptor, `*.omat.json`, with its job | Its author             | The one that the job states    | Is refused    |
| A material of a model                     | The adapter            | Under the model, with its name | Is repaired   |
| A replacement for a material of a model   | Its author             | Its own; nothing is cooked     |               |

There is no command for a single material, as there is for a texture. A material
needs its images cooked before it, so it comes in a manifest, where that order
can be stated.

A replacement is stated in the settings of the model, as `material_remap`: the
name of the model's material, and a reference to a material of the project. The
model is then drawn with it. What only the replaced material used is not cooked
either (S11). If the replacement does not exist, the model's own material is
still there to use (S12). The model never falls back to nothing.

### Names become images

A descriptor names each image by the path of its **cooked** texture, never by
the file of the picture. The picture may be cooked in several ways, and the
material means one of them.

The names are looked up when the material is cooked, in the indexes of the
folders that the job may read. If two of them have the image, the folder that
was named last wins, and the one that the job writes comes last of all:

| Found                                    | The material holds            | When the image changes                 |
| ---------------------------------------- | ----------------------------- | -------------------------------------- |
| In the folder that the job writes        | The row of the texture        | The material must be cooked again (S5) |
| In another cooked folder, or in a pak    | The key of the texture        | The material needs no cook             |
| Nowhere, but its folder is the job's own | Nothing, after a warning (S3) | The next cook of the material finds it |
| Its folder is not mounted                | Refused (S4)                  |                                        |

So the images come first. The manifest states that the material
[depends](importing/import-jobs.md#order-between-jobs) on their jobs. If this is
forgotten, the first cook of a new project warns that the image is missing, and
the second one finds it.

In a model nobody has to state it: the
[plan](importing/cooking-a-model.md#writing-the-plan) knows which images a
material uses. An image that cannot be cooked leaves the
[error texture](../content/material-asset.md#missing-images) in its slot,
because the artist meant an image to be there. When the author of the import
does not want images at all, the slots are empty (S13).

### What nobody stated

These are settled in the cook, once, by the same rules for every origin:

| Question                   | Stated by                                       | If nobody states it                                               |
| -------------------------- | ----------------------------------------------- | ----------------------------------------------------------------- |
| Is it opaque?              | `domain`, `alpha_mode`, or both                 | One follows the other. Neither: opaque                            |
| Is the image packed?       | `orm_policy`                                    | Yes, if one image is in both slots and is sampled in one way      |
| What does occlusion scale? | `ambient_occlusion_mode`                        | It is a multiplier. glTF always states a strength                 |
| How is a slot sampled?     | `uv_set`, `uv_transform`, `sampler` of the slot | First UV set, as it is, repeated, smooth, with mips               |
| Which shaders?             | `shaders`                                       | The engine's own. A masked material gets them with `ALPHA_TEST=1` |
| How strong does it glow?   | `emissive_intensity`                            | Not at all, whatever colour is given                              |

**Mode and domain.** They come from two traditions: a domain says where a
material is drawn, a mode how it is cut or mixed. For surfaces, they are two
words for one thing. If they contradict each other, the stronger statement wins:
a mode that says masked or blended before the domain, and a domain that says so
before a mode that says opaque (S14). A decal, a material for the user interface
or one for post-processing keeps its domain in any case, and can still be cut by
a mask.

**Packed.** Two slots have one image when their names lead to the same texture,
however they are written. `force_packed` with two different images is refused:
the author is certain, and wrong.

**Glossiness.** A descriptor with `roughness_as_glossiness` gives both the value
and the image as glossiness. The value is turned round here. The image is not,
since another material may read it plainly; the material
[states it](../content/material-asset.md#how-a-factor-and-a-sample-combine)
instead.

### From glTF

glTF describes surfaces in almost the same words as the engine, so most values
are taken as they are. These are not:

| glTF says                             | It becomes                       | Why                                                                            |
| ------------------------------------- | -------------------------------- | ------------------------------------------------------------------------------ |
| No values for metal and roughness     | Metalness 1, roughness 1         | These are the usual values of glTF. The engine's own are 0 and 1               |
| One image for metalness and roughness | The same image in both slots     | The cook then sees that it is packed                                           |
| Strength of the occlusion             | The factor, stated as a strength | An image at half strength is not an image at half brightness                   |
| Emission, and a strength for it       | Their product                    | A cooked material holds [one value](../content/material-asset.md#emission)     |
| Specular, 1 for the usual reflection  | Half of it                       | The engine's level is 0.5 for the same reflection                              |
| Image of the specular, in alpha       | The same values in red           | [Single values](../content/texture.md#what-the-numbers-mean) are always in red |
| A filter that uses no mips            | The same                         | The artist of a pixelated image asked for it                                   |
| No filter                             | Smooth, with mips                | glTF leaves the choice to the engine                                           |
| A UV set above the second             | The first set, with a warning    | [Vertices hold two](../content/material-asset.md#limits)                       |

Sheen, clearcoat, transmission, volume, index of refraction, unlit and the
transform of each image are taken as they are. What has no field is reported for
each material (S10): the colour of the specular, the roughness of the sheen, an
image for the roughness of the clearcoat, iridescence, anisotropy, dispersion
and diffuse transmission.

Some old files describe a surface by a diffuse and a specular colour, and not by
metalness. The reflection of such a material cannot be said in our words. Its
colour can: the diffuse colour is the base colour, with its image.

### From FBX

An FBX file holds the settings of the program that wrote it, and each program
has its own. [ufbx](https://github.com/ufbx/ufbx) reads them into one list of
names. The names are the same, and the meanings are not. So a material is first
sorted into a family, and the family says what its values mean:

| Family                                | Specular                                     | Transparency                                                            | Transmission              |
| ------------------------------------- | -------------------------------------------- | ----------------------------------------------------------------------- | ------------------------- |
| Classic: Lambert, Phong               | Shapes a highlight. Not imported             | A colour times a factor says how much is **missing**                    | It has none               |
| PBR, such as 3ds Max Physical, Arnold | A weight, 1 for the usual reflection: halved | Its own opacity says how much is **there**. If it has none, it is solid | Light that passes through |
| Blender                               | Blender's level, the same as ours            | Its map holds the opacity as it is, in either of two places             | As in PBR                 |

**An image replaces its value.** In FBX, the value of a setting that has an
image is only a leftover. The engine multiplies the two. So the adapter gives a
value that changes nothing: 1, or 0 for the roughness beside a glossy image.
Weights are something else: they scale the image in FBX too, and are kept.

**Holes (S7).** The engine has no slot for opacity, since the base colour has it
in alpha. The adapter says which image holds it and how to read it, and
[one texture is cooked from both](textures.md#coverage). The material becomes
blended.

- In a classic material the image is transparency, white where nothing is there,
  as the format defines it. Some programs write the opposite. The file has no
  mark that tells them apart, so the definition is followed.
- If the factor beside the image is 0, stated or by default, the image takes
  nothing away. The material is solid, and a warning gives the reason.
- Both images must be sampled alike, since they become one. Without that, or
  without an image for the colour, the opacity is reported as dropped.

**Glass that is only transparent.** A PBR material can let light pass without
bending, blurring or absorbing it. This looks the same as an opacity, and 3ds
Max itself writes it as one when it exports glTF. So it becomes one.

**Solid materials with an opacity of zero (S8).** Programs write this for
materials that are solid as often as for some that are invisible. It is taken as
solid. An image with holes still counts.

**UV sets have names.** The first mesh that wears the material decides which set
a name means: its first set, or the other one. A mesh whose sets are in another
order is reported (`mesh.uv_set_conflict`), because a material cannot follow a
different set for each mesh.

**The transform of an image** is a matrix, and FBX counts V upwards. The import
turns V round in the vertices, so it turns the matrix round as well and takes it
apart into scale, rotation and offset. If the matrix also slants the image, a
warning says so and the nearest upright form is used.

Every other image that a material of the file has, and that no slot reads, is
reported by name.

### Repairing a model

| What the model states              | It becomes        |
| ---------------------------------- | ----------------- |
| A value that is no number          | The usual value   |
| Emission below 0 or above 65,504   | The nearest limit |
| A factor outside its range         | The nearest limit |
| A UV set that vertices do not have | The first set     |

Each repair is reported, with the name of the material and of the value (S9). A
descriptor is never repaired:
[its author is there](../content/material-asset.md#refusing-and-repairing).

### When something is wrong

| What                                         | In a descriptor                   | In a model                               |
| -------------------------------------------- | --------------------------------- | ---------------------------------------- |
| A word or a value that does not exist        | Refused, all faults at once (S2)  | Repaired, or reported as dropped         |
| Values that are possible alone, not together | Refused, all faults at once       | Does not occur                           |
| An image is missing                          | A warning, and an empty slot (S3) | A warning, and the error texture         |
| An image that the slot cannot use            | Refused                           | Does not occur: its use decides its cook |
| A place that is not mounted                  | Refused (S4)                      | Refused, for a replacement               |
| The material cannot be stored                | The job fails                     | The import fails                         |

A fault is reported with its place in the file, also when the schema cannot
express the rule. The schema looks first. If it finds something, the other rules
are not tried, because they would only repeat it in other words.

An image fits a slot if it is a flat picture, and if a slot for data does not
get an image that is stored as a colour. The texture itself says both, so this
is a check and not a guess.

### Walk through: the deck

```mermaid
sequenceDiagram
  participant finder as Finder
  participant job as Job
  participant pipeline as Pipeline
  Note over job: 1. Reads the file
  job->>finder: 2. "../Textures/Planks.otex"
  finder-->>job: Row 7
  Note over job: The same for<br/>the other slots
  job->>pipeline: 3. Material source
  Note over pipeline: 4. Settles the rest
  pipeline-->>job: Bytes and references
  Note over job: 5. Emits both<br/>and publishes
```

1. The job reads `Deck.omat.json` and checks it. The author gave a base colour,
   normals, and one image `PlanksOrm` for roughness and metalness.
2. The jobs of the images ran before. The finder looks into the index of the
   folder and finds each of them. They are in the same folder, so the deck will
   hold their rows.
3. The job hands the source to the pipeline. From here on, nobody knows that it
   was written by hand.
4. One image is in both slots and is sampled alike: packed. No mode is stated:
   opaque. No shaders: the engine's own. The emission is black.
5. The descriptor and [its references](../content/asset-references.md) are
   stored as one record, and the deck is published (S1).

**When it fails (S2).** The author wrote `"roughness": 2`, `"metalness": -1` and
`"uv_set": 2`. Step 1 finds all three. Each error has its place, such as
`/parameters/roughness`. The job ends there, no image was looked up, and the
game still has the old deck.

**When an image is gone (S3).** Someone deleted the image of the normals. Step 2
does not find it, and warns with the name that was written, the path that it
means and the place where it was looked for. The slot is empty, and the deck is
flat but otherwise complete.

### What is not so yet

The code departs from this design in these places:

- **The packed image is recognised by how its name is written.** `Orm.otex` in
  one slot and `./Orm.otex` in the other are the same texture, but the material
  does not state that it is packed. Metalness and roughness are then read from
  the wrong channel, without a warning
  ([#207](https://github.com/abdes/DroidNet/issues/207)).
- **An image is not checked against its slot.** A cube as the base colour, or a
  colour image as normals, is cooked without a word
  ([#208](https://github.com/abdes/DroidNet/issues/208)).
- **A glTF material with diffuse and specular colours turns white.** The warning
  does not say that the colour and its image are lost
  ([#209](https://github.com/abdes/DroidNet/issues/209)).
- **Faults that the schema does not find have no place in the file.** In a list
  of shaders, nobody learns which one is meant
  ([#210](https://github.com/abdes/DroidNet/issues/210)).
- **A descriptor can state a `shader_hash`** that nothing checks and no author
  can know ([#211](https://github.com/abdes/DroidNet/issues/211)).
- **`force_packed` with a missing image** refuses the material
  ([#153](https://github.com/abdes/DroidNet/issues/153)).
- **Most factors of a model are brought into range silently**, and the thickness
  of glass, which has no upper limit, is cut to 1
  ([#154](https://github.com/abdes/DroidNet/issues/154)).
- **An FBX image that is tiled differently for metalness and roughness** gets
  one tiling ([#155](https://github.com/abdes/DroidNet/issues/155)).
- **A grid whose fade ends before it starts** is refused, though its schema says
  that it does not fade ([#157](https://github.com/abdes/DroidNet/issues/157)).

## Decisions

| #   | Decision                                                  | Why                                                                                          | Rejected                                                                                                                  |
| --- | --------------------------------------------------------- | -------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| D1  | One common form for all origins                           | The rules and the bytes exist once, so the same brass stays the same brass                   | A cook for each format. Each would settle the open questions in its own way                                               |
| D2  | Materials come in a manifest only                         | Their images must be cooked first, and only a manifest can say so                            | A command like the one for textures. It would work only for who remembers the order                                       |
| D3  | A descriptor names cooked textures, not pictures          | One picture can be cooked for two uses, and the material means one                           | Name the picture, and let the material cook it. Two materials could ask for two ways, and settings would be in both files |
| D4  | A missing image does not stop the material                | The rest of the surface is worth seeing                                                      | Refuse. One deleted image would take down every material that uses it, and all geometry that wears them                   |
| D5  | A replaced material is not cooked                         | It is work for something that nobody can see                                                 | Cook it anyway, and change the geometry later                                                                             |
| D6  | In FBX, an image replaces its value                       | Exporters write stale values beside images. Multiplying them would darken surfaces at random | Multiply, as some shaders do. The file does not say which                                                                 |
| D7  | Families of FBX shaders, each with its own meaning        | The same name means different things, and a new program adds one family                      | One mapping with exceptions. Each new exception would touch all others                                                    |
| D8  | The definition decides what an FBX transparency map means | Nothing in the file marks those that are written the other way round                         | Guess from the program or the pixels. Correct files would come out wrong                                                  |
| D9  | An opacity of 0 is taken as solid                         | An invisible model is the worse mistake: nobody sees that something is there to correct      | Believe it                                                                                                                |
| D10 | Classic FBX highlights are not imported                   | They describe how a highlight looks, not how much a surface reflects                         | Convert them. The result would depend on the light in which the artist looked                                             |
| D11 | A material follows the UV sets of the first mesh          | A material is shared, and the choice must be one                                             | Keep names in the material. Nothing else in the engine could look them up                                                 |
| D12 | A UV set above the second becomes the first               | The texture is still there, and the warning says why it lies wrongly                         | Put the third set in place of the second. Other images would then read what they did not ask for                          |

## Limits

- **Very little work.** Settling and storing one material takes less than a
  tenth of a millisecond, so nearly all the time goes into images and files. Two
  are cooked at a time by default, and 64 can wait. The
  [concurrency](importing/import-jobs.md) of the import can change both.
- **One shader for each stage**, of the 14 stages that the format knows.
- **Text has no limit of length** and is never cut.

## Reference

The
[schema](../../src/Oxygen/Cooker/Import/Schemas/oxygen.material-descriptor.schema.json)
has every field of a descriptor with its range. The deck, in the folder
`Materials`:

```json
{
  "parameters": { "metalness": 1.0, "roughness": 0.9 },
  "textures": {
    "base_color": { "virtual_path": "../Textures/Planks.otex" },
    "normal": { "virtual_path": "../Textures/PlanksNormal.otex" },
    "metallic": { "virtual_path": "../Textures/PlanksOrm.otex" },
    "roughness": { "virtual_path": "../Textures/PlanksOrm.otex" }
  }
}
```

Its job in the manifest:

```json
{
  "id": "deck",
  "type": "material-descriptor",
  "source": "/Content/Materials/Deck.omat.json",
  "virtual_path": "/Content/Materials/Deck.omat",
  "depends_on": ["planks", "planks-normal", "planks-orm"]
}
```

A name in the same mount is relative to the descriptor; one in another mount
begins with the mount
([how a reference is read](../content/portable-references/reference-resolution.md)).

`parameters`, and what each has when it is not stated:

| Field                                       | Usual value  | Remark                                                       |
| ------------------------------------------- | ------------ | ------------------------------------------------------------ |
| `base_color`                                | White, solid | Four values. The last is the opacity                         |
| `metalness`                                 | 0            | An image of metalness needs 1 to show in full                |
| `roughness`                                 | 1            |                                                              |
| `roughness_as_glossiness`                   | No           | The value and the image of the roughness hold glossiness     |
| `normal_scale`                              | 1            |                                                              |
| `ambient_occlusion`                         | 1            |                                                              |
| `emissive_color`, `emissive_intensity`      | White, 0     | Up to 65,504                                                 |
| `alpha_cutoff`                              | 0.5          | Counts for masked materials only. 0 keeps every point        |
| `ior`                                       | 1.5          | At least 1                                                   |
| `specular_factor`                           | 0.5          | [The level](../content/material-asset.md#kept-but-not-drawn) |
| `sheen_color_factor`                        | Black        |                                                              |
| `clearcoat_factor`, `clearcoat_roughness`   | 0, 0         |                                                              |
| `transmission_factor`, `thickness_factor`   | 0, 0         |                                                              |
| `attenuation_color`, `attenuation_distance` | White, 0     |                                                              |
| `double_sided`, `unlit`                     | No, no       |                                                              |

The slots under `textures` are `base_color`, `normal`, `metallic`, `roughness`,
`ambient_occlusion`, `emissive`, `specular`, `sheen_color`, `clearcoat`,
`clearcoat_normal`, `transmission` and `thickness`.
