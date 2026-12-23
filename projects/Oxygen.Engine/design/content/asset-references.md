# Asset references

- **Purpose:** How a cooked asset lists what it refers to, and why.
- **Status:** Built.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Reference](#reference)

A cooked asset has a list beside it that names all it refers to: images,
buffers, scripts and other assets. Where the asset would need the position of an
image or a buffer in a table, it holds the position in its own list instead. So
a pak can be built, and all its tables numbered again, without a single change
in the assets, and by a program that does not understand them. The list also
tells tools and the loader what an asset needs before anyone decodes it. The
cooker writes the list. Whoever decodes the asset checks that the list is
exactly right.

## Why

A crate is made of wood. The wood has a colour image, which belongs to the game,
and an image of its grain, which comes from a library of woods that several
games share.

The game cooks to a folder where the colour is row 7 of the texture table. Then
a pak is built from it. The pak takes only the images that are used, and the
colour becomes row 2. If the wood says "row 7", the crate now shows a brick
wall. To correct it, the program that builds the pak would have to know where in
a material each number is, and in a geometry, a script and a scene. Each new
field would be a new way to forget one.

The grain has no row at all: it is in a file that the game does not own. And
before the pak ships, somebody must know that the wood needs that library.

In scope: what the list holds, who writes it, who checks it, and what each kind
of reference means. Out of scope, and who owns it:

| Subject                                        | Owner                                                                                              |
| ---------------------------------------------- | -------------------------------------------------------------------------------------------------- |
| How an author writes a reference               | [Virtual paths](virtual-paths.md#references), [portable references](portable-references/README.md) |
| Which source wins for a key                    | [Patch resolution](patch-resolution.md)                                                            |
| Loading, and what is shown for a missing image | [Asset loader](asset-loader.md#dependencies)                                                       |
| Where the lists are in a file                  | [Pak format](pak-format.md#references-of-an-asset)                                                 |
| How records are laid out                       | [Binary packing](binary-packing.md)                                                                |
| How a pak and its patches are planned          | [PakTool](../../src/Oxygen/Cooker/Docs/Pak/paktool.md#producer-and-packaging-boundary)             |

## What happens

| #   | Situation                                | What the person does and sees                                                        |
| --- | ---------------------------------------- | ------------------------------------------------------------------------------------ |
| S1  | The game's folder becomes a pak          | The crate looks the same; its assets were copied as they were                        |
| S2  | Two images have equal content            | The pak holds one; both materials look as before                                     |
| S3  | The wood uses the grain of the library   | Nothing is copied; the grain is found when the wood loads                            |
| S4  | The library ships a better grain         | The next load shows it; the game is not built again                                  |
| S5  | The wood has no roughness image          | The author's number is used, and nothing is reported                                 |
| S6  | An image of a model cannot be imported   | A warning, and the error pattern until a new import succeeds                         |
| S7  | An author asks what a cooked folder uses | The Inspector lists it without reading images or buffers                             |
| S8  | The pak is built without the library     | The build fails and names the wood and the missing key                               |
| S9  | The player has no library                | The pak is refused and says what it needs; a loose folder is mounted, with a warning |
| S10 | The author deletes the wood of a crate   | The build of the pak fails and names both                                            |
| S11 | Two images of the wood change places     | A patch contains the wood, although its own bytes are the same                       |
| S12 | The list and the asset disagree          | The asset is refused, at the cook or at the load; cooking again repairs damage       |

## The idea

**What moves is in the list; what never moves is in the asset.**

A row in a table moves each time a table is built, so an asset never holds one.
It holds a _slot_, its own position in its own list, and the list holds the row.
A key never moves, because it comes from the path of the asset that it names. So
the crate holds the key of the wood, and the list repeats it.

What follows:

- Building a pak rewrites lists. All lists have one form, so one small piece of
  code does it for every type of asset, also for a type that is added later.
- The bytes of the asset stay the same, and with them its hash. A cooked asset
  is checked against the same hash in a folder, in a pak and in a patch.
- What an asset needs can be read without knowing its type.
- An image can come from another source without a change in the asset: the slot
  is the same, only its entry in the list is of another kind.

```mermaid
flowchart LR
  wood["Wood"] -->|slot 0| own["List: own<br/>texture, row 7"]
  wood -->|slot 1| other["List: texture<br/>of a key"]
  own --> table[("The game's<br/>texture table")]
  other --> library[("The library")]
```

Unreal separates the same two things. A reference in one of its cooked packages
is a pair of small indices into the package's own lists of imports, and a
summary at its start says where the import and dependency tables are
(`FPackageImportReference` and `FZenPackageSummary` in UE 5.7,
`CoreUObject/Public/Serialization/AsyncLoading2.h`). Oxygen takes that
separation, and nothing of the object model or the export scheduler behind it.

## Terms

- **Descriptor**: the bytes of a cooked asset.
- **Resource**: bulk data in a table of its source: a texture, a buffer, the
  data of a script, or data for the physics backend. Its position there is its
  **row**.
- **Source**: a pak or a loose cooked folder.
- **Key**: the stable name of an asset, computed from its virtual path. A
  texture has one too, computed in the same way.
- **List**: the references of one asset, in two parts: bindings and keys.
- **Binding**: an entry that leads to a resource. Its position in the list is
  its **slot**, and that is what the descriptor holds.

## Design

### Parts

| Part                                                                              | Module  | It decides                              | It refuses to                      |
| --------------------------------------------------------------------------------- | ------- | --------------------------------------- | ---------------------------------- |
| [List](../../src/Oxygen/Data/AssetReferences.h)                                   | Data    | What a well-formed list is              | Say whether a target exists        |
| [List builder](../../src/Oxygen/Cooker/Import/Internal/AssetReferenceBuilder.h)   | Cooker  | Which slot a resource gets              | Give one key two types             |
| [Decoder](../../src/Oxygen/Content/LoaderContext.h), for each type                | Content | Whether the list fits the descriptor    | Decode an asset with a wrong list  |
| [Pak planner](../../src/Oxygen/Cooker/Pak/PakPlanBuilder.cpp)                     | Cooker  | The new rows, and whether targets exist | Look for references in descriptors |
| [Loader](../../src/Oxygen/Content/AssetLoader.h)                                  | Content | What a slot or key leads to             | Load what is only a link           |
| [Dependency report](../../src/Oxygen/Cooker/Tools/Inspector/DependencyReport.cpp) | Cooker  | How the list is shown                   | Read a resource                    |

### The kinds of references

There are five, because there are five answers to "what must be done with it".

| Kind                      | The list holds                     | Example                        |
| ------------------------- | ---------------------------------- | ------------------------------ |
| Own resource              | A row of the asset's own source    | The colour of the wood         |
| Texture of another source | The key of the texture             | The grain of the wood          |
| Asset                     | Its key, and the type it must have | The wood, for the crate        |
| Physics data              | The key that its row records       | The hull of a rock             |
| Link                      | A key, and a type when it is known | The scene of a physics sidecar |

| Kind                      | The pak planner                                 | The loader                                              |
| ------------------------- | ----------------------------------------------- | ------------------------------------------------------- |
| Own resource              | Packs it, writes its new row                    | Loads it; a texture is optional                         |
| Texture of another source | Packs it if an input holds it, else requires it | Finds it in the mounts, else shows the error            |
| Asset                     | Requires that it exists, with that type         | Loads it, with [exceptions](#followed-or-only-reported) |
| Physics data              | Packs it; an input must hold it                 | Finds it in the mounts                                  |
| Link                      | Nothing                                         | Nothing                                                 |

A tool shows all five, each with its kind. An asset or a texture that is found
in a pak given as a dependency is not copied. It becomes a
[requirement](portable-references/README.md#r10-pak-dependencies-are-what-a-pak-uses)
of the new pak, which is checked again at the mount.

### Followed, or only reported

Most references are followed: the target is needed, so it is loaded, and it must
not be missing. Two groups differ.

**A link is never followed.** It says what the asset is about, not what it
needs. The physics of a scene name their scene. Following that would load a
scene in order to load its own physics. The skeleton of a skinned mesh is a link
because the engine has no asset type for skeletons. Nobody checks that the
target of a link exists. Where it matters, its user does: the planner compares
physics with their scene.

**Some assets are needed, but not by the load.** The scenes that a scene
instances, and the input contexts that it starts, must exist when a pak is
built. They are loaded only when the scene is instantiated, so that a missing
one spoils that instance and not the whole scene
([scene composition](../runtime/scene-composition.md#3-runtime-instancing-not-cook-time-copying-sc-1)).
The [asset loader](asset-loader.md#dependencies) lists what is loaded with a
scene.

References to assets form no cycle, because none of its members could be
complete before the others. The planner refuses one.

### Own texture, or one of another source

The cooker asks one question for each image: is it in the folder that this job
writes? If so, the binding is a row. If it comes from another cooked folder or
pak, the binding is its key, and nothing is copied. The descriptor is the same
in both cases.

Only textures are bound across sources in this way. A library shares them, and
an asset is still usable when one is missing. A buffer or the data of a script
belongs to the asset that was cooked with it.

The key of a texture comes from its virtual path, by the rule for assets. A new
cook of the library, or a patch, keeps it.

### Absent, white, and error

These three stay apart, because each says something else about what the author
wanted.

| State          | It says                       | What is shown                   | In the list            |
| -------------- | ----------------------------- | ------------------------------- | ---------------------- |
| Absent         | There is no image             | The plain value of the material | Nothing                |
| Built-in white | An image that changes nothing | White                           | Row 0                  |
| Built-in error | An image was lost             | Magenta and black               | The largest row number |

- **White and error are bindings.** They take a slot, and tools report them by
  name. The engine has both, so such a binding loads nothing and cannot fail,
  and a pak build does not move its row.
- **White looks like absent in a material.** The difference is for the person
  who asks why there is no image.
- **Absent is a slot, error is a row.** Both are the largest number, but in two
  different fields: no slot at all, or a slot that leads to the error texture.
  The code has one type for each, so they cannot be mixed up.

They exist for textures only. Row 0 of a table of buffers or scripts is never
content, and a binding to it is refused.

### What a producer promises

Whoever cooks an asset hands over the descriptor and its list as one record, so
an asset never has the list of an earlier cook. The list is built while the
fields are written; nobody searches for references afterwards.

- The list names all that the descriptor names, and nothing else. An optional
  key that is not set is not in it.
- A resource that several fields use has one slot. Slots are in the order of
  first use, and keys are sorted, so the same input gives the same list.
- Every asset key has the type that its field requires. The builder refuses one
  key with two types.
- No file path is in it. The external source of a script is named by a path in
  the descriptor: it is a file for development, not cooked content.

A program that changes a cooked asset promises the same. The import of a script
sidecar writes the scripts of its scene anew. It keeps the references of the
rest of the scene, and derives those of the scripts again.

### What the decoder checks

The list is a claim, and the descriptor is the fact. Only the decoder of a type
knows its fields, so it compares the two. It accepts the asset only if

- every slot in a field exists, and leads to a resource of the right kind;
- every binding is used by a field;
- the keys in the fields are those of the list, with the same kind and type. The
  key of a texture is used by its binding instead.

With an entry missing, an image would be left out of a pak. With one too many,
content that nobody uses would be required. A field that must be set, such as
the vertex buffer of a mesh that draws, is a rule of that type of asset.

The cooker, the tools and the engine run the same check. The cooker does it
before it publishes, so a wrong list is found where it was made.

### What the list alone refuses

A list can be wrong in itself. These are refused before any asset is decoded:

- an unknown kind, or a size that does not fit the counts;
- a row outside its table, and white or error for anything but a texture;
- an empty key, or the same key twice for one kind;
- an asset key without a type, or a type on the key of a texture or of physics
  data;
- the key of a texture that no binding uses, or a binding to a key of another
  kind;
- lists that overlap or leave gaps between them.

For a pak all this happens at the mount. For a loose folder, the rows are
compared with the tables when the asset is read, and the rest at the mount.

### What a pak build changes

The planner writes a new row into each binding to an own resource. The rest of
the list stays, and the descriptor is copied.

- **Slots never move**, because their numbers are in the descriptor. When two
  images turn out to be equal, two slots of a list lead to one row, and readers
  accept that.
- **The list is part of what an asset is.** When two images change places, only
  the order in the list differs. The planner computes a digest of what the asset
  depends on in the order of the slots, so a patch sees the change. New row
  numbers alone do not change the digest.
- **One exception.** A script with an external source gets that source packed,
  and [its descriptor is written again](pak-format.md#references-of-an-asset).

Drawing a frame never looks in a list: the load has resolved all slots.

### Walk through: the wood goes into a pak

The wood of the crate, with its colour, the grain of the library, and no image
for the roughness.

```mermaid
sequenceDiagram
  participant C as Cooker
  participant F as Game folder
  participant P as Pak planner
  participant E as Engine
  C->>F: 1. wood and list
  F->>P: 2. list only
  Note over P: 3. colour: row 7<br/>becomes row 2
  Note over P: 4. grain: in the<br/>library's pak
  P->>E: 5. same wood,<br/>new list
  Note over E: 6. list fits<br/>the wood
  Note over E: 7. load row 2,<br/>find the grain
```

1. The cooker meets the colour first, which gets slot 0, and then the grain,
   which gets slot 1. The roughness is absent. The decoder accepts the wood and
   its list, and both are published.
2. The planner reads the lists of all assets that go into the pak.
3. The pak holds fewer images than the folder, and the colour is row 2 now.
4. The grain is in none of the inputs. The library's pak was given as a
   dependency and has the key. The new pak records that it requires this texture
   of the library's mount.
5. The wood is copied, with the hash that it had. In its new list, slot 0 is row
   2 and slot 1 is still the key of the grain.
6. The engine mounts the library and then the game, which finds its requirement
   met. When the crate is loaded, its list and that of the wood are compared
   with what was decoded.
7. Slot 0 leads to row 2 of the game's own table. Slot 1 leads to the newest
   mounted source that has the key. The roughness is the author's number.

### Walk through: the library is forgotten

```mermaid
sequenceDiagram
  participant P as Pak planner
  actor A as Author
  participant E as Engine
  A->>P: 1. build the game
  Note over P: 2. no source has<br/>the grain
  P-->>A: 3. fails: wood,<br/>key of the grain
  A->>P: 4. build, with<br/>the library
  P-->>A: pak that requires<br/>the library
  A->>E: 5. mount the game<br/>alone
  E-->>A: 6. refused: what<br/>is missing
```

1. The author builds the pak from the game's folder only.
2. The list of the wood says that slot 1 is a texture of another source, and no
   input holds it.
3. The build fails with `pak.plan.texture_reference_missing`, which gives the
   keys of the wood and of the grain. No crate with an error pattern is shipped
   by accident.
4. The author gives the library's pak as a dependency, and the build succeeds.
5. On another machine, the game is mounted without the library.
6. The mount fails with a `DependencyRequirementError` that names the texture
   and the mount it must come from. What was mounted before stays usable. Once
   the library is mounted below the game, the wood finds its grain.

With a loose folder in place of the game's pak, step 6 is a warning: the folder
is work in progress. The wood is then loaded with the error texture as its
grain.

## Decisions

| #   | Decision                                         | Reason                                              | Rejected                                                               |
| --- | ------------------------------------------------ | --------------------------------------------------- | ---------------------------------------------------------------------- |
| D1  | Descriptors hold slots, not rows                 | Tables are numbered again without touching an asset | Rows, corrected while packing: one forgotten field shows a wrong image |
| D2  | The list is beside the descriptor                | The descriptor keeps its bytes and its hash         | A list inside: each pak would change every asset                       |
| D3  | The producer declares, the decoder checks        | Each finds the faults of the other                  | Trust the list, or make every tool decode every type                   |
| D4  | Asset keys are in the descriptor and in the list | A key never changes, and the list is complete       | Slots for assets: nothing is gained                                    |
| D5  | A texture can be bound by key                    | One correction in a library reaches all who use it  | A copy in each source: larger, and each grows old                      |
| D6  | Links are a kind of their own                    | They are shown, and nobody follows them by mistake  | Leave them out: the check would need exceptions                        |
| D7  | White and error are bindings                     | What was meant survives the cook and the pak        | Store them as absent: a lost image looks like none                     |
| D8  | Equal targets keep their slots                   | The slot numbers are in the descriptor              | Merge them: descriptors would change after all                         |

## Limits

- **Size:** a binding takes 5 bytes and a key 18, and their counts have 32 bits.
- **Cost:** all lists of a pak are decoded when it is mounted, so this grows
  with the number of references. No measured figure exists. In return, a wrong
  row is never found in the middle of a game.
- **Version:** the list has none of its own. The
  [version](binary-packing.md#how-a-format-changes) of the pak or of the loose
  index covers it.

## Reference

What each type of asset lists. _Own or other_ is a row, or the key of a texture
of another source. The form of an entry is in
[`AssetReferences.h`](../../src/Oxygen/Data/AssetReferences.h), and what locates
a list in
[`PakFormat_references.h`](../../src/Oxygen/Data/PakFormat_references.h).

| Asset           | Field                                    | It names           | Kind         |
| --------------- | ---------------------------------------- | ------------------ | ------------ |
| Material        | Each texture slot                        | Texture            | Own or other |
| Geometry        | Vertices, indices, skinning data         | Buffer             | Own resource |
| Geometry        | Default material of a submesh            | Material           | Asset        |
| Geometry        | Skeleton of a skinned mesh               | Skeleton           | Link         |
| Scene           | Cubemaps of fog, sky light, sky sphere   | Texture            | Own or other |
| Scene           | Metering mask of the exposure            | Texture            | Own or other |
| Scene           | Geometry of a node                       | Geometry           | Asset        |
| Scene           | Script of a slot                         | Script             | Asset        |
| Scene           | Script parameter, or a change of one     | The type it states | Asset        |
| Scene           | Change of a property that holds an asset | The schema's type  | Asset        |
| Scene           | Instanced scene                          | Scene              | Asset        |
| Scene           | Input context that it starts             | Input context      | Asset        |
| Script          | Bytecode, source                         | Script data        | Own resource |
| Input context   | Action of a mapping, trigger, combo step | Input action       | Asset        |
| Collision shape | Material                                 | Physics material   | Asset        |
| Collision shape | Cooked form of the shape or a child      | Physics data       | Physics data |
| Physics sidecar | Shape of a body, collider, character     | Collision shape    | Asset        |
| Physics sidecar | Material of a body, collider             | Physics material   | Asset        |
| Physics sidecar | Soft body, joint, vehicle                | Physics data       | Physics data |
| Physics sidecar | The scene it is for                      | Scene              | Link         |

An input action and a physics material refer to nothing. A mesh that the engine
generates has materials but no buffers. What points inside an asset is not a
reference: a node, a surface, a script slot, an offset.
