# Pak format

- **Purpose:** What a pak file holds, and how its bytes are laid out and
  aligned.
- **Status:** Partly built. The types marked future have no format yet.
- **Reviewed:** 2026-12-23

This document defines a binary `.pak` container format optimized for GPU asset
streaming, alignment, and fast loading. Inspired by Unreal Engine, Frostbite,
and modern GPU requirements.

## 1. Asset Classification Principles

This PAK format uses a three-tier architecture to balance performance,
flexibility, and maintainability:

**First-Class Assets** have independent existence with AssetKeys and can be
loaded individually across PAK files. They contain complex hierarchical data and
reference other assets or resources through their
[reference inventory](#references-of-an-asset).

**Resources** are simple data blobs (textures, buffers, audio, scripts, physics)
grouped by type for optimal memory mapping and GPU streaming. They are
referenced by ID within resource tables and cannot exist independently.

**Embedded Descriptors** are metadata structures that exist only within asset
descriptors, providing hierarchical organization without independent loading
capability.

### Asset & Resource Summary

#### First-Class Assets

| Type                         | Purpose                                       |
| ---------------------------- | --------------------------------------------- |
| **GeometryAsset**            | Multi-LOD mesh hierarchies                    |
| **MaterialAsset**            | Shader + texture combinations                 |
| **SceneAsset**               | Scene composition                             |
| **ScriptAsset**              | Script source or bytecode, and its parameters |
| **InputActionAsset**         | An input action                               |
| **InputMappingContextAsset** | Bindings of keys to input actions             |
| **PhysicsMaterialAsset**     | Friction, restitution and density             |
| **CollisionShapeAsset**      | A collision shape                             |
| **PhysicsSceneAsset**        | The physics of a scene                        |
| **PrefabAsset**              | Reusable object templates (future)            |
| **AnimationAsset**           | Animation sequences (future)                  |
| **ParticleSystemAsset**      | Particle behavior definitions (future)        |

#### Resources

| Type                      | Purpose                                                  |
| ------------------------- | -------------------------------------------------------- |
| **TextureResource**       | GPU texture data                                         |
| **BufferResource**        | Vertex/index/constant buffers                            |
| **ShaderResource**        | Compiled shader bytecode (stored separately, not in PAK) |
| **AudioResource**         | Audio data (the format holds it, nothing loads it yet)   |
| **AnimationDataResource** | Bone weights, keyframes (future)                         |
| **ScriptResource**        | Script source or bytecode                                |
| **PhysicsResource**       | Physics data cooked for its backend                      |

#### Embedded Descriptors

| Type             | Purpose                        |
| ---------------- | ------------------------------ |
| **MeshDesc**     | LOD-specific mesh data         |
| **SubMeshDesc**  | Material-specific submesh data |
| **MeshViewDesc** | Draw call specifications       |

---

## 📦 2. Asset Data Blobs

- Raw binary data for all resources, grouped by type for optimal memory mapping.
- Each resource starts on a 4 KiB boundary
- Resources are stored in GPU-native formats:
  - Textures: BC7, or uncompressed
  - Buffers: tightly packed vertex/index data, aligned constant buffer data
  - Audio: compressed audio data (PCM, Vorbis, etc.)

> **Shader Bytecode Storage:**
>
> Compiled shader bytecode blobs are not stored in the PAK file. Instead, the
> build compiles all shaders and writes them to a dedicated binary file separate
> from the PAK. This allows for platform-specific optimization, rapid iteration,
> and avoids unnecessary duplication in asset bundles. The engine loads this
> file when it starts.
>
> **Alignment Rationale:**
>
> A resource can be read straight from the file, unbuffered, or handed to
> DirectStorage as it lies there, because it starts on a 4 KiB boundary. If the
> data were not aligned in the file, these reads would need extra memory copies
> or realignment at load time.
>
> **Summary:** Padding/alignment in the PAK file is not strictly required for
> all loading strategies, but it is essential for unbuffered reads and zero-copy
> streaming, which are important for high-performance engines and
> future-proofing the format.

---

## 🧠 3. GPU Alignment Guidelines

Three alignments must not be confused:

| Alignment                   | Where                                                         | Bytes                         |
| --------------------------- | ------------------------------------------------------------- | ----------------------------- |
| Of a payload in the file    | Every payload, whatever its type; each region is padded to it | 4096 (`kPakPayloadAlignment`) |
| Of the metadata in the file | Tables, asset descriptors, directory, browse index, footer    | 16 (`kPakMetadataAlignment`)  |
| Of a texture's data         | The `alignment` that its table row records                    | 256                           |

The first satisfies the third, and what the GPU copies below ask for.

### Alignment Clarification: Storage vs GPU Upload

**PAK File Alignment:** All resources in the PAK file are padded and aligned to
4 KiB. The metadata is mapped and parsed in place. A payload is not: it is read
into memory, then copied to the GPU.
[Direct uploads](../proposals/vortex-direct-upload/README.md), a proposal, would
use the alignment to remove the copies on the CPU.

**GPU Upload Alignment (D3D12 Example):** When uploading resources to the GPU
(e.g., via Direct3D12), the engine must respect the alignment requirements of
the graphics API (`UploadPolicy`):

- **Texture rows:** a pitch of 256 bytes.
- **Texture subresources:** placed on 512 bytes.
- **Buffer copies:** 4 bytes.

The cooker's D3D12 packing gives a [texture payload](texture.md#payload) these
pitches and placements, so its rows already have the layout of the copy.

**Why align PAK data?**

One boundary for all payloads makes each of them readable without a buffer in
between, which is critical for high-performance asset loading. If PAK data were
stored unaligned, every resource would require extra memory copies and
realignment at load time, increasing CPU overhead and latency—especially for
large or streaming assets.

Modern engines (Unreal, Frostbite, etc.) align asset data in their containers
for efficient upload. Alignment in the PAK file allows the engine to avoid
costly intermediate buffers and double-copy operations.

While unaligned storage saves a small amount of disk space, the performance cost
at load time outweighs the benefit. Alignment is essential for future-proofing,
streaming, and efficient resource management.

**Summary:** PAK file alignment is designed for unbuffered reads and zero-copy
streaming, and satisfies what the GPU copies need. This distinction is critical
for high-performance asset loading and future-proofing the format.

**Module boundary note:** This document explains the _format_ constraints.
Actual upload planning, staging, command recording, and fence tracking are
Vortex/Graphics responsibilities (see `src/Oxygen/Vortex/Upload/`,
`src/Oxygen/Vortex/Resources/`, and `src/Oxygen/Graphics/`).

---

## 📜 4. High-Level File Layout

The binary layout of a `.pak` file is as follows:

```text
[ PakHeader ]
[ Regions (Data Blobs), each padded to 4 KiB ]
    [ Textures ]
        [ Texture 0 Data (4 KiB aligned)]
        [ Texture 1 Data (4 KiB aligned)]
        ...
    [ Buffers ]
    [ Audio ]
    [ Scripts ]
    [ Physics ]
[ Global Resource Tables ]
    [ TextureTable[] ]
        [ TextureTableEntry 0 ]
        [ TextureTableEntry 1 ]
        ...
    [ BufferTable[] ]
    [ AudioTable[] ]
    [ ScriptTable[] ]
    [ PhysicsTable[] ]
[ Asset Descriptors ]
    [ Asset 0 Descriptor (e.g. GeometryAsset, MaterialAsset, ...) ]
    [ Asset 1 Descriptor ]
    ...
    [ Asset N-1 Descriptor (aligned) ]
[ Reference Inventories ]
    [ References of Asset 0 ]
    ...
[ AssetDirectory[] ]
    [ AssetDirectoryEntry 0 ]
    [ AssetDirectoryEntry 1 ]
    ...
    [ AssetDirectoryEntry N-1 ]
[ Browse Index ]
    [ PakBrowseIndexHeader ]
    [ PakBrowseIndexEntry[] ]
    [ PakBrowseIndexTextureEntry[] ]
    [ UTF-8 String Table (not null-terminated) ]
[ Catalog ]
[ PakFooter ]
```

Row 0 of a table is reserved. It holds the fallback texture, and nothing for
buffers, scripts and physics. The reference inventories and the catalog have no
alignment of their own.

The catalog names the pak's mount, its assets, what it deletes and what it
requires of other mounts ([patch resolution](patch-resolution.md)). Every pak
has one.

### References of an asset

A descriptor does not hold table indices. For a resource, it holds a local slot
into the reference inventory of its asset. An asset it names by key, and the
inventory lists that key too. The directory entry says where the inventory is.
When a pak is built, only the inventories are rewritten for the new tables; the
descriptors are copied as they are. The exception is a script whose source is an
external file: its source goes into the pak, and its descriptor no longer names
the file.

## 🔎 5. Embedded Browse Index (Virtual Paths)

The `.pak` directory is keyed by `AssetKey` and is sufficient to load an asset
by its key, but it is not sufficient for editor browsing because it does not
contain canonical virtual paths.

To support editor and tooling workflows (scene explorer, content browser,
diagnostics), and to find a texture by its virtual path, every pak file embeds a
**Browse Index** that maps virtual paths to `AssetKey`, and those of textures to
their row in the texture table.

### Location

The browse index is stored as a contiguous blob anywhere in the file. Its
location is referenced from the pak footer fields:

- `PakFooter.browse_index_offset` (uint64, absolute)
- `PakFooter.browse_index_size` (uint64, size in bytes)

A pak without a browse index is refused.

> Placement: after the directory. Only the catalog and the footer follow it.

### Payload Format

All values are little-endian.

#### PakBrowseIndexHeader (24 bytes)

| Field                 | Type    | Notes                     |
| --------------------- | ------- | ------------------------- |
| `magic`               | 8 bytes | ASCII `OXPAKBIX`          |
| `version`             | uint32  | `kBrowseIndexVersion`     |
| `entry_count`         | uint32  | number of asset entries   |
| `texture_entry_count` | uint32  | number of texture entries |
| `string_table_size`   | uint32  | bytes                     |

#### PakBrowseIndexEntry (24 bytes)

| Field                 | Type     | Notes                        |
| --------------------- | -------- | ---------------------------- |
| `asset_key`           | 16 bytes | serialized `AssetKey`        |
| `virtual_path_offset` | uint32   | offset into the string table |
| `virtual_path_length` | uint32   | length in bytes              |

#### PakBrowseIndexTextureEntry (12 bytes)

| Field                 | Type   | Notes                        |
| --------------------- | ------ | ---------------------------- |
| `texture_index`       | uint32 | row in the texture table     |
| `virtual_path_offset` | uint32 | offset into the string table |
| `virtual_path_length` | uint32 | length in bytes              |

Several paths may name one texture.

#### String Table

- Raw UTF-8 bytes.
- Strings are **not** null-terminated.
- Each entry references a slice via `(offset,length)`.

### Virtual Path Rules

See [virtual paths](virtual-paths.md).

### Requirements

- Loading an asset by its key does not read the browse index. Resolving a
  texture by its virtual path does.
- Editor browsing and any feature that needs **virtual-path enumeration**
  requires the browse index.

## Catalog

The catalog says what the pak contains and what it needs, for
[patches and dependencies](patch-resolution.md). Every pak has one, also when it
is empty or only deletes. Two fields of the footer locate it. It lies after the
directory and the browse index.

Its values follow each other without gaps:

1. its version, the source key and the content version of the pak;
2. the numbers of entries, deletions, bases and dependencies, 32 bits each;
3. the name of the pak's mount;
4. the entries: key, asset type, and two SHA-256 digests, of the descriptor and
   of the resources it depends on;
5. the keys that the pak deletes;
6. the bases of a patch: source key, content version and digest of the catalog;
7. the dependencies: the name of a mount, the number of requirements, and for
   each its kind, key and asset type;
8. a SHA-256 digest of all bytes before it.

A name is its length in 8 bits, then UTF-8. Entries and deletions are sorted by
key, dependencies by mount, and requirements by kind and key. The bases keep
their order, because it is their precedence. A reader refuses any other order,
so equal content has one digest.

An asset is an entry or a deletion, never both, and only once. A base appears
once and is never the pak itself. A dependency has at least one requirement, and
its mount appears once and is not the pak's own.

## Loading Procedure

1. **Bootstrap Phase**: Map the metadata, check the header, footer, catalog,
   directory, tables and browse index, and build the asset lookup table
2. **Resource Resolution**: Read the rows of the Global Resource Tables as they
   are needed
3. **Asset Loading**: For each requested asset: a. Load asset descriptor using
   AssetKey -> directory entry -> descriptor mapping b. Read its reference
   inventory, and resolve the slots of the descriptor to assets (AssetKey) and
   resources (ResourceIndexT) c. Recursively load the assets it names d. Resolve
   resource IDs to actual data offsets using resource tables e. Read the
   payloads

**Loading Strategy Benefits:**

- **Partial Loading**: Only load resource tables and data regions actually
  needed
- **Memory Mapping**: The metadata is mapped and parsed in place
- **Stable References**: Resource IDs remain valid regardless of loading order
- **Deduplication**: Multiple assets can reference the same resource ID
- **Platform Optimization**: Skip resource types not supported on target
  platform
