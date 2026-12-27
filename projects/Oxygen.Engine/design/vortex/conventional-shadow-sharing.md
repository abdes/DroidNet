# Conventional local-shadow sharing

## 1. Result and scope

Compatible views share one physical depth map for each local light, which is
drawn once. Each view retains its own light selection, shadow-reference mapping,
resolution decision, filtering, fade, and strength. Directional cascades and
contact-caster depth remain view-owned.

Use `ConventionalShadowTargetAllocator` for chunk placement, `ShadowSidesPass`
for depth production, `SceneLocalShadows` for which map is outdated and who
reads it, and `LocalShadowTables` for the GPU records. Extend these owners in
place. There is one local-shadow allocation/content path after migration.

The supporting Nexus contract is
[Slot retirement and completion-controlled reuse](../../src/Oxygen/Nexus/Docs/slot-retirement.md).

The required outcomes are:

- Partial overlap and different light-list orders share matching individual
  maps.
- Changing one light or caster invalidates only affected content variants.
- Removing a view does not unregister storage used by another view or recording.
- Delayed managed uses retain their resources until execution completes.
- Memory exhaustion reports the existing lighting-preparation failure. It does
  not drop requested shadows, reduce resolution, or wait for GPU space. The
  [still maps](gpu-scene/shadow-maps.md#when-a-light-has-two-maps), which only
  save time, are let go before that.
- At most one backend incarnation is active or retiring in a process.

## 2. Module and ownership boundaries

| Owner                     | Responsibility                                                                                                                                   |
| ------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------ |
| Graphics Common           | Managed registration, immutable registered views, recording use batches, submission outcomes, completion receipts, and final resource retirement |
| D3D12 / Headless          | Execute, signal, query completion, wait on another receipt, report device loss, and implement native lifetime retention                          |
| Backend loader            | One backend incarnation, close/reload exclusion, module ownership, and destruction ordering                                                      |
| Nexus                     | Slot generation, immediate logical retirement, and completion-authorized finalization                                                            |
| Vortex shadow service     | Which map is outdated, which one each view reads, map versions, publication, and whole-backing access ordering                                   |
| Existing shadow allocator | Resolution/projection chunks, physical layer placement, and budget admission                                                                     |

Graphics does not include or link Nexus. Vortex connects Graphics completion to
a Nexus retirement ticket held by its physical-slot owner. Opaque internal use
pins let Graphics retain Vortex state without knowing shadow types.

### 2.1 Required object graph

| Object                               | Owns                                                                             | Does not own                                                                     |
| ------------------------------------ | -------------------------------------------------------------------------------- | -------------------------------------------------------------------------------- |
| External registration/content lease  | Backend owner token and registration/map state                                   | Renderer or pass                                                                 |
| Registry managed entry               | Registration core and underlying resource                                        | External lease or strong Graphics owner                                          |
| Registration core                    | Native resource, registered views, descriptor allocations, registration identity | Graphics facade                                                                  |
| Shadow pool state                    | Chunk owners, slot/free-list metadata, Nexus core, weak slot lookups             | Strong map-version references, Graphics facade, Renderer, ShadowService, or pass |
| Map version                          | How its depths are drawn, and its physical-slot state                            | Pool, view, or pass                                                              |
| Physical-slot state                  | Chunk owner, use counts, retirement ticket, weak pool return target              | Strong pool reference                                                            |
| Recording                            | Backend owner token, command list, recorder, internal use batch                  | View/pass through raw callbacks                                                  |
| Submitted retirement batch           | Command list, native allocator, internal registration/map pins, receipt          | External lease or strong Graphics owner                                          |
| Command-pool return state            | Existing free-list buckets/mutex, closed flag, native lifetime                   | Graphics facade or active checked-out lists                                      |
| Diagnostic native-resource reference | Native allocator/device/module lifetime through the native backing               | Permission to record another GPU use                                             |

This graph prevents `Graphics -> in-flight batch -> Graphics` and
`Graphics -> registry -> client wrapper -> Graphics` cycles. When a public lease
is attached to a recording, copy its internal pin into the batch; do not copy
the public lease into backend-owned retirement storage.

Vortex allocation/cache facades hold a backend owner token while open. Their
shared pool state contains only internal references, so a completion callback
can outlive those facades without retaining them or forming a cycle.

View aliases and retained content leases own versions; recorded/submitted uses
pin those versions internally. A version owns its slot, and a slot owns its
chunk. The pool's slot lookups are weak. A slot's free-list return target is
weak; if that target has closed or expired, finalization consumes the ticket
without returning an index. This prevents a `pool -> version -> pool` cycle.

Registration ownership and use retention have separate counters. The chunk holds
an internal allocation-owner token that keeps registration acquisition open. A
public RegistrationLease combines such an owner token with the backend owner
token. A use pin retains the core but cannot reopen acquisition. Dropping the
last allocation-owner token closes acquisition even if GPU use pins still exist.

## 3. Managed registrations

### 3.1 Identity and operations

Use a registration identity containing `BackendIncarnationId` and a
monotonically allocated `RegistrationId`. IDs are never reused within an
incarnation. Reject allocation on counter exhaustion before creating a native
object. A resource address is not a registration identity.

Add a copyable `RegistrationLease` to the existing registry API. Its operations
are:

| Operation                                | Contract                                                                                                                        |
| ---------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| `RegisterManaged(resource)`              | Create one managed entry or acquire its existing open managed identity; fail for a closing entry or a manual ownership conflict |
| `AcquireManaged(identity)`               | Return a lease only for the same open managed entry                                                                             |
| `AcquireManagedView(lease, description)` | Return an existing equal view or transactionally append a new view                                                              |
| `RetainUse(lease, recording)`            | Retain the internal registration core before the first GPU command references it                                                |
| Last external owner release              | Close acquisition when no cache/allocation owner remains; retain existing recording/submitted pins                              |
| Final retirement                         | Unregister views/state/resource once all use pins are released                                                                  |

The managed acquire/create/use operations return `std::expected` with
`RegistrationError::kClosed`, `kWrongBackend`, `kStaleRegistration`,
`kOwnershipConflict`, or `kAllocationFailed`. Raw mutation of a managed entry
throws `std::logic_error` before changing native descriptors or registry maps,
including boolean-returning UpdateView. Manual entries keep their existing
failure behavior. Closing/finalization is idempotent and nonthrowing.

The registry stores the underlying resource, as `RetainedTexturePool` already
does. Registering a client wrapper with a backend-owning deleter is prohibited.

A live managed entry rejects raw `UnRegisterResource`, `UnRegisterViews`,
`UnRegisterView`, `UpdateView`, and `Replace`. `UpdateView(destination, index)`
checks both the index's current owner and the destination. Raw view registration
cannot append to a managed entry; callers use `AcquireManagedView`.

Managed view creation validates the registration identity before native view
creation and again before publication. The operation holds a registration pin
through both steps. A closing or replaced identity cannot receive a late view.

Existing manual registrations keep their current API. A native resource cannot
have manual and managed registration ownership at the same time. Index native
ownership as well as wrapper identity, so constructing another wrapper for the
same native backing cannot bypass this exclusion.

A new registration is rolled back completely if its construction fails. On an
existing registration, successfully appended immutable views remain cached when
a later operation fails; do not remove a view another recording may have
acquired. Each description can allocate at most one published descriptor.

Descriptor return must be allocation-free, including transaction rollback and
last-owner destruction. Reserve raw-segment and bindless free-list return
capacity before publishing allocations; descriptor handle cleanup is noexcept
and cannot depend on a later vector growth succeeding. Inject allocation failure
during rollback and final descriptor release to verify this contract.
Resource-state retirement must also avoid allocation: erase the resource from
queue state tables without constructing temporary queue vectors or deduplication
sets. Otherwise allocation failure could leave a stale native-address state
entry after registration cleanup.

### 3.2 Descriptors and heaps

Published descriptor contents are immutable. A changed backing receives fresh
descriptors. Additional DSVs are appended lazily, once per layer description.
Hash lookup must compare complete view descriptions, including dimension,
format, range, mip/layer selection, and read-only flags, before returning a
cached view. Use the existing registry view cache; extend its equality handling
rather than adding a second cache.

Resource and sampler shader-visible heaps are fixed for the backend incarnation.
Keep the current no-growth D3D12 configuration. Reject replacement of a bound
heap or participating queue while managed registrations/recordings remain. Heap
exhaustion is an allocation failure. This work adds no heap migration system.

The recording's backend/native lifetime token retains the bound heap
incarnation. DSVs remain registration-owned for simple reuse; no descriptor
ownership is copied per draw. Native test consumers must retain a managed use
before using a raw SRV index or texture reference.

## 4. Recording and completion

### 4.1 Use batch

`CommandRecording` owns one `RecordingUseBatch`. It deduplicates registration
IDs and physical map/version IDs. The first attachment reserves space and
retains internal pins before commands use those bindings. Later stages in the
same view recording reuse the batch.

Batch storage, retirement storage, and submission bookkeeping are allocated
before native execution. Allocation failure discards the recording before issue.
Submission transfers the prepared batch; it does not construct another vector of
pins after execution. Keep the batch buffers and retirement node with the
existing pooled command-list entry. Clear contents on completion and retain
capacities for the next recording. Grow capacities before issue. This avoids a
new steady allocation for every managed submission after the command-list pool
has warmed.

### 4.2 Typed result and receipt

Keep `CommandRecording::Submit() -> bool` for current callers. Add
`SubmitWithReceipt() -> SubmissionResult`; both call the same finalization path
and return the stored terminal result on repeated calls.

```cpp
struct CompletionReceipt {
  BackendIncarnationId backend;
  QueueId queue;
  uint64_t value;
};

enum class SubmissionOutcome {
  kDiscarded,          // no native execution was issued
  kSubmitted,          // execution issued; receipt established
  kExecutionUncertain // execution issued; receipt not established
};

struct SubmissionResult {
  SubmissionOutcome outcome;
  std::optional<CompletionReceipt> completion;
};
```

For managed batches, `kSubmitted` always includes a receipt. The existing
boolean API returns true only for `kSubmitted`. Extend `OnSubmission` handling
to the third outcome: both failure outcomes invalidate publication; only discard
permits immediate release of unsubmitted pins. Graphics retains uncertain pins
itself. Audit every existing submission callback for this enum change.

Discard and destruction are nonthrowing and close a native list at most once. If
End fails before issue, resolve Discarded, release unsubmitted pins, and destroy
the unusable list/allocator instead of returning it to the pool. Discard cannot
change an ExecutionUncertain terminal result or release its quarantined pins.

Calling `SubmitWithReceipt` on an unresolved recording requests a receipt even
when its use batch is empty. Calling it after a legacy submission returns that
submission's stored result; it does not append a retrospective marker. Callers
requiring a receipt select `SubmitWithReceipt` before the first terminal action.

A receipt is a value, not a resource-use lease. It does not permit a new use or
keep a closed backend open. Receipt operations reject a different backend ID or
an unknown queue ID. Participating queue identities are stable until backend
closure; queue role alone is not identity.

Both backend submission overloads execute through one internal
prepared-submission routine. `CommandRecording` supplies the lists, prepared
retirement nodes, use batches, and final-state updates. Raw queue submissions
use that same routine with empty managed-use batches. They cannot submit a list
owned by an unresolved managed recording outside its recording owner. The
internal routine reports which native groups were issued and resolves each
prepared node from that result; classification does not depend on the
exception's C++ type.

### 4.3 Queue timeline and issue order

Each queue has a private completion timeline. Callers cannot reserve its values.
Managed submission assigns its value under the queue submission mutex in actual
issue order. Existing caller-reserved signal APIs remain separate. Valid emitted
values are 1 through `UINT64_MAX - 1`. Reject exhausted private timelines and
legacy requests for zero/`UINT64_MAX` before issue; never wrap a counter or emit
the device-loss sentinel as a normal completion value.

One queue submission mutex covers validation, native waits, execution, signals,
and completion-marker emission. Frame-end signals and explicit drains use the
same submission mutex. Recording draw commands takes no queue submission lock.
Legacy value reservation is synchronized with that mutex; locked internal
helpers do not reacquire it. The lifecycle gate is acquired before the queue
mutex.

Submission steps are:

1. Check that the backend accepts submission and that all attached uses are
   valid. The backend lifecycle gate excludes close from an in-progress submit.
2. Prepare the in-flight node, final recorded states, and storage needed to
   adopt those states. Validate all legacy queued signals against the last
   emitted value and against earlier actions in this submission.
3. Accept typed dependencies only for private markers already emitted by their
   producer queue. Reject a legacy self-wait above that queue's last emitted
   legacy signal. Enqueue cross-queue waits and omit waits on earlier markers of
   the same queue. Dependencies therefore point only to earlier issued work; no
   dependency-graph component is required.
4. Mark the prepared node `Issued` immediately before `ExecuteCommandLists`.
5. Emit legacy signals and one private completion marker for the managed batch.
6. Commit the preallocated state bookkeeping, link the node to in-flight
   storage, and return the receipt. No allocation occurs in steps 4-6.
7. Resolve publication callbacks after releasing queue/lifecycle locks.

Validate command-list state before issue. The Submitted state transition and
terminal-result storage after issue are nonthrowing. An already established
receipt is never discarded by logging or a publication callback exception.

Remove the shadow producer's current reserved `Signal()/RecordQueueSignal` pair.
Its completion receipt serves both publication and retirement. All maps that a
view needs are written in one recording, so they have one receipt.

Add `RecordDependency(CompletionReceipt)` to the recording API. D3D12 resolves
the producer's fence and calls the consumer queue's native
`Wait(producer_fence, value)`. The existing `RecordQueueWait(uint64_t)` targets
its own legacy fence and must not receive private receipt values. Coalesce
receipt dependencies by taking the maximum value for each backend/queue
identity.

Completion polling returns `Pending`, `Complete`, or `DeviceLost`. Treat native
`UINT64_MAX` as `DeviceLost`. A registration used on several queues is retained
until each of its submitted uses completes. No numeric comparison crosses
queues.

For the span submission overload, prepare all bookkeeping before the first
execution call and record which native groups have been issued. A failure before
any group is issued is discard. A later failure quarantines the issued groups;
unissued groups are discarded. Do not relabel the complete span as unissued.

### 4.4 Failure after issue

If execution was issued and no receipt was established, retain the command list,
allocator, registrations, and map pins in the prepared quarantine node.
Invalidate publication and mark the backend faulted. A faulted backend rejects
new recording acquisition/submission and does not advance frame retirement. The
fault flag is separate from the loader lifecycle state: it applies while an
incarnation is Active and is cleared only by successful recovery.

The owner thread attempts a drain using fresh ordered queue markers. This is a
failure-recovery operation, not a normal sharing path. If the drain succeeds,
close the affected managed registrations and invalidate every map version in
affected shadow chunks before releasing quarantined uses. Reconcile the final
state of every resource touched by issued work, including manually registered
buffers and render targets, from the prepared state records and known submission
order. A successful drain proves completion, not the correctness of stale CPU
state tracking. If any affected state cannot be reconstructed reliably, close
the backend instead of resuming it. Only then process finalizers and clear the
fault flag. Fail the current view; a subsequent preparation recreates the
affected chunks on demand; do not continue using resource states skipped by the
failed submission. Unaffected completed chunks retain their cache contents. If
the device is lost or the drain fails, close the backend and destroy its
resources without recycling into it.

Headless keeps its asynchronous executor. Add test controls to pause completion
and inject rejection before issue, failure after issue, and device loss. Do not
substitute immediate completion for these cases.

### 4.5 Retirement progress

Add nonblocking owner-thread `Graphics::PollCompletedUses`. Call it from
BeginFrame after frame-slot waits and before frame callbacks, from EndFrame
after markers, and from Graphics::Flush after the queue drain. Out-of-frame
submission owners call it while collecting their completion receipts. It does
not depend on the async nursery or start a background service.

Polling queries each queue's private timeline, consumes completed batches in
submission order, and runs eligible registration/slot finalizers. A worker's
last owner release queues its already allocated registration finalization node
in the managed retirement state; it never invokes a renderer callback directly.
Polling processes these ready nodes without a second frame-bucket delay.
Queue::Flush by itself waits for execution; Graphics polling performs the
managed cleanup.

After close has drained submitted work and closed renderer callback targets,
late CPU releases can finish registration/native cleanup under the lifetime
state's lock on their releasing thread. They cannot publish a reusable shadow
slot or call a closed renderer target. Thus Retiring does not require another
frame or a surviving renderer thread to release its last CPU-only owner.

### Readback submission and retained mapping ownership

Native capture readbacks participate in the same managed-use protocol. Staging
buffers and MSAA resolve textures hold internal allocation owners; each recorded
copy acquires use pins before recording native commands. Reset releases the
allocation owner and invalidates its ticket, while recording/submitted pins keep
the backing and registry state alive until discard or actual completion. Normal
`ResetForReuse` keeps a completed allocation for subsequent copies.

A readback ticket starts unsubmitted. Only a successful submission callback arms
fence completion; discard/uncertain issue cancels it. A frame marker passing an
unsubmitted ticket's number cannot publish copied bytes. Shutdown cancels
unissued copies instead of waiting for unsignaled values. Device loss produces a
backend failure result, never successful copied bytes.

Readback facades and mapping guards use the existing Common-compiled ownership
helper. Facades retain the canonical Graphics owner; mapping guards retain their
facade. Backend cleanup returns to Common before the final owner/module token is
released. Dead weak facade observers do not keep the incarnation retiring.

## 5. Backend close and restart

A process-wide gate in Loader maintains one incarnation with states `Active`,
`Closing`, `Retiring`, and `Released`. `LoadBackend` during `Closing` or
`Retiring` throws the existing `loader::InvalidOperationError` with
`BackendRetiring` in its diagnostic message. It does not call the backend
factory. Repeated load while `Active` returns the same canonical owner. A new ID
is allocated only after `Released`.

The gate contains one retirement record and an ID counter, not a collection of
backends. It survives a loader facade's destruction. Serialize factory creation
under the gate so two concurrent load calls cannot create separate owners. A
failed creation releases the reservation; its consumed ID is not reused.

The canonical owner is a Loader-owned `BackendOwner` containing the factory
pointer and destruction hook. Return public `shared_ptr<Graphics>` values as
aliases of that owner. The backend's singleton keeps its internal object owner;
the Loader owner invokes its destruction hook exactly once. This preserves the
factory ABI without constructing independent public control blocks on reload.

`UnloadBackend` requests close; it does not unconditionally unload the DLL. The
loader drops its active owner after requesting close and retains a retirement
record that observes completion without strongly owning Graphics. Existing
external owners keep the canonical backend owner alive. Native references can
keep the native lifetime state alive after the Graphics facade is destroyed.

### 5.1 Native lifetime state

Add backend-native lifetime state owning the device, native memory allocator,
descriptor heaps required by outstanding managed uses, and module-retention
token. It does not own Graphics, its registry, or its in-flight queues. Every
owned GraphicResource retains this state through actual native destruction,
including manually registered resources. Registration mode does not change. The
budget reservation remains in `GraphicResource` and is released after its native
resource/allocation references. Queue/fence cleanup uses the retained native
device state directly. It does not query a Graphics facade whose component
teardown has already started.

Module retention must span the entire call into a backend destruction function.
Place the outer module-retaining deleter in Loader/Common code: invoke the
backend cleanup function, return from it, then release the module token.
Releasing the DLL from a member destructor while backend code is still on the
stack is prohibited.

Use one type-erased ownership helper implemented in Graphics Common for backend
objects that escape the backend: it accepts an object pointer, a nonthrowing
backend destroy function, and a lifetime token, and creates the shared ownership
control block in Common code. Graphics and buffer/texture factory results use
that helper. Its deleter retains the token across the destroy call. Do not
define the outer deleter as a backend-instantiated template or leave these
escaping objects in backend-owned `make_shared` control blocks. Typed Common
entry points preserve `Texture::shared_from_this()` initialization; aliasing a
texture from an untyped owner alone would break existing consumers.

At deletion, move the strong lifetime/module capture into a local variable
before invoking the destroy function. The stored deleter is then empty. Weak
observers that retain a dead shared-pointer control block must not keep the
module, allocator, or backend incarnation retiring.

The loader's retirement record observes both canonical-owner destruction and
native-lifetime destruction. Only then does it become `Released`. Keep the
existing singleton backend factory; the loader's exclusion prevents a second
control block from adopting that singleton while it is closing.

Install the lifetime tokens through Graphics after the existing backend factory
returns. Keep GraphicsModuleApi's factory/destruction signatures unchanged. All
public backend owner tokens refer to the loader's canonical owner; do not create
another owning shared pointer from the raw factory pointer. Backend-internal
`shared_from_this` references are not substitutes for that external owner token.
Graphics stores weak access to the canonical owner; external leases and
recording acquisition obtain their strong token through that access. Registry
cores and native lifetime state never retain that strong token.

Serialize loader lifecycle transitions. Invoke close, backend destruction, and
module release outside the loader mutex. Completion updates a stable retirement
record rather than calling a raw loader pointer that may have been destroyed.
Admission is scoped to a CPU operation. Nested factories on that thread share
the outer lifecycle lock, avoiding recursive shared-mutex acquisition when a
queued close is waiting. The scoped guard cannot move across threads or survive
a coroutine suspension; it performs no allocation.

### 5.2 Close sequence

1. Acquire the lifecycle gate exclusively, transition to `Closing`, and stop new
   managed acquisitions, recordings, resource creation, and public submissions.
   Release the gate after in-progress submission calls have finished.
2. Mark unresolved recordings for discard. Their owning threads close/discard
   their native lists; close never calls into a recorder concurrently with its
   recording thread. They retain their pins until this happens.
3. Shut down readback acceptance and drain already submitted work with internal
   ordered markers. Drain operations remain available during close.
4. Process completed/quarantined batches and finalizers on the owner thread.
   Device loss selects destruction without reuse.
5. Close managed registrations and Vortex pool targets. External leases become
   closed for new GPU use; native inspection references can still retain bytes.
6. Transition to `Retiring` while external owners, unresolved recordings, native
   references, or final destruction remain. Do not block waiting for an
   arbitrary caller to release a CPU reference.
7. Destroy registry views before their allocators, allocations before the native
   memory allocator, and backend objects before releasing the DLL. Mark the
   incarnation `Released` after the last destruction completes.

Close/drain and renderer finalizers execute on the owner thread. After that
drain, late CPU releases may destroy retained native objects on their releasing
thread; they do not run renderer callbacks or start another drain. Backend
destruction recognizes an already closed incarnation and performs native
teardown only.

Run this sequence even when the async nursery was never activated. `IsRunning`
does not decide whether resources need closing. Destructors do not treat
`ProcessAllDeferredReleases` as a GPU completion proof. Queue destruction waits
for submitted markers established by close, not for unsignaled reserved values.

`CommandRecording` releases its recorder and public backend token after
transferring the list/use batch to submitted or quarantine storage. A resolved
recording shell contains only its terminal result. Move the existing
command-list pool's return bookkeeping into shared `CommandPoolState`.
Checked-out list deleters retain that state rather than raw pool `this`. The
state owns only idle lists; active list control blocks are held by their
callers/batches, so there is no ownership cycle.

Closing the pool marks that state closed, clears the Graphics-dependent factory,
and destroys idle lists. A late return to a closed state destroys its list
instead of placing it back in the pool. The deleter moves its state capture into
a local before cleanup, so weak list observers cannot retain the native lifetime
after the last strong list reference. The state/native allocator remain alive
until that cleanup returns. Preserve the existing pool and its queue-role
buckets.

## 6. Shadow identities and records

### 6.1 Physical storage

`StorageId` contains backend/registration identity, Nexus physical-slot index
and generation, first layer, layer count, resolution, format, and projection
layout. An ordinary projected map uses one layer; a cube map uses six
consecutive layers.

Retain current chunk sizing: target 64 MiB, at most 64 maps, at least one
complete projection. Retain the existing retry with exact requested layers when
spare capacity does not fit the lighting allocation budget.

Physical chunks do not know views. For each scene and each view,
`SceneLocalShadows` keeps at the `LocalLightIndex` which map the view reads, and
with which strength.

### 6.2 When two views share a map

A map is of one light of one scene. Two views share it when they want the same
resolution, and show each shape near the light at the same LOD. How this is
found is in [the GPU scene](gpu-scene/README.md#what-shadows-do-with-it), and
[when a side is outdated](gpu-scene/shadow-maps.md#which-sides-are-outdated) in
its shadow maps. A
[still map](gpu-scene/shadow-maps.md#when-a-light-has-two-maps) belongs to the
map that the views read, and no view reads it.

### 6.3 Depth-producing and consumer settings

| Input                                                                     | What is drawn again                                |
| ------------------------------------------------------------------------- | -------------------------------------------------- |
| Light transform/range, projection, resolution                             | All sides                                          |
| Casters near the light                                                    | The sides that they touch                          |
| Projected-spot constant/slope depth bias                                  | The one side                                       |
| Cube depth encoding, face orientation, depth-producing shader permutation | Nothing: they never change while the renderer runs |
| Cube receiver comparison bias and normal offset                           | Nothing; publish per view                          |
| PCF weights/count, fade, shadow strength                                  | Nothing; publish per view                          |

Use the established reversed-Z D32 cube producer: unbiased raster depth,
physical faces `-X,+X,-Y,+Y,-Z,+Z`, and receiver-to-light cube sampling. Cube
SRVs are `TextureCubeArray`; the cube index is `first_array_layer / 6`. Ordinary
projected spots retain their linear depth and producer-bias path. Sharing does
not change their filtering or bias formulas.

## 7. Preparation, allocation, and publication

### 7.1 Choose the maps before placement

`PrimePreparedViews` calls `ShadowService::PrepareLocalShadows` once for all
views that are drawn next, after the scene and the views are prepared. It
decides which map each view reads, and which sides of the maps are outdated. It
allocates nothing and records nothing. Directional and contact depth stay at
their stage of each view.

Knowing all views first permits an update that is common to them to use the same
physical map, instead of a new one because the second view has not been drawn
yet. The frame publications of these views are closed first, so that they cannot
give out new readers of maps that are drawn again.

### 7.2 Acquire and render

For the view that is drawn:

1. A map without an outdated side is read as it is. There is no writer recording
   and no same-queue self-wait.
2. For each other map that the view reads, use its physical slot again when that
   is safe. Its sides that are not outdated stay in it. When it is not safe,
   acquire another one from the allocator, and bring all of its sides up to
   date. Reserve the registration, required views, version record and retirement
   storage before publishing anything.
3. When memory runs out, let go of the maps of scenes that are not drawn in this
   frame and of all still maps, and try once more. A still map is never a reason
   to do so: when there is no room for it, the map is drawn without.
4. Record all of them together through `ShadowSidesPass`, pinning their targets
   and using the current prepared writer inputs. Submit this recording before
   proceeding to a second view that can consume them.
5. On `kSubmitted`, publish these versions with their one receipt. On discard,
   leave it invalid and release unsubmitted ownership. On uncertain execution,
   quarantine the backing as specified in section 4.4.
6. Commit the new versions only after the submission. When it fails, all these
   sides are still outdated.
7. Send the references and records that are different.

Writer production is serialized on the renderer thread. A version in `Recording`
is not a hit. Native callers requesting it receive `NotReady`; they do not
record a speculative read. A failed first view does not install a valid shared
result; the next view can produce a fresh version after proven discard.

### 7.3 Frame publication and retained content

`ShadowFrameReadSet` contains the current frame/preparation identity,
map-version read capabilities, and the view's existing GPU
binding/reference/record indices. Attach it once to the owning view recording
before local-shadow consumers. It is valid for that frame publication and cannot
be attached after its publication closes. EndFrame, snapshot replacement and
service close seal the publication. A CPU admission guard also rejects an
attached-but-unsubmitted recording after sealing; the guard alone adds no
private GPU fence. Existing transient publishers remain in use.

`ShadowContentLease` retains a map version independently of frame bindings. It
can be used in a later frame to publish fresh view-local records or to attach an
explicit native capture. It does not expose an old frame's transient SRVs as a
valid later-frame publication.

Current `SceneRenderer` view recordings and shadow writers remain scoped to
their render calls and submit before those calls return. A caller-owned managed
recording may span frames only when its other inputs also have retained
lifetimes. Native delay tests use owned buffers/root constants and registered
targets, not expired frame-ring allocations. No general retained-frame renderer
is introduced.

GPU generation checks in the existing binding loaders remain ABI validation.
They are not a substitute for retaining the referenced descriptors and bytes.

## 8. Version changes and whole-backing hazards

A map version is `Recording`, `Submitted`, `Invalid`, or `Quarantined`.
Submitted versions can be read before CPU-observed completion through queue
ordering. A separate admission flag controls whether a version can acquire new
readers.

Use these rules for changes:

| Condition                                                                                            | Action                                                                                   |
| ---------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------- |
| The map is not outdated, and its version can be read                                                 | Reuse version and storage                                                                |
| A side is outdated; no old read capability, no unsubmitted pin, all submitted uses precede the write | Seal/remove old lookup; create new version in the same slot, which keeps the other sides |
| An old content lease/publication can still attach a reader, or an old recording remains unsubmitted  | Use another slot; preserve old content                                                   |
| An unordered reader/writer exists on another queue                                                   | Order the whole backing with receipt dependencies, or choose another backing             |
| Required storage exceeds budget/capacity                                                             | Report the existing preparation failure; preserve other published versions               |

Before an in-place update, reconcile current family requests and close
superseded frame-publication acquisition. An independently retained
`ShadowContentLease` prevents overwriting its version.

All shadow writers use the graphics queue. Track hazards at chunk/backing
granularity because barriers currently address all subresources. For the same
reason, still maps are in backings of their own: they are copied while the
others are written. A free layer in a backing with an unsubmitted reader is not
an independent copy-on-write target. A recording that writes one map of a
backing can write others of it too, and no other recording can use the backing
until then. Choose a different backing in that case. On one queue, record/submit
accesses to each backing in order; do not record two first-use transitions from
the initial depth-write state and then submit them in an arbitrary order.

For a submitted cross-queue reader, a later writer waits on its receipt before
the backing transition. A cross-queue reader waits on the published writer
receipt and adopts the producer's established shader-resource final state. Keep
this handoff in the shadow-use attachment path; add no global resource
scheduler.

Read/read overlap is allowed only while both accesses leave the backing in the
same shader-resource state. Native shadow readback copies execute on the
existing graphics queue and restore shader-resource state before their receipt
marker. Treat the copy's state-changing interval as exclusive backing access:
wait for submitted uses on other queues and return `NotReady` if an unsubmitted
use on another queue prevents ordering. Record its receipt as the backing's
latest exclusive-access receipt. Later readers depend on that receipt as well as
the content producer, coalescing values per queue. This covers
copy-versus-sampling barriers without adding a copy-queue ownership-transfer
protocol.

Physical-slot retirement starts once no alias/cache allocation owner remains.
Finalize its Nexus ticket after all recording and submitted pins resolve. An old
sealed version completing does not free a slot still owned by its replacement.
Retire the chunk registration only after every physical slot in it retires.

## 9. Consumers and diagnostics

| Consumer                                    | Attachment point                                                                                   |
| ------------------------------------------- | -------------------------------------------------------------------------------------------------- |
| `ShadowSidesPass`                           | Target write use before clear/draw; producer result before cache publication                       |
| `SceneRenderer` view recording              | One `ShadowFrameReadSet` after successful shadow publication and before local-shadow stages        |
| Deferred lighting                           | Reuse that view batch; retain existing whole-surface state transitions                             |
| Forward base pass                           | Reuse that view batch before the shared forward shader runs                                        |
| Translucency                                | Reuse the same batch; do not attach per draw                                                       |
| Native probes/readbacks and view extensions | Explicit content-use lease before native commands; retained capture inputs if execution is delayed |

Inspection APIs return CPU metadata or a diagnostic native reference. Neither is
accepted as a GPU-use lease. A diagnostic native reference keeps its native
lifetime and allocation charge, but does not prevent map contents from changing.
An image capture requires a content read capability and recording pin.

The shared forward shader covers both forward opaque and translucency. The
current volumetric-fog path reads directional shadows; its local-map use set is
empty. Directional/contact lifetimes are not migrated to shared physical slots.

## 10. Capacity, CPU work, and accounting

Use the existing lighting `AllocationBudget` and native `AllocationReservation`.
Charge each physical backing once, including spare layers. Retain charges
through pending GPU use and diagnostic native references. Destroying an alias or
removing a registry entry is not a memory saving while the native allocation
survives.

Account for descriptor exhaustion as well as bytes. The current DSV heap is
bounded, and a map has a view for each side and one for all of them; allocating
a new map must not leave a half-registered chunk when SRV/DSV creation fails.
Creation/alias installation is transactional; acquired but unpublished slots are
rolled back through the no-use path.

What the CPU keeps is one entry for each light and view, and one byte for each
shape and view. It goes with the view or the scene. There is no history keyed by
frame sequence. Retained external content leases keep their versions explicitly
alive; their copy-on-write allocations remain subject to the native budget.

Deduplicate registration pins per chunk and version pins per recording. Reuse
scratch capacities after warm-up. Keep registry/queue locks out of draw loops.

Required counters are unique native bytes, spare bytes, pending-retirement
bytes, alias count, live version count, maps drawn in place, new allocations,
copies for a reader, writer recordings, reader batches, completion signals, and
dependency waits. Report CPU allocation counts separately from GPU bytes.

Unique native bytes count each backing's actual allocation charge once,
including backings retained only by diagnostics. Pending-retirement bytes are
the subset belonging to closing chunks; do not add that subset to the total
again. Spare bytes measure unused texel capacity in live chunks and exclude
layers still held by retiring slots. Report allocator committed/slack bytes and
process device-memory usage separately from these resource charges.

For two compatible views, however many local lights are dirty, there is one
writer. With warm content there is none. Reader receipts can add two signals
when the view lists have no existing receipt. Measure this tradeoff; do not
label every cache hit a signal reduction or frame-rate improvement.

## 11. Source integration anchors

- [Registry](../../src/Oxygen/Graphics/Common/ResourceRegistry.h): managed mode,
  identity checks, mutation guards, and complete view-description equality.
- [Recording](../../src/Oxygen/Graphics/Common/CommandRecording.cpp): one
  terminal result and preallocated submitted/quarantine retention.
- [D3D12 queue](../../src/Oxygen/Graphics/Direct3D12/CommandQueue.cpp): ordered
  issue, private receipt marker, dependency waits, and failure classification.
- [Loader](../../src/Oxygen/Loader/GraphicsBackendLoader.cpp): canonical owner,
  close/reload exclusion, and module release after final destruction.
- [Native backing](../../src/Oxygen/Graphics/Direct3D12/GraphicResource.h):
  native allocator lifetime and existing budget reservation.
- [Allocator](../../src/Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.cpp):
  shared physical slots/chunks.
- [Sides pass](../../src/Oxygen/Vortex/Shadows/Passes/ShadowSidesPass.cpp):
  write pins of all maps of a view, and their receipt.
- [Scene shadows](../../src/Oxygen/Vortex/Shadows/Internal/SceneLocalShadows.h):
  which sides are outdated, and which map each view reads.
- [Service](../../src/Oxygen/Vortex/Shadows/ShadowService.cpp): preparation,
  frame read sets, content leases, and per-view reference publication.
- [View execution](../../src/Oxygen/Vortex/SceneRenderer/SceneRenderer.cpp):
  family preparation and one reader batch per view recording.

## 12. Acceptance

| ID  | Required result                                                                                                                                                                                                                                          |
| --- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| G01 | Managed mutation/re-registration/stale callback rejection; exact view equality under forced hash collision; allocation-free descriptor rollback/final release under allocation failure                                                                   |
| G02 | CPU owner released before submit; discard; delayed/out-of-frame submit; frame-slot rollover; list/allocator retained until actual completion; explicit polling releases completed work without another frame                                             |
| G03 | Two queues with different completion progress; typed dependency on the producer fence; no same-queue self-wait                                                                                                                                           |
| G04 | Reverse reservation/submission order rejected before issue; failures after issue quarantine ownership and invalidate backing state; mixed managed/manual issued resources regain trustworthy state after drain or force backend closure                  |
| G05 | Close without nursery activation; live external/diagnostic/recording references; reload rejected until release; loader facade replacement obeys the same gate; retained weak observers do not block reload; no module or allocator use after destruction |
| V01 | Compatible, reordered, partially overlapping view lists share per light and publish correct view-local indices                                                                                                                                           |
| V02 | LOD, resolution, scene, geometry, transform, masked-material/texture, bias, and depth-contract changes invalidate exactly the affected variants                                                                                                          |
| V03 | Off-screen contributing lights/casters, entering casters, unknown bounds, and empty selections preserve required contributions                                                                                                                           |
| V04 | Retained content lease forces copy-on-write; ordered unretained updates reuse storage; cross-queue hazards cover the entire backing                                                                                                                      |
| V05 | First/last view removal, failed writer, capacity exhaustion/recovery, and diagnostics preserve surviving owners and accurate native charges                                                                                                              |
| V06 | Deferred, forward opaque, translucency, and native captures all attach managed uses; expired frame publications are rejected                                                                                                                             |
| P01 | Warm compatible case has zero writer recordings and zero shadow self-waits; allocation/signal/memory counts match actual work                                                                                                                            |
| P02 | Compatible, incompatible, dynamic, and small-light controls report matched CPU/GPU/whole-frame results and bounded retained memory                                                                                                                       |

These gates use the existing Graphics, Nexus, Vortex and native lighting test
suites. No new benchmark runner, shadow allocator, resource graph, or GPU handle
validation framework is part of this design.
