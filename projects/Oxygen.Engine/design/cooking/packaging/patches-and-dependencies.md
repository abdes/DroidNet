# Patches and dependencies

- **Purpose:** What a pak may leave to the paks mounted below it, and what it
  records so that this stays true for the player.
- **Status:** Partly built. A patch carries all keyed physics payloads of its
  sources, also those that did not change:
  [#188](https://github.com/abdes/DroidNet/issues/188).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Design](#design) ·
[Two ways to correct a second time](#two-ways-to-correct-a-second-time) ·
[Decisions](#decisions) · [Limits](#limits)

This is the part of [packaging](README.md) that looks downwards. A pak is rarely
alone. The engine's content lies below the game, and the game lies below its
patches. What is already there need not be shipped again. But then the pak
relies on something that it does not contain, and it must say on what exactly.

There are two kinds of reliance, and they are strict in different ways. A patch
relies on the exact bytes of its bases. A game relies only on finding a certain
box and a certain material in the engine.

What the runtime does with these records is in
[patch resolution](../../content/patch-resolution.md).

## Why

The studio corrects the sail and wants to ship two megabytes. Comparing files is
not enough. The descriptor of the sail's material did not change by one byte. It
still says "my color is slot 0". Only the image behind slot 0 is another one.
And when the crates get another number in a table because a boat was removed,
every crate looks changed, although nothing about it did.

Then a player reports that the harbour is full of holes. They had skipped a
release, so the patch replaced assets of a game that they never had.

And when the engine gets a new version, the studio does not want to ship the
harbour again just because the file `engine.pak` is another one.

## What happens

The numbers `S` are those of the [introduction](README.md#what-happens).

| #   | Situation                                                 | What the person sees                                                                                          |
| --- | --------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------- |
| S3  | An image was replaced                                     | The patch holds each asset that uses the image, and the image.                                                |
| P1  | Nothing changed                                           | A patch without assets. The report counts all of them as unchanged.                                           |
| S4  | An asset is no longer in the sources                      | It is deleted by the patch. A texture with a path that is neither held nor used any more is deleted as well.  |
| P2  | The patch is built without any source                     | It deletes everything. The report says how much.                                                              |
| P3  | An asset uses one that the same patch deletes             | No patch: `pak.plan.asset_reference_missing`.                                                                 |
| P4  | The physics of a scene changed, the scene did not         | Both are in the patch. They are loaded from one pak.                                                          |
| P5  | An asset became one of another type                       | No patch: `pak.plan.replace_type_mismatch`.                                                                   |
| S5  | A second correction                                       | See [two ways](#two-ways-to-correct-a-second-time).                                                           |
| P6  | The bases are given in the wrong order, or one is missing | No patch: `pak.plan.base_catalog_order_invalid`.                                                              |
| P7  | The patch is given the source key of its base             | No patch: `pak.plan.base_catalog_identity_conflict`.                                                          |
| S6  | The player has another release                            | The runtime refuses the patch, and the game runs as before.                                                   |
| S2  | The crates use a box of the engine                        | The pak records: an asset of the type geometry, with this key, from the mount `Engine`.                       |
| S7  | The engine's pak is replaced                              | The game mounts when the box and the material are still there with their types. If not, the error names them. |
| P8  | A mod is mounted between the engine and the game          | The game mounts. Its needs are looked up in everything below it.                                              |
| P9  | A mod is mounted between the game and its patch           | The patch is refused. It would replace assets that the mod had changed.                                       |

## The idea

**A patch names what it was compared with. A dependency names what is used.**

A patch is a difference, and a difference means something only for the exact
thing it was taken from. So it records the identity, the version and the digest
of each base, in order.

A reference means "the box with this key". It does not matter which file brings
it. So a dependency records keys and types, under the name of the mount, and
nothing about the pak that happened to be there when the game was packed.

|                      | Base                                        | Dependency                                      |
| -------------------- | ------------------------------------------- | ----------------------------------------------- |
| Mount                | The same as that of the patch               | Always another one                              |
| Recorded             | Source key, content version, catalog digest | The mount, and each asset or texture used there |
| At the player        | Exactly these paks, directly below          | Any layers below that provide the keys          |
| After it was rebuilt | The patch must be built again               | Nothing to do while the keys are there          |
| Used by              | Patches only, and they need at least one    | Full paks and patches                           |

## Design

### The base is a stack

Several bases are composed into one picture of what the player has, from the
lowest to the highest. A replaced asset takes the place of the earlier one. A
deleted asset is gone, unless a later base brings it back. A key keeps its type
through all bases.

The planner and the check of the plan compose the bases with the same code, so
they cannot see two different players.

### When is an asset the same?

Two digests decide. Both are in the catalog of each pak, so the bases are
compared without reading their payloads.

- The **descriptor digest** covers the bytes of the descriptor.
- The **transitive digest** covers what the asset uses, slot after slot: the
  kind, and the digest of the payload with the fields of its row. It also covers
  the keys that the asset names, and the two entries "neutral texture" and
  "error texture".

Both must be equal. Three rules make this tell the truth:

- **The order of the slots counts.** When color and roughness of a sail swap
  their images, the set of images is the same, but the sail is not.
- **The position does not count.** The row number and the place in the file are
  left out. So nothing looks changed because its neighbour is gone.
- **A texture named by key counts, when the sources hold it.** Then the material
  goes into the patch with the texture. When only a lower layer holds it, the
  key alone counts.

| In the sources | In the bases | Action                                                 |
| -------------- | ------------ | ------------------------------------------------------ |
| Yes            | No           | **Create**: into the patch                             |
| Yes            | Yes, equal   | **Unchanged**: stays below                             |
| Yes            | Yes, other   | **Replace**: into the patch, with the same type        |
| No             | Yes          | **Delete**: its key goes into the catalog of the patch |

### What a patch carries

An asset in the patch brings all the payloads that it uses, also those that did
not change. Row numbers are valid only inside one pak, so an asset cannot use
the image of another one by its row. This costs some repeated bytes, and buys
that a patch is opened like any other pak.

Payloads that are found by a key or a path can stay below when they are the
same:

- A **texture with a path** is left out when a base or a dependency holds an
  equal one.
- A **physics payload with a key** is to be left out in the same way. Today it
  is always packed. A patch of the examples in which nothing changed contains
  all seven of their physics payloads.

A scene and its physics are loaded from the same pak. When one of them is in the
patch, the other one comes along.

### Deletions

A deletion is a key in the catalog. The runtime stops searching when it meets
it, so the asset below is never found. The released pak still holds the bytes.

- Assets are deleted when the sources no longer hold them.
- Textures with a path are deleted when the sources neither hold them nor name
  them by key.
- A texture that is only used through a row belongs to its own pak. It is never
  deleted by name, because nobody else can reach it.

The sources must therefore be **all** the content. A folder with only the
changed ships deletes the rest of the harbour.

### Needs of other mounts

The planner looks for a reference first in the content of the pak itself. If the
asset is not there, it looks in the dependencies. When it is found, its type is
checked, and it becomes a requirement. Nothing is copied.

- A requirement is an asset with its type, or a texture.
- A physics payload and a logical reference are never requirements. The first
  must be in the pak itself, the second is only information.
- Each dependency has another mount than the pak, and a mount appears once.
- A patch records the needs of the whole content as it is after the patch, not
  only those of the assets that it carries.

Which paks are dependencies is told by the person, never searched for. A
reference that none of them holds is an error. The planner does not guess that
some pak may have it later.

### The records

The catalog inside the pak is the only record that counts. The runtime and a
later patch read it there. Two JSON files repeat it for people and programs:

| File         | It says                                                                                                                                                                                    |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Catalog copy | All that the catalog in the pak says                                                                                                                                                       |
| Manifest     | What was created, replaced and deleted, the bases and the needs, the identity of the pak, its SHA-256 and CRC32, and the name of the comparison: `descriptor_plus_transitive_resources_v1` |

The manifest of a full pak lists all its assets as created, and no bases.

A changed JSON file changes nothing in the game. A lost one can be made again
from the pak.

## Two ways to correct a second time

The first patch, P1, made the sail red. Now the second correction makes it blue
again, as in the release R, and repairs an anchor.

```mermaid
flowchart BT
  subgraph chain["On top: compared with R and P1"]
    direction BT
    r1["R: blue sail"] --> p1["P1: red sail"] --> p2["P2: blue sail,<br/>anchor"]
  end
  subgraph cumulative["Instead: compared with R"]
    direction BT
    r2["R: blue sail"] --> q2["P2: anchor"]
  end
```

- **On top.** The bases are R and P1. The blue sail must be in P2, although it
  is the same as in R, because the player sees the red one of P1. The download
  is small for those who have P1, and all patches must be kept.
- **Instead.** The base is R alone. P2 holds everything that changed since R,
  and P1 is removed when P2 comes. The player needs only one patch, which grows
  with each correction.

Both come from the same command. The difference is only which bases are given.
The runtime has no name for the two: it checks that the bases of the patch lie
directly below it.

## Decisions

| #   | Decision                                                | Why                                                                                                  | Rejected                                                                                                 |
| --- | ------------------------------------------------------- | ---------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| D13 | Assets are compared by the content of all that they use | A changed image under an unchanged descriptor is the most common correction                          | Comparing files or descriptors                                                                           |
| D14 | The bases are bound by digest, in order, directly below | A difference applied to something else gives a game that nobody has ever tested                      | A version number alone, or a switch to skip the check. It would be used when it matters most             |
| D15 | A dependency is bound by the keys that are used         | The engine can be replaced without shipping every game again                                         | The identity of the dependency's pak. It says more than the game needs, and is wrong after every rebuild |
| D16 | The bases are read from the paks themselves             | The catalog is in the pak that players have. A file beside it can be old, or belong to another build | JSON catalogs as the input                                                                               |
| D17 | What is missing in the sources is deleted               | The patched game equals a new full pak of the same content                                           | Deletions as a list by hand. What is forgotten stays with the players for ever                           |
| D18 | Missing dependencies are errors when packing            | The studio can correct it, the player cannot                                                         | Finding out when the game mounts the pak                                                                 |

Later layers win and patches are paks of their own, as in
[Unreal Engine](https://dev.epicgames.com/documentation/en-us/unreal-engine/how-to-create-a-patch-in-unreal-engine?application_version=5.7)
and
[Godot](https://docs.godotengine.org/en/stable/tutorials/export/exporting_pcks.html).

## Limits

- **The size of a patch.** A material that changes one number brings its images
  again. For one large image shared by many changed assets, it is packed once.
- **A patched dependency.** A mount can be given only once as a dependency, so
  the engine and a patch of the engine cannot both be named. When the game uses
  something that only the patch has, pack the two into one pak first and name
  that one. The player may still have the two: the need is bound to the mount.
- **Changes of the cook.** When a new version of the Cooker writes other bytes
  for the same source, the assets have changed, and a patch carries them all.
