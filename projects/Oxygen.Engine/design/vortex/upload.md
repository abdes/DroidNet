# Renderer upload

Upload owns CPU-to-GPU data preparation and transfer. Existing planning and
coordinator APIs remain the foundation; immutable texture initialization adds a
bounded path for renderer-owned lookup products.

**Status:** built.

Read: [immutable initialization](#immutable-texture-initialization),
[async ownership](#async-request-ownership),
[result ownership](#result-ownership),
[consumer maintenance](#consumer-maintenance),
[ordering and versioning](#ordering-and-versioning),
[frame retirement](#frame-retirement), [C++ guidance](../../rules/cpp.md).

## Immutable texture initialization

**Implementation home:** `UploadCoordinator::PrepareImmutableTexture2D` prepares
the move-only `Vortex/Upload/ImmutableTextureUpload` recording object. Shared
row packing belongs to `TextureUploadPlan::Pack2D`. Its production users are
[`IblBrdfResources::Prepare`](../../src/Oxygen/Vortex/Environment/Internal/IblBrdfResources.cpp)
and
[`BrdfEnergyResources::Prepare`](../../src/Oxygen/Vortex/Lighting/Internal/BrdfEnergyResources.cpp).
Both LUT generators, formats, dimensions and service publication fields are
unchanged.

- Accept a newly created managed 2D texture, explicit source subresources/row
  pitches and allocation-budget/debug context. Preparation returns a move-only
  upload object owning the packed staging and destination registrations;
  `Record(CommandRecorder&)` records it. The caller obtains the producer
  `CompletionReceipt` from `SubmitWithReceipt`. S7 supports the two existing 2D
  LUT consumers; 3D/cube upload remains with `UploadCoordinator`. Initialize
  full selected subresources using the canonical destination footprint. Boxed
  updates are rejected; source rows may have their own pitch.
- `TextureUploadPlan::Pack2D` replaces the local `PackTexture2DToStaging` in
  [`UploadCoordinator.cpp`](../../src/Oxygen/Vortex/Upload/UploadCoordinator.cpp)
  and uses `UploadPlanner::PlanTexture2D` layouts. The coordinator calls the
  same packer; keep its existing tickets, queues, cancellation and 3D behavior
  unchanged.
- Separate preparation/recording from submission: the caller owns the explicit
  graphics-queue recording, diagnostic scope and timing-failure handling. The
  helper retains managed source/destination registrations in that recording,
  records copies and final SRV transitions, and keeps CPU source bytes only
  through packing. Final transitions remain inside the measured upload scope.
- The initialization owner publishes a candidate only for `kSubmitted` with a
  valid receipt. Discard/rejection leaves it unpublished and retryable;
  uncertain submission follows existing Graphics fault handling. Consumers
  attach the registration and record the producer dependency without a CPU wait.
- `ForwardLightPublisher` retains the BRDF-energy product beside its existing
  `LightingFrameBindings`. Deferred, base and translucent recordings attach its
  registration and producer receipt. CPU ownership does not enlarge the shader
  ABI. Lighting's allocation budget and failure classification remain intact.
  Complete products are cached; stable frames allocate no upload staging and
  issue no LUT upload. There is no new global cache.

**Checks:** pitched/short/overflowing source rows, padding,
setup/view/allocation failure, discard, rejected/uncertain submission, retry and
backend close. Read back both real LUTs exactly and execute both lighting
consumers after releasing initialization CPU temporaries. Exercise existing
2D/3D/coordinator regressions.

## Async request ownership

`SubmitAsync` owns its request and staging-provider handle; `SubmitManyAsync`
owns the request vector and provider. Both remain lazy: packing and submission
start when the coroutine executes. Source byte views remain borrowed through
packing; an owning producer capture can carry source storage with the request.
Producers are const-callable and receive a writable staging span. Each copy
recording retains its staging backing and destination through Graphics
completion, independently of coroutine/provider lifetime. Cancellation remains
prompt; partial batch failure cannot release resources still used by the GPU.
Ticket results are published before waking coroutine consumers outside the
tracker lock.

`Shutdown` drains ticketed submissions. Prepared immutable uploads belong to
their caller's recording and retire through Graphics submission receipts.

## Result ownership

`UploadTicket` owns a retained CPU result record and exposes identity, fence,
nonblocking result lookup, cancellation and waiting. Copies share that record;
there is no frame expiry or manual release call. Dropping the last copy releases
only CPU metadata. The record owns no Graphics object, destination or staging
allocation: existing recording holds and Graphics/Nexus retirement protect GPU
resources independently.

One `make_shared` allocation creates the record, replacing the tracker's former
map-node allocation. Copying, polling, cancellation and frame progress allocate
nothing. All records refer to one shared coordinator timeline; success is
derived from its monotonic completed fence, without a registry or per-frame
ticket scan. Numeric ticket IDs are diagnostic identifiers, never authority to
query another coordinator. Tracker and coordinator ownership is non-movable.
`UploadTicket` declarations remain C++20-compatible.

Terminal precedence is explicit failure/cancellation, observed GPU success, then
tracker shutdown for unfinished work. Closing the timeline never advances the
GPU fence. Completed results remain readable after the coordinator is destroyed;
unfinished results report shutdown. Cancellation does not undo submitted copies
or shorten GPU-resource retention.

Record allocation occurs after the submitted-fence highwater has advanced, so
allocation failure cannot hide issued work from shutdown. Highwater updates use
max, including out-of-order registrations. Remove whole-tracker pending scans
and frame-slot cleanup; shutdown waits on physical submission highwater.

Blocking result waits may return cancellation. Asynchronous GPU-completion waits
retain tickets before lazy execution and wait for the real fence or timeline
close; logical cancellation alone does not satisfy a physical wait. Batch
coroutines own their ticket vector. Progress, close and asynchronous waits run
on the upload-owner thread; notifications resume coroutines inline and retain
the timeline across reentrant owner destruction. Unchanged progress sends no
notification. Polling, cancellation and blocking result waits are thread-safe.
Resumed coroutine work is not represented as constant-time polling.

## Consumer maintenance

`SceneRenderer::BeginFrame` runs once per frame sequence and slot, so an
offscreen render inside a host frame shares the host's frame start; each render
call resets only its own view family. It advances InitViews resource maintenance
even when there are no scene views. InitViews guards the frame sequence/slot so
standalone restoration and view preparation cannot spend the same budget twice.
Environment and post-process retirement run first, releasing their frame leases.

Texture `OnFrameStart` accepts evictions, retires bounded resource/completion
work and discards stale decoded uploads. `EnsureFrameResources` submits uploads
and retries loads only when a view needs them. Geometry submission, transform
and draw resets, and scene collection remain in view preparation. The
sky-cubemap and exposure-mask binders use the same maintenance/demand split.

| Work                                      | Default per-frame limit |
| ----------------------------------------- | ----------------------: |
| Geometry completion visits                |                     128 |
| Geometry LOD reclamations                 |                      64 |
| Texture completion visits                 |                     128 |
| Texture eviction visits                   |                      64 |
| Decoded texture cleanup/submission visits |                128 each |

Completion queues contain pending work only and rotate unready items without
allocation. Every visit counts, including stale and pinned items. Handle/content
revision and ticket identity checks prevent late publication into replacements.
Owned ticket snapshots are built on demand; no resident-table scan maintains
them. Texture byte admission limits remain in force alongside the visit limits.

Geometry eviction replaces the composite asset/LOD identity map with one
asset-indexed collection of LOD handles; it does not add a second reverse
registry. Logical invalidation occurs when the render-thread owner accepts and
detaches a queued eviction, before reclamation or new geometry admission.
Detached old asset generations cannot admit new reads or publish late
completions, and their cleanup cannot erase a reload. Reclamation budgets count
resident LOD entries, not merely asset events. Existing Nexus handle generations
and Graphics deferred release remain the physical lifetime authorities. Texture
eviction work captures the entry identity at acceptance; delayed duplicates
cannot evict a reload. A texture that somebody holds stays, and is evicted when
nobody does. Prepare deferred actions before releasing registry or entry
ownership; failed preparation retains the work for retry.

Graphics owns
[view indexing](../../src/Oxygen/Graphics/Common/README.md#view-indexing-and-removal)
and
[descriptor lifetime](../../src/Oxygen/Graphics/Common/README.md#descriptor-lifetime).
Removal touches owned views only. TextureResidency publishes a new index per
texture version ([ordering and versioning](#ordering-and-versioning)).

Tracy scopes separate geometry acceptance/reclamation/completion and texture
eviction/publication. Measure native scene replacement and viewless cleanup;
reproducible CPU baselines isolate registry unrelated-resource growth,
equivalent-view fanout and a 4,096-asset geometry unload. Frame maintenance
polls completion and uses deferred release; GPU draining belongs to shutdown.

**Checks:** delayed polling across arbitrary frame cycles; ticket copies/moves
and coordinator close; independent timelines with equal numeric IDs;
cancellation versus physical completion; allocation failure after submission;
highwater after all tickets are dropped; pending-only budget fairness; paused
views; stale completion after reload; large multi-LOD eviction and existing
texture leases. Replay the editor's automatic publication and scene replacement
workflow.

## Ordering and versioning

Data a frame reads is complete before the frame reads it and is never rewritten
while an earlier frame may still read it.

- **Rows that stay.** `MaterialResidency` hands the rows that changed to
  [`RowWritePass`](../../src/Oxygen/Vortex/Passes/RowWritePass.h), once in a
  frame, after all views are prepared. A shader writes them to their places, in
  a command list of its own on the graphics queue, before the frame's first
  pass. Queue order orders them before every reader, and D3D12 serializes
  separate submissions on one queue, so writing a row in place cannot race an
  earlier frame. When nothing changed there is no command list, and when the
  rows cannot be written no view of the scene is drawn. The transfer queue is
  reserved for producers that publish only after their ticket completes
  (textures, geometry).
- **Buffer growth.** `PersistentStructuredBuffer` grows into a new buffer with
  new descriptors, which gets a copy of the old contents in the same command
  list. The new index is published only when this list was submitted. The old
  buffer and its descriptors retire together through Graphics retirement.
  Callers never send rows again after growth; the in-place `Replace` path does
  not exist.
- **Texture versions.** Each loaded texture version has its own descriptor; a
  replaced version retires with its descriptor through Graphics retirement.
  Placeholder and error bindings are shared, one per shape (2D, cube, 2D array),
  and an entry falls back to the binding of its own shape. Consumers read the
  current index when they publish: `MaterialResidency` sends a material again
  whose texture indices changed, and per-frame bindings read the index each
  frame.
- **Transient records.** Per-frame records (view constants, view-frame bindings,
  pass inputs) are written once into the current frame partition of a shared
  staging ring; a later write in the same frame takes a new range, so work
  recorded against an earlier record keeps reading it.
  `TransientStructuredBuffer` publishes such records as structured SRVs and
  `TransientConstantBuffer` as root-CBV records bound by GPU address. Both place
  records with `StagingProvider::AllocateAligned` (stride or 256-byte placement)
  and recycle with the ring's frame slot.
- **Size of the ring.** It grows when a frame needs more, such as when a scene
  is loaded. When 120 frames in a row need at most a quarter of it, it shrinks
  to twice of what they needed. It does not wait for a frame without any use,
  since each frame has records in it.
- **Texture staging.** `SubmitTexture2D` and `SubmitTexture3D` place their
  staging with `AllocateAligned` at `placement_alignment` (512 bytes, the D3D12
  placed-footprint rule). The planner aligns region offsets relative to the
  allocation, so the allocation itself starts on a placement boundary whatever
  the ring alignment and earlier allocations in the partition.
- **Retirement.** Releasing a shader-visible resource uses Graphics retirement,
  which unregisters views and releases the resource after the frames that could
  read it complete. Immediate unregistration is reserved for resources never
  published to shaders and for shutdown.

## Frame retirement

`UploadCoordinator::OnFrameStart` runs after `Graphics::BeginFrame`, which waits
for the recycled slot across every queue. This protects staging partition reuse.
The coordinator polls the upload queue's completed fence; it never flushes newer
work merely to retire uploads. Device-loss fence values close unfinished results
as device-lost; they never publish successful completion.

`Shutdown` polls until the last ticketed submission completes, including work
whose result tickets were dropped or canceled. Its timeout bounds that wait;
ordinary frame retirement does not wait for unrelated queued work.
