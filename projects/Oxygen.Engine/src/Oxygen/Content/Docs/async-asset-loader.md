# Async asset loader

This document describes the shipped architecture for Oxygen’s async-first
Content loader.

Scope:

- Cooked-only asset/resource loading from mounted containers (`.pak` and loose
  cooked roots).
- Buffer-provided cooked payload decoding (tests/demos/tooling).
- CPU-side decode + caching + dependency tracking.

Out of scope:

- Importing authoring formats (PNG/GLTF/FBX/etc.).
- GPU uploads/residency. The Content subsystem ends at CPU-decoded objects.
- Hot reload and priority/urgency scheduling.

---

## Key terms

- **Owning thread**: the engine thread that owns an `AssetLoader` instance.
- **Asset**: identified by `oxygen::data::AssetKey`.
- **Resource**: identified by `oxygen::content::ResourceKey`.
- **Content source**: implementation of
  `oxygen::content::internal::IContentSource` (`PakFileSource`,
  `LooseCookedSource`).

Internal decode/publish bridge types:

- `oxygen::content::LoaderContext` (value-type decode context).
- `oxygen::content::internal::DependencyCollector` (identity-only dependency
  handoff).
- `oxygen::data::SourceInstanceId` (opaque identity of one source opening).
- `oxygen::content::internal::ResourceRef` (container-relative resource
  reference bound to `ResourceKey` during publish).

---

## Design invariants

### Threading

- **Owning-thread only**:
  - Mutating loader state (mount registry, caches, dependency graph).
  - Invoking `StartLoad*` callbacks.
  - Binding `ResourceRef -> ResourceKey`.

- **Worker thread** (thread pool):
  - Blocking I/O required by loads.
  - CPU decode of descriptors and resource payloads.

Rationale: correctness (single-writer state) and a hard guarantee that decode
cannot re-enter the loader from worker threads.

### “Decode is pure”

Loader functions are pure decode: they must not call back into `AssetLoader`,
perform nested loads, or mutate the dependency graph. Worker-thread decode can
only record dependencies via `DependencyCollector`.

Rationale: keeps worker-thread work side-effect free and makes cancellation and
in-flight dedup safe.

### Identity is stable; access is ephemeral

- AssetKey names an authored asset; its decoded identity includes the source.
- ResourceKey is stable within one loader lifetime and is never persisted.
- Locators/readers/paths are transient access state and must not be stored in
  caches or dependency graphs.

Rationale: prevents accidental lifetime/threading bugs and keeps caches
portable.

---

## Identity model

### Runtime identities and decode handoff

The [identity contract](identity-ownership-and-caching.md#identities) defines
exact asset, cooked-resource and synthetic identities. The loader interns those
values using equality and issues opaque IDs shared by the cache, dependency
graph and in-flight operations. IDs are not hashes or packed source indices.

Workers record `ResourceRef { SourceInstanceId, TypeId, resource_index }` or an
already-bound ResourceKey. The owning thread validates the opening and interns
the reference. A mutable refresh revokes old read capability; publication and
completion recheck it after suspension. An immutable retired opening remains
readable while loaded owners retain its lease. Reopening creates an independent
source lifetime; mounting an already-active immutable generation is idempotent.

---

## Components

### `AssetLoader` (orchestrator)

Responsibilities:

- Own the mount registry and source-id/token maps.
- Orchestrate async load pipelines (resolve/read/decode/publish).
- Maintain caches and the dependency graph.
- Deduplicate in-flight requests by source-qualified cache identity.

### `internal::IContentSource`

Responsibilities:

- Resolve identity to source-local locators.
- Provide readers for descriptor and resource data regions.

The loader does not expose storage form (PAK vs loose cooked) in load APIs.

Rationale: keeps the public API identity-based and isolates storage concerns to
mount time.

### Loader functions and `LoaderContext`

Loader functions decode cooked bytes into typed CPU objects. `LoaderContext`
provides:

- `desc_reader` (the descriptor) and, for a resource, `payload` (its payload,
  already read within the payload budget).
- `work_offline` (policy signal: no GPU side effects).
- `current_asset_key` (for identity-only dependency recording).
- `source_instance` and optional `dependency_collector`.
- `parse_only` for tooling/unit tests.

Rationale: explicit and minimal decode contract that works in both runtime and
tooling contexts.

---

## Lifecycle

### Construction

The loader is constructed with `AssetLoaderConfig`, including:

- Thread pool for offloading blocking I/O and CPU decode.
- Offline policy (no GPU side effects).

### Activation

Async loads require the loader to be activated (nursery opened). Load attempts
before activation fail fast.

### Mount management

Mount operations (`AddPakFile`, `AddLooseCookedRoot`, `ClearMounts`) are
owning-thread only. Mounting may perform blocking validation work (e.g. loose
cooked index validation).

Rationale: mount changes mutate global loader state and must be serialized.

### Stop/cancellation

`Stop()` cancels in-flight work. Awaitables complete exceptionally (e.g.
`OperationCancelledException`). Callback-based `StartLoad*` APIs report failure
by invoking callbacks with `nullptr`.

---

## Load pipelines

### Asset load (`LoadAssetAsync<T>`)

1. **Resolve** (owning thread): find the source + locator for the `AssetKey`.
2. **Read** (thread pool): open the descriptor, read it whole and check its
   header hash; physics descriptor dependencies are read the same way during
   binding.
3. **Decode** (thread pool): run the registered loader function; record
   dependencies via `DependencyCollector`.
4. **Publish** (owning thread):
   - Bind dependency identities and acquire their internal owning controls.
   - Freeze the Data-owned binding bundle, then publish the decoded object.
   - Give each waiter/callback its own request control.

### Resource load (`LoadResourceAsync<T>(ResourceKey)`)

Same structure as asset loads, scoped to a single resource identity. The table
row comes from the mounted table; the payload is read with the source device's
asynchronous read under the payload budget, then decoded on the thread pool.

Queries follow the same rule. Those that read descriptors are asynchronous and
read on the thread pool through a view captured when they start:
`ReadMountedSceneHierarchyAsync`, `ReadMountedSceneNodeAsync` (with
`StartReadMountedScene*` callback bridges) and
`EnumerateMountedInputContextsAsync`. Those that answer from memory stay
synchronous: `EnumerateMountedScenes` reads the mounted indexes, and
`FindPhysicsSidecarAssetKeyForScene` reads the sidecar the scene's load found
and froze in its bindings.

### Cooked-bytes resource load (`LoadResourceAsync(CookedResourceData<T>)`)

The caller provides cooked bytes and an explicit cache identity. The loader:

- Decodes on the thread pool.
- Publishes to the cache under the provided key.

Use `MintSyntheticBufferKey`, `MintSyntheticTextureKey` or
`MintSyntheticScriptKey` for this path. Provided bytes cannot populate a cooked
source locator. The loader retains synthetic identities for its producer
lifetime, so the same product can be reloaded after decoded-payload eviction.

---

## Dependency model

The runtime dependency graph is identity-only:

- Asset → Asset: a source-qualified asset cache identity depends on another.
- Asset → Resource: a source-qualified asset cache identity depends on
  ResourceKey.

Resources are treated as leaf nodes.

Worker-thread decode never mutates this graph directly; it only records identity
dependencies into `DependencyCollector`, which is applied during publish.

Rationale: ensures dependency graph consistency and avoids worker-thread
re-entrancy into `AssetLoader`.

---

## Public API contract (summary)

This document does not restate the full header API; it specifies behavioral
contracts the API upholds.

- Async-first entrypoints are coroutine-based (`LoadAssetAsync<T>`,
  `LoadResourceAsync<T>(ResourceKey)`, and cooked-bytes overloads taking
  `CookedResourceData<T>`).
- Callback bridges (`StartLoadAsset<T>`, `StartLoadResource<T>`, and typed
  conveniences like `StartLoadTexture`) are strictly adapters over the coroutine
  APIs:
  - MUST be called from the owning thread.
  - MUST invoke callbacks on the owning thread.
  - Report failure by invoking callbacks with `nullptr`.
  - Require the loader to be activated.

Decode-time dependency recording uses `DependencyCollector`:

- In normal runtime loads, loaders record dependencies into the collector.
- For tooling and parsing-only tests, `parse_only=true` disables dependency
  recording.

---

## Failure contract

A load that fails completes its awaitable exceptionally; the `StartLoad*`
bridges report the same failure as `nullptr`. Three kinds of failure are
distinct:

- `data::CookedFormatError`: a cooked artifact (pak, loose index, descriptor)
  breaks a rule of its format. Its `Failure()` is a `CookedFormatFailure` family
  and its `Defect()` a `CookedDefect` code. See the
  [admission section](../../../../design/content/content-model.md#admitting-cooked-content).
- `content::ContentLoadError` (`Content/ContentLoadError.h`): the descriptors
  follow their formats, but the content is refused or the mounts cannot satisfy
  it. Its `Failure()` is a `ContentLoadFailure`:

  | Code                 | Meaning                                                                                                                                                                                         |
  | -------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
  | `kContentInvalid`    | Breaks an engine rule, e.g. unknown input slot, mapping without action, action without name, invalid script parameters, unknown procedural mesh generator, view drawing nothing, nil surface id |
  | `kDependencyMissing` | A required dependency is in none of the load's mounts                                                                                                                                           |
  | `kDependencyFailed`  | A required dependency failed its own load                                                                                                                                                       |
  | `kReferenceInvalid`  | A reference resolves to content of another kind                                                                                                                                                 |
  | `kBindingFailed`     | The mounts hold content that cannot be bound to the asset, e.g. two physics sidecars that target one scene                                                                                      |

- `OperationCancelledException`: the loader stopped.

For `kDependencyFailed` the dependency's error is nested in the dependent's and
its message ends the dependent's. Catch `std::nested_exception` to reach it; the
engine builds without RTTI, so `dynamic_cast` is unavailable.

Textures are optional inputs. Every asset's load loads and holds every texture
it names: the local ones its loader collects and those of other sources bound by
key, including a scene's environment textures (sky sphere, sky light, fog,
auto-exposure metering mask). A texture no mounted source holds, or that fails
to load, does not fail the asset: the load warns and the field shows the error
texture. `IAssetLoader::MakeTextureResourceKeyForAsset` returns
`ResourceKey::kError` for such a field.

---

## Caching and concurrency

- Assets and resources are cached by their source-qualified identities.
- In-flight request deduplication ensures concurrent loads of the same identity
  join a single underlying task. Cancelling one waiter leaves the others
  running. An operation is not cancelled by its waiters: when they all leave, it
  still completes or fails, publishes what it decoded, then releases its
  identity. A new request that arrives meanwhile cannot join it; it waits for
  the operation to end, then takes the published result or starts a new
  operation. `Stop()` ends operations through the closed release queue.
- Binding and cache publication run on the owner thread. Published bindings are
  immutable and own their child lifetimes; cached reads do not rebuild them.
- Final pointer destruction queues an allocation-free return. See
  [ownership and release processing](identity-ownership-and-caching.md#release-processing).

---

## References

- `Oxygen/Content/Constants.h` (source-id segregation constants)
- `Oxygen/Content/LoaderContext.h` (decode contract)
- `Oxygen/Content/Internal/DependencyCollector.h` and
  `Oxygen/Content/Internal/ResourceRef.h` (decode/publish dependency handoff)
