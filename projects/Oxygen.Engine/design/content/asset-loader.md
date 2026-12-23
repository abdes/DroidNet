# Asset loader

- **Purpose:** How a request for cooked content becomes a decoded object while
  the engine keeps running, and what the caller can rely on.
- **Status:** Built. A bug breaks the threading rule:
  [#144](https://github.com/abdes/DroidNet/issues/144).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits) · [Proof](#proof)

A game asks for a scene and gets it back with everything it needs to be used,
while its frames continue. One thread owns the loader and everything it shares.
Other threads and the disk only turn bytes into objects that nobody else can see
yet, and they report the names of what else is needed instead of loading it. The
same content asked for twice is loaded once, from one fixed state of the mounts.
An object is handed out complete or not at all, except that a texture that
cannot be loaded is replaced by the error texture. The loader stops at decoded
objects in memory: it never touches the GPU.

## Why

A player walks from a street into a courtyard. The courtyard is a scene of two
hundred crates, barrels and walls. Many of them share the same wood, and the
wood uses the same two images. The disk is slow, and the street must keep moving
at full rate while the courtyard arrives.

If the game reads the courtyard where it draws, the street freezes for as long
as the disk takes. If it reads on other threads without rules, two crates read
the same wood twice, and two threads change the list of what is loaded at the
same moment.

The rest of the day is not tidy either. The player turns back before the
courtyard is there. A patch is mounted while half of it is loaded, and the
crates must not come from the old version with wood from the new one. The file
of the wood is missing. One image is damaged. The player quits in the middle.

In scope: everything between the request for cooked content and the decoded
object, or the reason why there is none. This covers assets and resources of
mounted paks and loose cooked roots, resources decoded from cooked bytes that
the caller holds, and queries that read mounted content without loading it.

Out of scope, and who owns it:

| Subject                                                     | Owner                                                                                                      |
| ----------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------- |
| Turning source formats (PNG, glTF, FBX) into cooked content | The [Cooker](../../src/Oxygen/Cooker/Docs)                                                                 |
| GPU upload and residency                                    | [Vortex](../../src/Oxygen/Vortex/Upload), as the [content model](content-model.md#explicit-non-goals) says |
| Which mount wins, and what a mount must satisfy             | [Patch resolution](patch-resolution.md)                                                                    |
| How cooked folders are published, replaced and retired      | [Loose cooked content](loose-cooked-content.md#published-generations)                                      |
| How long an object lives, and who keeps it alive            | [Identity, ownership and caching](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md)         |
| The cache budget, trimming and eviction events              | [Eviction and residency](../../src/Oxygen/Content/Docs/eviction-and-residency.md)                          |

Hot reload and scheduling by priority are not part of this design. A request may
carry a priority and an intent; the loader records them, merges those of
requests that share work, and passes them to the decoder. Nothing is ordered by
them.

## What happens

The person here is the developer of the game or tool that calls the loader.

| #   | Situation                                                                                            | What the caller does and sees                                                                                                                                                      |
| --- | ---------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | The player enters the courtyard                                                                      | Asks for the scene once. Frames continue. Later the scene arrives, with its geometry, materials, scripts and textures loaded.                                                      |
| S2  | Two hundred crates share one wood                                                                    | Nothing special. The wood is read once, and every crate holds the same object.                                                                                                     |
| S3  | The player turns back                                                                                | Stops waiting. Others who wait for the same content are not affected. What was being loaded is finished and kept in the cache.                                                     |
| S4  | The player turns round again before that work has ended                                              | Asks again and gets the object. The request waits for the work in progress and uses its result.                                                                                    |
| S5  | No mount holds the scene                                                                             | Gets null. This is an answer, not an error: the caller decides whether it matters.                                                                                                 |
| S6  | The scene itself is damaged, or its file cannot be read                                              | Gets an error that says which rule the bytes break, or what the system reported. Recooks the content or repairs the disk.                                                          |
| S7  | The wood is missing or damaged                                                                       | Gets an error that names the crate's geometry and, inside it, the wood and its cause. No half-loaded courtyard is handed out. After a mount supplies the wood, asking again works. |
| S8  | One image is missing or damaged                                                                      | Gets the courtyard. The log has a warning, and the wood shows the error texture.                                                                                                   |
| S9  | A patch is mounted while the courtyard loads                                                         | Gets the courtyard as it was mounted when the load started. The next request sees the patch.                                                                                       |
| S10 | A folder is mounted again after a new cook, or the mounts are cleared, while content is read from it | Gets null for what was being read from it. Asks again.                                                                                                                             |
| S11 | The host replaces all mounts at once                                                                 | Stops asking, waits until the loader is idle, then commits the new set. Committing too early is refused, and the old mounts stay.                                                  |
| S12 | One image is larger than all the memory that loads may use together                                  | Nothing special. It loads alone, and other images wait.                                                                                                                            |
| S13 | A tool holds cooked bytes that are in no mount                                                       | Takes a key from the loader, gives the bytes, and gets the decoded resource under that key.                                                                                        |
| S14 | A tool lists the scenes, or shows the node tree of one                                               | Gets the answer without loading geometry, materials or textures.                                                                                                                   |
| S15 | The player quits in the middle                                                                       | Stops the loader. Each pending request ends as cancelled, and each pending callback gets null. Nothing is published any more.                                                      |
| S16 | A load is asked for before the loader is active, or after it stopped                                 | Gets an error at once, and no load starts.                                                                                                                                         |
| S17 | The loader is called from another thread                                                             | The process stops with a message. This is a mistake in the program, not a condition to handle.                                                                                     |

## The idea

**Workers produce private objects and lists of names; one thread turns names
into objects and publishes them.**

What follows:

- Shared state has one writer. The cache, the mounts and the bindings need no
  locks, and a caller never sees them half-changed.
- A decoder cannot start a load, wait for one or see the cache. It can run on
  any thread, twice, or for nobody, and the only effect is time.
- A dependency is loaded by the same path as a request of the caller. Sharing,
  failure and cancellation work the same at every depth, so there is one
  mechanism to understand.
- Whatever is published is complete, because its dependencies were acquired
  first.

```mermaid
flowchart LR
  caller(["Caller"]) -->|asks by key| loader
  subgraph own ["The owning thread"]
    loader["Loader"] --> table["Operation<br/>table"]
    loader --> cache[("Content<br/>cache")]
  end
  subgraph off ["Pool and disk"]
    source["Content<br/>source"] -->|bytes| decoder["Decoder"]
  end
  table -->|starts work| source
  decoder -->|object and names| loader
```

## Terms

- **Owning thread**: the thread that activated the loader. Until then it is the
  thread that constructed it.
- **Asset**: a cooked descriptor named by an `AssetKey`, such as a scene or a
  material. It can name other assets and resources.
- **Resource**: bulk data named by a
  [`ResourceKey`](../../src/Oxygen/Content/ResourceKey.h), such as an image or a
  vertex buffer. It names nothing, so it is always a leaf. The loader issues the
  key, which is valid within the life of that loader only.
- **Object**: a decoded asset or resource in memory.
- **Content source**: one opening of a mounted pak or loose cooked root.
- **View**: the ordered mounts as they were at one moment. It never changes.
- **Request**: one call that asks for an object.
- **Operation**: the work that produces the object of one identity. Several
  requests can wait for one operation. It is _running_ until it ends by
  publishing or by failing.
- **Identity**: which object is meant: the source and the key, and for an asset
  that binds through the mounts, the view too. The
  [identity contract](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md#identities)
  defines it.
- **Dependency**: an asset or a resource that an asset needs. All are
  _required_, except textures, which are _optional_.
- **Decode**: turn cooked bytes into an object that only the operation can see.
- **Publish**: place a complete object in the cache and give it to those who
  wait.
- **Bindings**: the dependencies an asset acquired, frozen when it is published.

## Design

### Parts

| Part                                                                          | Module  | It decides                                                            | It refuses to                                              |
| ----------------------------------------------------------------------------- | ------- | --------------------------------------------------------------------- | ---------------------------------------------------------- |
| [Loader](../../src/Oxygen/Content/AssetLoader.h)                              | Content | What a request means, what an asset is bound to, when it is published | Work for another thread, or expose where content is stored |
| [Operation table](../../src/Oxygen/Content/Internal/InFlightOperationTable.h) | Content | Whether work for an identity exists and can be joined                 | Hold a second operation for one identity                   |
| [Resource pipeline](../../src/Oxygen/Content/Internal/ResourceLoadPipeline.h) | Content | How a resource gets from a key, or from given bytes, to the cache     | Load a dependency: a resource has none                     |
| [Payload budget](../../src/Oxygen/Content/Internal/PayloadBudget.h)           | Content | When a payload may be read                                            | Let a later load overtake an earlier one                   |
| [Decoder](../../src/Oxygen/Content/LoaderFunctions.h), one for each type      | Content | Whether the bytes are valid, and what they depend on                  | Call the loader, or touch the GPU                          |
| [Content source](../../src/Oxygen/Content/Internal/IContentSource.h)          | Content | Where the bytes of a key are                                          | Say which source wins                                      |
| [Scene queries](../../src/Oxygen/Content/Internal/SceneCatalogQueryService.h) | Content | What a mounted scene holds, from its descriptors                      | Load or cache an object                                    |
| [Content cache](../../src/Oxygen/Core/AnyCache.h)                             | Core    | Whether an object is still in memory                                  | Know where it came from                                    |

The loader runs its waiting work as
[coroutines](../../src/Oxygen/OxCo/README.md) on the owning thread, blocking
work on the [thread pool](../../src/Oxygen/OxCo/Docs/thread-pool.md) of the
host, and awaited reads through the
[IO driver](../../src/Oxygen/Serio/Docs/async-io.md) of the host's event loop.

### Threads

| Thread                                   | What happens there                                                                     |
| ---------------------------------------- | -------------------------------------------------------------------------------------- |
| Owning thread                            | Every public call, every callback, resolving keys, acquiring dependencies, publishing  |
| Thread pool                              | Opening and reading descriptors, checking their hashes, decoding, the reads of a query |
| The device, awaited on the owning thread | Reading payloads                                                                       |

- With an event loop, every file read that a load or a query needs happens off
  the owning thread: on the thread pool, or through the source's asynchronous
  device.
- Decoders run on the thread pool only. The state they get stays valid for the
  call, and they keep none of it.
- Ownership binds when the loader is activated. The thread that constructs the
  engine is often not the one that runs its frames.
- Loads need the thread pool of the
  [configuration](../../src/Oxygen/Content/AssetLoader.h). Without it a load
  fails at once: it never falls back to blocking the owning thread. Without an
  event loop, awaited reads block that thread. This is for a tool or a test that
  has no frames to keep, never for the engine.

Mounting is separate from loading. A direct mount does its reading on the
calling thread; a set prepared with `PrepareMountsAsync` does not.
[Admission](content-model.md#admitting-cooked-content) says what each reads and
refuses.

### Asking for content

The contract is in [`IAssetLoader.h`](../../src/Oxygen/Content/IAssetLoader.h)
and [`AssetLoader.h`](../../src/Oxygen/Content/AssetLoader.h). There are two
forms:

- **Awaited:** `LoadAssetAsync<T>` and `LoadResourceAsync<T>`. The result is the
  object or null, and a failure is an exception.
- **With a callback:** the `StartLoad*` functions, for code that is not a
  coroutine. They only adapt the awaited form, so the two cannot differ in what
  they load.

Before a request:

- The caller is on the owning thread, and the loader is active and running. A
  request that breaks the second rule fails at once: with `std::runtime_error`
  before activation, and with `OperationCancelledException` after a stop.
- An asset can be asked for by key, which takes the one that
  [wins in the mounts](patch-resolution.md#assetkey-resolution), or by key and
  source, which takes that source or nothing. Only the asked asset is tied to
  that source. Its dependencies still follow the mounts.

After a request with a callback:

- The callback is called exactly once, on the owning thread, whether the load
  succeeds, fails or is cancelled.
- It gets null when there was nothing to load, and also when the load failed.
  The difference is in the log, where a failure is an error.
- It can run before `StartLoad*` returns, when the answer is already known. A
  caller sets up what the callback uses before it calls.
- It does not throw. The loader catches the failures of the load, not those of
  the callback.

The caller owns what it gets. Dropping the last copy of the pointer gives the
object back, from any thread. The loader does the accounting later, on its own
thread
([ownership](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md#owning-and-borrowed-access)).

### One operation for each identity

Before it starts work, a request looks in the cache, then in the operation
table. It starts an operation only when both have nothing. So however many
crates ask for the wood, it is read and decoded once, and each gets its own hold
on the same object.

An operation belongs to nobody who waits for it:

- A waiter that gives up leaves the others alone. When it was the last one, the
  operation still runs to its end and publishes, and the object is there if the
  player returns.
- The last waiter to give up is released only when the operation has ended. Its
  cancellation is not immediate, and code that must react at once does not wait
  for it.
- A request that arrives after the last waiter left cannot join. It waits for
  the end, then takes the published object, or starts a new operation when there
  is none.
- A failure reaches everyone who waited. It is not remembered: the next request
  tries again.

The cache can refuse an object. Those who waited still get it, and it is not
kept.

### Reading and decoding

An asset is small and a resource can be large, so they are read differently.

**Descriptors** are opened, read whole, checked against the hash they record,
and decoded in one piece of work on the thread pool. A descriptor that does not
match its hash is never decoded.

**Payloads** are awaited. The row that describes a resource comes from the table
that its mount opened. The payload then waits for room in the budget, is read by
the device without holding any thread, and is decoded on the pool. The room is
given back when the decode has ended. Loads get room in the order in which they
asked, so a large image is not starved by small ones. A payload larger than the
whole budget loads when nothing else is in flight.

**Decoders** promise to be pure. A decoder gets the
[context of its load](../../src/Oxygen/Content/LoaderContext.h): the bytes, the
references the descriptor declares, the identity of what it decodes and of its
source, and whether the host works offline. It returns one object or throws.

- It records what the object depends on in a
  [collector](../../src/Oxygen/Content/Internal/DependencyCollector.h), by
  identity only. Paths, readers and positions in a file never leave the decode,
  so nothing that outlives it can point into a source that is gone.
- It checks that it uses exactly the references that the descriptor declares.
  What the cooker declared and what the engine loads therefore cannot drift
  apart.
- It produces data in memory only. When the host works offline this is a strict
  rule: no GPU resource is created or touched.
- A tool can run a decoder with `parse_only`, without a loader. It then needs no
  collector. If one is given, a scene records its assets in it, and a geometry
  its materials, so the tool can list dependencies without loading them.

A decoder names a resource by its source, type and row (a
[`ResourceRef`](../../src/Oxygen/Content/Internal/ResourceRef.h)), because only
the owning thread can issue a `ResourceKey`.

### Dependencies

Back on the owning thread, the loader turns each recorded name into an object
with a request of its own, then freezes the results as the asset's bindings and
publishes it. From then on:

- The bindings own the dependencies for as long as the asset lives. They are the
  only record of what depends on what. Nothing else has to be kept in step with
  them, and code that asks an asset for a dependency gets the bound one,
  whatever is mounted by then.
  [Loading and dependencies](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md#loading-and-dependencies)
  lists what each type binds.
- Dependencies that do not need each other load together, so their reads overlap
  on the device.
- An asset tries each distinct dependency once, even when it names it many
  times.
- When a required dependency fails, the asset fails. The failure is reported
  after the operations that only this asset waited for have ended. Their objects
  stay in the cache, where the next attempt finds them.

A scene binds the assets that its own nodes name, and those that its changes to
instances name. The scenes it instances and the input contexts it starts are
loaded when the scene is instantiated: a missing one is then a problem of that
instance, not of the whole scene. The load also finds the one physics sidecar
that targets the scene in its view and records which one it is; the caller loads
it as an asset of its own.

**Textures are optional.** An asset holds every texture it names, its own and
those of other sources, including the environment textures of a scene: sky
sphere, sky light, fog and the metering mask of the exposure. A texture that no
mount holds, or that fails to load, produces a warning. The fields that name it
show the error texture: `MakeTextureResourceKeyForAsset` returns
`ResourceKey::kError` for them. A field that names no texture gives no key.

### Mounts and views

A request with a callback fixes its view before the call returns, and an awaited
one when it starts to run. Every dependency, at every depth, resolves in that
view. Mounting, replacing or retiring a source changes what later requests find.
It never mixes two states of the mounts in one load and never rebinds an object
that exists.

A caller that loads several things that belong together, such as a scene and
then its physics sidecar, takes a scope with `BeginLoadScope` and passes it with
each request. They then share one view. A scope belongs to one loader between a
start and a stop, and is refused elsewhere.

What happens to a load whose source leaves the mounts depends on whether the
bytes can still be trusted:

- A retired or replaced generation never changes, so the load completes from it.
- A plain folder or a pak that is mounted again or cleared loses its read access
  at once. The loader checks the access again before it publishes, and the load
  ends with null instead of publishing bytes that may have been overwritten.

A host that replaces all mounts first stops asking for content, then awaits
`WaitForPendingLoadsAsync`. That wait covers every accepted request, its
dependencies, its callback, and the loads that callbacks start. Stopping or
cancelling is not a substitute, because reads can still be running. Committing
the prepared set while a request is open is refused.
[Published generations](loose-cooked-content.md#published-generations) describes
the exchange itself.

### Bytes that the caller provides

`LoadResourceAsync` and `StartLoad*` also take `CookedResourceData<T>`: the
cooked bytes of a texture, a buffer or a script, and the key under which the
result is cached. This serves tools, demos and tests, and content that a program
makes at run time.

- The key comes from `MintSyntheticTextureKey`, `MintSyntheticBufferKey` or
  `MintSyntheticScriptKey`. The key of a mounted resource is refused with null,
  so provided bytes can never replace mounted content.
- `StartLoad*` copies the bytes before it returns. An awaited load copies them
  when it starts, so they must live until then.
- A key stands for one product. While its object is cached, a load under the key
  returns that object and ignores the bytes.
- The key stays valid for the life of the loader. After the object is evicted,
  giving the bytes again brings it back under the same key.

After the bytes are taken, the path is the one of any resource: budget, decode,
publish.

### Queries

A query answers a question about mounted content without loading it. The rule is
the one of loads: what reads files is asynchronous, and what is synchronous
answers from memory.

- `ReadMountedSceneHierarchyAsync`, `ReadMountedSceneNodeAsync` and
  `EnumerateMountedInputContextsAsync` read descriptors on the thread pool,
  through the view captured when they start. The two scene reads also exist with
  a callback. That callback gets nothing when the read fails.
- `EnumerateMountedScenes` answers from the indexes of the mounts.
  `FindPhysicsSidecarAssetKeyForScene` answers from the bindings of a loaded
  scene.

A query publishes nothing and keeps nothing in the cache. A scene that no mount
holds, or that cannot be read, gives no result. When it is only an instance
inside the scene that was asked for, the result reports it and holds the rest. A
query is not a load: `WaitForPendingLoadsAsync` does not wait for it, and it
does not need to, because the query holds its own view.

### Starting and stopping

`Stop` ends the current run of the loader in one step: from that moment nothing
can be published and no dependency can be started. It does not interrupt a
worker or take a buffer from the device. Running operations reach their next
step, find the run closed, and end.

- A request that waits gets `OperationCancelledException` when its operation has
  ended, and a callback gets null. A new request fails at once.
- The cache is emptied. Objects that callers still hold stay valid, because
  their memory belongs to the pointers
  ([release processing](../../src/Oxygen/Content/Docs/identity-ownership-and-caching.md#release-processing)).
- `Run` opens a new run. Work of the old one can never publish into it, even
  when it finishes late.

### Failure contract

A load that has nothing to load completes with null. This is not a failure:

- an asset that no mount of the load holds, or that the source asked for does
  not hold;
- a resource key that the loader did not issue, or that names another resource
  type;
- a source whose read access was revoked before the load ended.

A load that fails ends with an exception. There are four kinds, because each
asks for another action:

| Exception                                                                               | Meaning                                                                                                                                                      | Who acts                                  |
| --------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ | ----------------------------------------- |
| [`data::CookedFormatError`](../../src/Oxygen/Data/CookedFormatError.h)                  | A cooked file breaks a rule of its format. `Defect()` is the rule, and `Failure()` the [family a caller acts on](content-model.md#admitting-cooked-content). | Whoever cooks: recook or replace the file |
| [`content::ContentLoadError`](../../src/Oxygen/Content/ContentLoadError.h)              | The files follow their formats, but the engine refuses the content, or the mounts cannot satisfy it. `Failure()` is one of the codes below.                  | The author, or whoever chose the mounts   |
| `std::system_error`                                                                     | A file could not be opened or read.                                                                                                                          | Whoever runs the machine                  |
| [`OperationCancelledException`](../../src/Oxygen/Content/OperationCancelledException.h) | The loader stopped.                                                                                                                                          | Nobody                                    |

| `ContentLoadFailure` | Meaning                                                                                                                                                                                                                                             |
| -------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `kContentInvalid`    | The content breaks a rule of the engine. Examples: an unknown input slot, a mapping without an action, an action without a name, invalid script parameters, an unknown generator of a procedural mesh, a view that draws nothing, a nil surface ID. |
| `kDependencyMissing` | A required dependency is in none of the load's mounts.                                                                                                                                                                                              |
| `kDependencyFailed`  | A required dependency failed its own load.                                                                                                                                                                                                          |
| `kReferenceInvalid`  | A reference resolves to content of another kind.                                                                                                                                                                                                    |
| `kBindingFailed`     | The mounts hold content that cannot be bound to the asset, such as two physics sidecars that target one scene.                                                                                                                                      |

For `kDependencyFailed` the error of the dependency is nested, at every level
down to the cause, and its message ends the message of the dependent. One line
of the log therefore names the whole chain. The engine builds without RTTI, so
code reaches the cause by catching `std::nested_exception`; `dynamic_cast` and
`std::rethrow_if_nested` are not available.

Null for a missing asset and an error for a missing dependency are the same fact
seen from two sides. The caller who asks can live with "not there". The asset
that needs it cannot.

### Walk through: the courtyard loads

The courtyard has two crates here. Both use one geometry, which needs a vertex
buffer and the wood; the wood needs one image.

```mermaid
sequenceDiagram
  participant D as Device
  participant L as Owning thread
  participant P as Thread pool
  Note over L: 1. game starts the<br/>scene and goes on
  L->>P: 2. scene descriptor
  P-->>L: scene, geometry key
  L->>P: 3. geometry descriptor
  P-->>L: geometry, two names
  par
    L->>D: 4. buffer payload
    D-->>L: bytes
    L->>P: decode buffer
    P-->>L: buffer
  and
    L->>P: 4. wood descriptor
    P-->>L: wood, image name
    L->>D: 5. image payload
    D-->>L: bytes
    L->>P: decode image
    P-->>L: image
  end
  Note over L: 6. publish wood,<br/>geometry, scene
  Note over L: 7. callback gets<br/>the scene
```

1. The loader fixes the view, finds the newest source that holds the scene, and
   returns. The game draws its next frame.
2. A worker reads, checks and decodes the scene. It reports one geometry key,
   because both crates name the same one.
3. The geometry is a request like the first. Beside it, a worker looks for the
   physics sidecar of the scene.
4. The geometry reports a buffer and a material. They do not need each other, so
   they start together. Had another scene already asked for this wood, the
   request would join that operation here.
5. The image waits for room in the budget, then for the device. No thread waits
   with it.
6. Each object is published once all it needs is bound: the image and the buffer
   first, then the wood, the geometry and the scene.
7. The game gets the scene, on the thread that draws. Everything the crates need
   is in memory.

### Walk through: the wood is missing

The same courtyard, but no mount holds the wood.

```mermaid
sequenceDiagram
  participant D as Device
  participant L as Owning thread
  participant P as Thread pool
  Note over L: 1. game starts the<br/>scene and goes on
  L->>P: scene, then geometry
  P-->>L: buffer, wood names
  L->>D: 2. buffer payload
  Note over L: 3. no mount holds<br/>the wood
  D-->>L: bytes
  L->>P: decode buffer
  P-->>L: 4. buffer
  Note over L: 5. geometry fails,<br/>then the scene
  Note over L: 6. callback gets<br/>null
```

1. The scene and the geometry are read and decoded as before. Neither is
   published yet.
2. The buffer starts to load.
3. The view does not hold the wood. The geometry cannot be complete, so its load
   fails with `kDependencyMissing`.
4. Only the geometry waited for the buffer. That operation still runs to its
   end, and the buffer stays in the cache.
5. The geometry ends with its error. The scene ends with `kDependencyFailed`,
   and the geometry's error is nested in it.
6. The log names the geometry and the wood, and the callback gets null. An
   awaited load gets the exception instead.

The game can mount a source that holds the wood and ask again. The new request
has a new view, nothing of the failure was kept, and the buffer is not read
again if its source is still mounted and the cache still holds it.

## Decisions

| #   | Decision                                               | Reason                                                                                                                                                                            | Rejected                                                                                                                                                                                                   |
| --- | ------------------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | Loads are asynchronous only                            | The owning thread runs the frames, and a disk read stops them.                                                                                                                    | Read on the calling thread, the simplest way. A blocking fallback when there is no pool: the host would find its missing pool as a stutter, not as an error.                                               |
| D2  | One thread owns all state                              | One writer makes the state correct without locks, and callbacks arrive where the game can use them.                                                                               | Locks around the cache, the mounts and the bindings: every caller would have to reason about changes between two calls.                                                                                    |
| D3  | Decoders are pure and record names                     | A decode cannot re-enter the loader from a worker. It has no effect to undo, so sharing and cancelling it are safe.                                                               | Let a decoder load what it needs: shorter to write, but workers would wait for workers and would change shared state.                                                                                      |
| D4  | Only identities leave the decode                       | An identity cannot dangle. Paths, readers and offsets belong to one opening of a source.                                                                                          | Hand over positions in files to save a lookup: caches and bindings would then depend on open files.                                                                                                        |
| D5  | An operation runs to its end without waiters           | It always releases its identity, so the content can be asked for again.                                                                                                           | Cancel it with its last waiter. Its cleanup would run only when its frame is destroyed, which the table that must be cleaned keeps alive: the identity would stay blocked until the loader stops.          |
| D6  | Payloads are awaited, descriptors are read on the pool | Payload reads overlap on the device without one blocked thread for each. A descriptor is one small read between an open, which blocks, and a decode, which needs the pool anyway. | Read all on the pool: the number of threads would limit the reads in flight. Await all: [one awaited read is no faster than a blocking one](../../src/Oxygen/Serio/Docs/async-io.md#awaiting-or-blocking). |
| D7  | The budget counts bytes and serves in order            | Bytes are what can exhaust memory, and order means that every load gets its turn.                                                                                                 | Limit the number of loads: a few large images would still fill the memory. Serve whatever fits: small loads could starve a large one.                                                                      |
| D8  | One view for a whole load                              | A patch replaces a set of assets that belong together.                                                                                                                            | Resolve each dependency in the current mounts: a courtyard could get crates of one version and wood of another.                                                                                            |
| D9  | The bindings are the only record of dependencies       | What owns a dependency is what records it, so the two cannot disagree.                                                                                                            | A separate dependency graph: a second copy to keep in step at each load, release and eviction.                                                                                                             |
| D10 | Textures are optional, all else is required            | An object with the error texture can be drawn and shows where the fault is. One without its buffer or its material cannot be used as authored.                                    | Fail on any missing input: one lost image would remove the courtyard. Tolerate all: every user of an asset would have to check every part of it.                                                           |
| D11 | Failures are types and codes, with their cause nested  | A program and a test can tell damaged content from missing content.                                                                                                               | One exception with a text: only a person can read it, and it changes with its wording.                                                                                                                     |
| D12 | Ownership binds at activation                          | A host can construct the engine on its interface thread and run it on another.                                                                                                    | Bind at construction: the engine's own thread would then be refused.                                                                                                                                       |
| D13 | Callbacks adapt the awaited form                       | One path means one behaviour to define and test.                                                                                                                                  | A second path for callers without coroutines.                                                                                                                                                              |
| D14 | Requests do not name the kind of source                | The host decides at mount time between a pak and a folder. A game runs the same against both.                                                                                     | Separate calls for paks and folders: the choice would spread into all code that loads.                                                                                                                     |

## Limits

- **The owning thread** does the work that grows with the number of
  dependencies: resolving, binding, publishing. The only work there that grows
  with size is the copy of bytes that a caller provides. No measured figure
  exists for its cost per asset.
- **Payload memory:** at most 256 MiB of payloads are in flight by default
  (`payload_budget_bytes` in
  [`AssetLoaderConfig`](../../src/Oxygen/Content/AssetLoader.h)), or one larger
  payload alone. The bound holds from the allocation of the buffer until its
  decode has ended. Descriptors, and bytes that a caller provides, are outside
  it.
- **Number of loads:** there is no limit. A scene starts all its independent
  dependencies at once. Workers decode as many as the pool has threads, and the
  rest waits in the pool or in the budget.
- **Depth:** the chain of dependencies is as deep as the types allow: scene,
  geometry, material, texture. The types form no cycle, so a load cannot wait
  for itself. A new kind of dependency must keep this true.
- **Objects in memory** are bounded by the
  [cache budget](../../src/Oxygen/Content/Docs/eviction-and-residency.md#cache-budget-and-trim),
  which can trigger a trim after a publication. It is separate from the payload
  budget.

## Proof

All tests are automated and are in
[`Content/test`](../../src/Oxygen/Content/test). Unit tests check one part; the
others run a real loader with a thread pool over files that they write.

| #      | Given, when, then                                                                                                                        | Test                                                                                                                                                                                                                   |
| ------ | ---------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1     | Given a mounted material with an image, when it is loaded, then both are in memory and bound.                                            | `LoadAssetLooseCookedMaterialLoadsWithTexture` in [loading](../../src/Oxygen/Content/test/AssetLoader_loading_test.cpp)                                                                                                |
| S1     | Given a callback, when the load ends, then it was called once, on the owning thread.                                                     | `CallbackPublishesOnceAndDrainIncludesFollowup` in [async](../../src/Oxygen/Content/test/AssetLoader_async_test.cpp)                                                                                                   |
| S2     | Given a material that names one image in two fields, when it loads, then both fields have the same texture.                              | `LoadAssetLooseCookedMaterialLoadsWithTexture` in [loading](../../src/Oxygen/Content/test/AssetLoader_loading_test.cpp)                                                                                                |
| S2     | Given one published result, when two requests take it, then each has its own hold on one object. Unit test.                              | `SharedDecodeCreatesIndependentRequestControls` in [release queue](../../src/Oxygen/Content/test/ContentReleaseQueue_test.cpp)                                                                                         |
| S3, S4 | Given a load whose only waiter gave up during the decode, when it is asked for again, then the second request gets the object.           | `AssetLoadAfterCancelledWaiterCompletes`, `ResourceLoadAfterCancelledWaiterCompletes` in [async](../../src/Oxygen/Content/test/AssetLoader_async_test.cpp)                                                             |
| S5     | Given a key that no mount holds, when it is loaded, then the result is null.                                                             | `LoadAssetNonExistentReturnsNull` in [loading](../../src/Oxygen/Content/test/AssetLoader_loading_test.cpp)                                                                                                             |
| S6     | Given a scene that does not match its hash, when it is loaded, then the load fails with that defect.                                     | `LoadAssetRefusesASceneWithAStaleHash` in [scene](../../src/Oxygen/Content/test/AssetLoader_scene_test.cpp)                                                                                                            |
| S7     | Given a physics sidecar whose material is missing, when it is loaded, then it fails with `kDependencyMissing` and is not published.      | `MissingPhysicsMaterialFailsTheSidecar` in [physics](../../src/Oxygen/Content/test/AssetLoader_physics_test.cpp)                                                                                                       |
| S7     | Given a sidecar whose shape is refused, when it is loaded, then it fails with `kDependencyFailed` and the defect is nested.              | `RefusedShapeDescriptorFailsTheSidecar` in [physics](../../src/Oxygen/Content/test/AssetLoader_physics_test.cpp)                                                                                                       |
| S7     | Given two sidecars for one scene, when the scene is loaded, then it fails with `kBindingFailed`.                                         | `TwoSidecarsForOneSceneFailItsLoad` in [generation](../../src/Oxygen/Content/test/AssetLoader_generation_test.cpp)                                                                                                     |
| S8     | Given a scene whose fog names an absent texture, when it is loaded, then it loads and the field shows the error texture.                 | `MissingEnvironmentTextureShowsTheError` in [environment](../../src/Oxygen/Content/test/AssetLoader_environment_test.cpp)                                                                                              |
| S9     | Given a decode in progress, when its generation is replaced or retired, then the load completes from the old one.                        | `ReplacementRetainsAnInFlightSourceBeforeDecodeCompletes`, `RetireDuringALoadCompletesFromTheRetiredGeneration` in [generation](../../src/Oxygen/Content/test/AssetLoader_generation_test.cpp)                         |
| S9     | Given a loaded scene, when the source of its material is replaced, then it keeps its material and a new load gets the new one.           | `ExternalDependencyBindingsSurviveRootReplacement` in [generation](../../src/Oxygen/Content/test/AssetLoader_generation_test.cpp)                                                                                      |
| S10    | Given a geometry that waits for its material, when its folder is mounted again, then the result is null and nothing stays held.          | `RevocationDuringDependenciesReleasesTemporaryCheckouts` in [generation](../../src/Oxygen/Content/test/AssetLoader_generation_test.cpp)                                                                                |
| S11    | Given a callback that starts another load, when the host waits for the loader, then the wait ends after both.                            | `CallbackPublishesOnceAndDrainIncludesFollowup` in [async](../../src/Oxygen/Content/test/AssetLoader_async_test.cpp)                                                                                                   |
| S12    | Given payloads in flight, when a larger one than the budget asks, then it is served alone and nobody overtakes it. Unit tests.           | `ServesAnOversizedLoadAlone`, `GrantsWaitingLoadsInArrivalOrder`, `ALaterLoadDoesNotBargeAhead` in [payload budget](../../src/Oxygen/Content/test/PayloadBudget_test.cpp)                                              |
| S13    | Given cooked bytes and an issued key, when they are loaded, then the object is cached under the key.                                     | `LoadResourceFromBufferAsyncBufferResourceCachesDecodedResource` in [buffer](../../src/Oxygen/Content/test/AssetLoader_buffer_test.cpp)                                                                                |
| S13    | Given an unknown key or one of another type, when bytes are loaded under it, then the result is null and nothing is decoded.             | `CookedResourceRejectsUnknownAndWrongKindBeforeDecode` in [buffer](../../src/Oxygen/Content/test/AssetLoader_buffer_test.cpp)                                                                                          |
| S14    | Given scenes that instance others, when their hierarchy is read, then every node is listed, and an absent scene or a cycle is reported.  | `HierarchyListsNestedNodes`, `UnreadableInstancedSceneHasNoNodes`, `CycleEndsTheComposition` in [scene query](../../src/Oxygen/Content/test/AssetLoader_scene_query_test.cpp)                                          |
| S14    | Given a query with a callback, when it ends, then the callback runs on the owning thread.                                                | `BridgesCompleteOnTheOwningThread` in [scene query](../../src/Oxygen/Content/test/AssetLoader_scene_query_test.cpp)                                                                                                    |
| S15    | Given a decode in progress, when the loader stops, then the callback gets null, once.                                                    | `StopDuringDecodeCompletesWithNullAndReleasesCapture` in [async](../../src/Oxygen/Content/test/AssetLoader_async_test.cpp)                                                                                             |
| S15    | Given a decode in progress, when the loader stops and runs again, then the request is cancelled and nothing of the old run is published. | `StopDrainsDirectAssetDecodeAndPublication`, `StopDrainsDirectResourceDecodeAndPublication`, `StopDrainsDirectCookedResourceDecodeAndPublication` in [async](../../src/Oxygen/Content/test/AssetLoader_async_test.cpp) |

No test covers:

- **Threads:** that no file is read on the owning thread; a call from another
  thread (S17).
- **Preconditions:** a load before activation, without a pool or after a stop
  (S16); committing a mount set while a request is open (S11).
- **Sharing:** two separate requests for one asset at the same time (S2); a stop
  while several callbacks wait for one operation (S15).
- **Failures:** a file that cannot be read (S6); a missing geometry or material
  (S7); a texture that exists but is damaged (S8).
- **Mounts:** a patch mounted between the decode of an asset and the start of
  its dependencies (S9).
- **The whole loader on an event loop:** its tests have none, so their awaited
  reads are inline. `PayloadsAreAwaitedOnTheDriversLoop` in
  [pak source](../../src/Oxygen/Content/test/PakFileSource_test.cpp) checks the
  source alone.
- **Overlap:** that the reads of independent dependencies overlap. The proof
  belongs to [loading in parallel](../../plan/CL-01-parallel-loading.md).
