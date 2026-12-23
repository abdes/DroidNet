# Content model

- **Purpose:** What the Content module owns, and the concepts that its other
  documents build on.
- **Status:** Built.
- **Reviewed:** 2026-12-23

This document is the **single source of truth** for the _conceptual model_ and
_module boundaries_ of the Oxygen Content subsystem.

- Async loader architecture (design, invariants):
  [async asset loader](../../src/Oxygen/Content/Docs/async-asset-loader.md)
- Loose cooked (filesystem-backed cooked sources, PIE requirements):
  [loose cooked content](loose-cooked-content.md)
- PAK format details (layout, alignment): [pak format](pak-format.md)
- Dependency + cache mechanics (forward-only model):
  [identity ownership and caching](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md)
- Tooling and diagnostics:
  [tooling_and_diagnostics](../proposals/content-tooling-and-diagnostics/README.md)
- GPU uploads: Vortex/Graphics-owned (`src/Oxygen/Vortex/Upload/`,
  `src/Oxygen/Vortex/Resources/`, and `src/Oxygen/Graphics/`)

If another document disagrees with this overview, treat this file as
authoritative and update the other doc.

---

## Purpose and responsibilities

The Content subsystem provides **read-only access to packaged game content**
stored in cooked containers (primarily `.pak` files, and optionally loose cooked
roots for editor iteration) and turns that packaged data into **CPU-decoded**
assets and resources.

In practice, it owns:

- Mounting cooked sources (`.pak` containers and loose cooked roots)
- Container-agnostic cooked byte access (descriptors, resource tables, resource
  payload streams)
- Typed asset/resource decoding via registered loader functions
- Engine-wide caching + reference counting
- Dependency tracking (asset→asset and asset→resource)
- Deterministic release/unload behavior (based on reference counts)

### Explicit non-goals

Content does **not**:

- Submit GPU uploads, track GPU residency, or manage GPU memory budgets
- Interpret editor virtual paths (resolution happens above Content), except to
  [find a texture](#editor-integration-virtual-paths-are-resolved-above-content)

GPU staging/submission is handled by the Vortex upload/resource layer on top of
Graphics command recording.

---

## Core invariants (do not violate)

### 1) Preserve resolved source identity

Resource table indices belong to their cooked source. Asset dependencies resolve
by [source precedence](#sources-and-resolution-order), in one view of the
mounted layers that is captured when the load starts. So a patch replaces what
an unchanged scene uses. Once published, the direct dependency edge retains the
actual resolved source. Contextual reads and repeated publication reuse that
binding.

Loaded assets expose `SourceOrigin` (persistent key and runtime instance). Use
the retained asset for dependency queries and release; an AssetKey-only query
deliberately selects the current winner. Immutable loose generations can coexist
without replacing bytes used by old assets.
[Generation ownership](loose-cooked-content.md#published-generations) defines
the mount and cross-process storage lease contract.

### 2) Clear CPU vs GPU boundary

Content reaches a terminal state of **DecodedCPUReady**.

Any GPU work (staging buffers, copy commands, fences, resource state
transitions) belongs to Vortex/Graphics and is already implemented in the
current upload/resource path.

---

## Mental model: assets, resources, embedded descriptors

- **Asset**: a first-class, keyed descriptor that can be loaded by
  `data::AssetKey` (e.g., GeometryAsset, MaterialAsset).
- **Resource**: a typed data blob referenced by index within a PAK resource
  table (e.g., BufferResource, TextureResource).
- **Embedded descriptors**: structures that exist _inside_ an asset descriptor
  and are not independently loadable (e.g., Mesh/SubMesh/MeshView metadata).

Rule of thumb:

- Assets model structure and references.
- Resources model bulk bytes (buffer/texture payloads).

---

## Content sources and identity (important)

The runtime loader operates on **cooked sources**. A source is any mounted
provider of cooked bytes (for example, a `.pak` container or a loose cooked
directory).

### Sources and resolution order

- `AssetLoader` mounts sources one by one via `AddPakFile(...)` and
  `AddLooseCookedRoot(...)`, or as a whole set via `PrepareMountsAsync(...)` and
  `CommitPreparedMounts(...)`.
- Asset discovery is `AssetKey`-based and **last-mounted-wins** in deterministic
  registration order. A pak can also delete a key: the layers below it are then
  not searched ([patch resolution](patch-resolution.md)).
- The editor is responsible for registering sources in a deterministic order for
  Play-in-Editor workflows.

### Persistent identity and runtime openings

`data::SourceKey` is the persistent UUIDv7 in the PAK header or loose index.
`data::SourceInstanceId` identifies one runtime opening. Refreshing the same
root with unchanged `SourceKey` bytes creates a new instance, so old and new
decoded content cannot alias. A second source with the `SourceKey` of a mounted
one is refused (`SourceKeyConflictError`).

`AssetKey` identifies an authored asset; the same key can occur in different
sources, with explicit source selection or normal mount precedence choosing the
winner. Loaded assets expose `GetSourceOrigin()` for exact contextual lookup.

`ResourceKey` is an opaque, nonzero runtime ID, allocated by the loader from a
full typed identity. It encodes neither source bits nor a hash and is never
serialized. New key creation is lazy, owning-thread work and can allocate;
existing-ID lookup and cached inspection do not allocate. Decoded-cache eviction
preserves locators for readable sources. Mutable refresh revokes old reads;
retained immutable generations keep their exact readers and leases.

The
[identity and ownership contract](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md#identities)
owns identity fields, metadata retention and the next ownership migration.

---

## Editor integration: virtual paths are resolved above Content

Scenes and editor UX typically address assets by **virtual path** (for example,
`/Content/Materials/DarkWood.omat`). Content does not interpret virtual paths.

Instead, editor/tooling resolves:

1. `VirtualPath -> data::AssetKey` (using cooked indexes)
2. `AssetLoader` loads by `data::AssetKey` and consumes cooked bytes from the
   mounted sources

The helper responsible for the first step is `VirtualPathResolver`:

- Uses mounted cooked indexes (`container.index.bin`) for loose cooked roots.
- Uses the browse index of each PAK.
- Resolves **last-mounted-wins**, deletions included, and logs a warning when
  the same virtual path maps to different `AssetKey`s across mounts.

A texture has no asset of its own, so the resolver does not find it.
`AssetLoader::ResolveTextureResourceKey` takes its virtual path and returns the
`ResourceKey` of the texture in the newest mount that has it.

## Key types and where they fit

This is the conceptual role of the core types (names match the code).

- `PakFile`
  - Read-only view of one `.pak`: header/footer, asset directory lookup,
    resource tables, catalog and browse index. Payloads are not read through it:
    the source opens the file for them, and awaits the reads.
- `internal::IContentSource`
  - Internal abstraction representing a mounted cooked source.
  - Implemented by at least PAK-backed and loose-cooked-backed source adapters.
- `AssetLoader`
  - Orchestrates async loading from mounted sources + caching.
  - Freezes Data-owned dependency bindings before owner-thread publication.
  - Provides deterministic release/unload cascades.
- `LoaderContext`
  - Passed by value into every loader.
  - Provides `desc_reader` (descriptor stream) and, for a resource, `payload`
    (its payload buffer, read before the loader runs) plus `source_instance`,
    `work_offline` policy, optional `DependencyCollector` for identity-only
    dependency recording, and optional `source_content`, the mounted source.
- `ResourceTable<T>`
  - Lightweight offset resolver: maps a PAK resource index to the descriptor
    offset.
- `ResourceKey`
  - Opaque ContentId interned from the complete source/type/index identity; it
    contains no packed source bits or hash-derived identity.

---

## Lifecycle flows (what actually happens)

### Loading an asset

```mermaid
flowchart TD
  A["Caller: LoadAssetAsync&lt;T&gt;(AssetKey) or StartLoadAsset&lt;T&gt;(AssetKey)"] --> B{"Cache hit?"}
  B -- Yes --> C["Acquire one request control for the cached instance"]
  B -- No --> D["Resolve AssetKey to (source, locator)<br/>(owning thread)"]
  D --> E["Read cooked bytes (descriptor + references)<br/>(thread pool)"]
  E --> F["Decode via registered loader<br/>Collect identity deps (DependencyCollector)<br/>(thread pool)"]
  F --> G["Load and bind dependencies, freeze the bundle, then publish<br/>(owning thread)"]
  G --> H["Fulfill awaiters / invoke StartLoad callback<br/>(owning thread)"]
```

### Loading a resource

```mermaid
flowchart TD
  A["Caller: LoadResourceAsync&lt;T&gt;(ResourceKey) or StartLoadResource&lt;T&gt;(ResourceKey)"] --> B{"Cache hit?"}
  B -- Yes --> C["Acquire one request control for the cached instance"]
  B -- No --> D["Resolve ResourceKey to source + offsets<br/>(owning thread)"]
  D --> E["Read the table row, then await the payload<br/>(owning thread)"]
  E --> F["Decode via registered loader<br/>(thread pool)"]
  F --> G["Publish to cache<br/>(owning thread)"]
  G --> H["Fulfill awaiters / invoke StartLoad callback<br/>(owning thread)"]
```

### Releasing and unloading

Owning pointers and residency pins return their usages automatically. Each
request has an exact entry ticket; copied pointers share that request.
Frame-start processing returns a bounded batch on the loader thread. Explicit
trim drains returns and evicts idle entries. Retained parents keep their
immutable child bindings after invalidation. See
[ownership and release processing](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md#release-processing).

### Admitting cooked content

A mount admits a pak or a loose cooked root only after its bytes pass the
format's rules. Content refuses anything else before serving from it.

- **Paks.** `PrepareMountsAsync` opens each pak once, through the loader's IO
  driver. `PakFile` checks the header, footer, directory, catalog and browse
  index. With `verify_content_hashes`, the mount also checks the pak's CRC32
  with awaited reads, then maps the same handle, so the verified file is the one
  it serves.
- **Loose cooked roots.** The index and its resource tables are checked when the
  root is mounted. See [loose cooked content](loose-cooked-content.md).
- **One refusal, nothing mounted.** A mount set with a refused member commits no
  member.

A refusal is a `data::CookedFormatError`. Its `Defect()` is the
`data::CookedDefect` rule the bytes break, such as `kReservedNotZero` or
`kDigestMismatch`. Its `Failure()` is the `data::CookedFormatFailure` family a
caller acts on:

| Family                | Meaning                                 | Caller action                 |
| --------------------- | --------------------------------------- | ----------------------------- |
| `kWrongFormat`        | Not that format, or too small to be one | Mount the right file          |
| `kUnsupportedVersion` | A format version this build cannot read | Recook the content            |
| `kUnverifiable`       | Verification asked, no integrity data   | Recook it with integrity data |
| `kCorrupt`            | That format and version, but malformed  | Recook or replace the file    |

A pak or loose cooked index that does not exist is refused the same way, as
`kAbsent` of `kWrongFormat`, as `CookedContent` refuses it. Any other failure to
read it, such as a sharing violation or a denied access, is a
`std::system_error`. `AddPakFile` and `AddLooseCookedRoot` mount on the calling
thread, a verified pak's CRC32 included; `PrepareMountsAsync` awaits those reads
on the loop.

Asset descriptors are checked when they load, not when they mount. Two errors
separate what is wrong:

- `data::CookedFormatError`: a cooked artifact (pak, index or descriptor) breaks
  a rule of its format, such as a physics sidecar with a non-zero reserve in the
  arm its backend selects.
- `content::ContentLoadError` (`Content/ContentLoadError.h`): the descriptor
  follows its format but the content is refused or the mounts cannot satisfy it.
  Its `ContentLoadFailure` is `kContentInvalid` (an engine rule is broken, such
  as an unknown input slot), `kDependencyMissing`, `kDependencyFailed` (the
  dependency's error is nested), `kReferenceInvalid` or `kBindingFailed`.

The codes and the nesting rule are in the
[failure contract](../../src/Oxygen/Content/Docs/async-asset-loader.md#failure-contract).

---

## Entity relationships (conceptual)

How a geometry asset decomposes for rendering, and what its materials name.

### Relationship summary

| From     | To       | Cardinality | Notes                                                                                                                 |
| -------- | -------- | ----------- | --------------------------------------------------------------------------------------------------------------------- |
| Geometry | Mesh     | 1 : N       | 🌳 Geometry is the root structure; it maps to multiple Meshes for LODs.                                               |
| Mesh     | SubMesh  | 1 : N       | 🧩 A Mesh is subdivided into SubMeshes — logical partitions for rendering.                                            |
| SubMesh  | MeshView | 1 : N       | 📏 A SubMesh groups one or more contiguous MeshViews (range slices of the Mesh), all rendered with the same material. |
| SubMesh  | Material | 1 : 1       | 🎚️ Each SubMesh is rendered with a single Material instance.                                                          |
| Material | Texture  | 0 : N       | 🖼️ A Material can have zero or more Textures (e.g., color maps, normal maps).                                         |
| Material | Shader   | 0 : N       | 🧠 A Material can reference multiple Shaders, at most one per stage (see ShaderStageFlags), or none.                  |

### Dependency flowchart

```mermaid
flowchart TD
    Geometry["Geometry<br/>(1..N Meshes, LODs)"]
    Mesh["Mesh (LOD)<br/>(1..N SubMeshes)"]
    SubMesh["SubMesh<br/>(1..N MeshViews, 1 Material)"]
    MeshView["MeshView<br/>(range of indices<br/>and vertices)"]
    Material["Material<br/>(0..N Textures, 0..N Shaders)"]
    Texture["Texture"]
    Shader["Shader"]

    Geometry -- "1..N" --> Mesh
    Mesh -- "1..N" --> SubMesh
    SubMesh -- "1..N" --> MeshView
    SubMesh -- "1" --> Material
    Material -- "0..N" --> Texture
    Material -- "0..N" --> Shader
```

---

## Where to look next

- If you need the **file format**: [pak format](pak-format.md)
- If you need **loose cooked / PIE requirements**:
  [loose cooked content](loose-cooked-content.md)
- If you need **cache/dependency rules**:
  [identity ownership and caching](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md)
- If you need **async loader architecture**:
  [async asset loader](../../src/Oxygen/Content/Docs/async-asset-loader.md)
- If you need **tooling / diagnostics**:
  [tooling_and_diagnostics](../proposals/content-tooling-and-diagnostics/README.md)
- If you need **GPU copy submission**: start with `src/Oxygen/Vortex/Upload/`,
  `src/Oxygen/Vortex/Resources/`, and `src/Oxygen/Graphics/Common/`.
