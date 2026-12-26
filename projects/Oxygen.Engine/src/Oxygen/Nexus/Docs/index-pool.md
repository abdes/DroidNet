# Index pool

- **Purpose:** How Nexus gives out indices, takes them back, and lets them be
  used again when the GPU has finished with them.
- **Status:** Accepted. Nothing is built yet. It is
  [S1 of VX-SCENE-01](../../../../plan/VX-SCENE-01-gpu-scene.md#s1-the-index-pool).
- **Reviewed:** Not yet

[Why](#why) · [What happens](#what-happens) · [Today](#today) ·
[The idea](#the-idea) · [Terms](#terms) · [Design](#design) ·
[Decisions](#decisions) · [Limits](#limits) · [Proof](#proof) ·
[Impact](#impact) · [Reference](#reference)

Materials, meshes, textures, and soon each draw of a scene, are known by an
index into a table. `IndexPool` gives out these indices. It knows which are
free, refuses an index whose life is over, and gives none out again before the
frames that may still read it are done. An index costs 8 bytes, and to release
one takes no memory and cannot fail. The one limit: it is for things whose end
is known by frames. What waits for a certain piece of work on the GPU keeps its
[ticket](slot-retirement.md).

## Why

An explosion replaces a street of 10,000 walls with debris. Each wall has three
draws, and each draw has a row on the GPU. In this one frame, 30,000 indices end
and 30,000 begin.

Today, the bookkeeping for this takes more than 10 ms, which is a frame. Nothing
of it is about walls or debris. For each index, two blocks of memory are taken
from the heap, a function is prepared that will run three frames later, and some
locks are taken.

In scope: indices of things on the CPU and in tables on the GPU, which end with
a frame or at once. Not in scope: descriptors, whose indices belong to the
[allocator of descriptors](../../../../design/vortex/bindless-resources.md), and
who waits for the GPU and how, which is for Graphics to say.

## What happens

| #   | Situation                                                                 | What the owner of the table does and gets                                                                         |
| --- | ------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| S1  | A thing comes                                                             | It asks for an index, and gets a handle: the index and its generation                                             |
| S2  | A thing goes, and the GPU may still read its row                          | It releases the handle. The handle is refused at once. The index comes back when the frames on their way are done |
| S3  | A thing goes, and the GPU never knew its index, as with a texture's entry | It releases the handle for use at once. The next thing can get this index                                         |
| S4  | Thousands come or go in one frame                                         | It asks for all of them, or releases them, in one call                                                            |
| S5  | Something fails while a thing is made                                     | It gives the index back at once, and the table is as before                                                       |
| S6  | Somebody uses a handle whose thing is gone                                | The handle is not current, also when the index has another thing now                                              |
| S7  | A handle is released twice, or an old one is released                     | Nothing changes. It is counted, and the answer says so                                                            |
| S8  | There is no memory for more indices                                       | It gets an exception, no index was given out, and the pool is as before                                           |
| S9  | Another thread releases while the renderer works                          | It works. The index waits with those of the frame that is current                                                 |
| S10 | An index was used 4 billion times                                         | It is not given out any more                                                                                      |
| S11 | The owner ends while indices still wait                                   | Nothing. The pool is gone, and nobody calls into it later                                                         |

## Today

- [`IndexReuse`](../IndexReuse.h) has a generation and a state for each index.
  It gives a ticket for one that is released, and the ticket gives the index
  back. It does not know which indices are free.
- [`FrameDrivenIndexReuse`](../FrameDrivenIndexReuse.h) puts the frames on top.
  So that a release cannot fail, it makes everything that a release needs when
  the index is given out: a block with the ticket, and a function in a node of
  the `DeferredReclaimer`. These are 176 bytes in all, in two blocks of the heap
  and two arrays. When the frame is done, each function runs by itself.
- **Each owner has the free indices itself**, and code around them for when
  something fails: [MaterialBinder](../../Vortex/Resources/MaterialBinder.cpp),
  [GeometryUploader](../../Vortex/Resources/GeometryUploader.cpp) and
  [TextureBinder](../../Vortex/Resources/TextureBinder.cpp). The first two also
  have a `DeferredReclaimer` of their own, only for this.
- [`FrameDrivenSlotReuse`](../FrameDrivenSlotReuse.h) puts domains of
  descriptors on top of `FrameDrivenIndexReuse`. Only its tests use it.

## The idea

**An index that is free, or that waits, is not used for anything. So its own
slot can say which one comes next in the list where it is.** Then no list needs
memory of its own, and to put an index into one cannot fail.

```mermaid
flowchart LR
  subgraph slots["The slots, 8 bytes each"]
    s0["0<br/>lives"]
    s1["1<br/>next: 4"]
    s2["2<br/>next: 5"]
    s3["3<br/>lives"]
    s4["4<br/>last"]
    s5["5<br/>last"]
  end
  free["Free"] --> s1 --> s4
  waits["Waits for<br/>frame slot 2"] --> s2 --> s5
```

From this follows that a whole list can move at once. When a frame is done, all
indices that waited for it become free with three assignments, whether they are
ten or 30,000.

## Terms

- **Slot**: what the pool keeps for one index. It has the **generation** of the
  index, and a **link**.
- **Generation**: which life of an index this is. It begins with 1, and goes up
  when the index is released. So 0 is in no valid handle.
- **Handle**: a `VersionedIndex`, the index with its generation. It is
  **current** while the thing that it was given out for lives.
- **Free**: nobody has the index, and it can be given out.
- **Waiting**: it was released, and frames that may read it are not done.
- **Frame slot**: which of the frames on their way this is. There are
  `kFramesInFlight`, 3.
- **Owner**: who has the pool and the table that the indices are for.

```mermaid
stateDiagram-v2
  direction LR
  [*] --> Live: a new index
  Live --> Waiting: Release
  Live --> Free: ReleaseNow
  Waiting --> Free: its frame slot begins again
  Free --> Live: Allocate
  Live --> [*]: its last generation
```

## Design

### The parts

| Part                                         | Decides                                                                               | Does not                                               |
| -------------------------------------------- | ------------------------------------------------------------------------------------- | ------------------------------------------------------ |
| `IndexPool`, new                             | Which index is given out, how long one waits, and which handle is current             | Know what an index is for, or call anybody             |
| [`IndexReuse`](slot-retirement.md), as it is | The same for indices that wait for a piece of work on the GPU, with a ticket for each | Know the free ones. Its few owners have a fixed number |

`IndexPool` needs only the types of Core. It does not use Graphics, and has no
function that it would call later.

### What it promises

- **`Allocate`** gives out an index that nobody has, with a handle that no other
  life of this index ever had. It takes a free one. When there is none, it makes
  a new one, and **new indices come without a gap**: 0, 1, 2. So an owner can
  have its table in arrays, and make them `IndexCount()` long. With a span, it
  fills all of it or throws and gives out none.
- **`Release`** ends the life of a handle. From then on it is not current. Its
  index is given out again only after the frame slot in which it was released
  has begun again, which means that the GPU has finished with it. It answers
  whether the handle was current. When it was not, nothing changes. It takes no
  memory and does not throw.
- **`ReleaseNow`** does the same without the wait. It is for an index that the
  GPU never saw: the thing is only on the CPU (S3), or was never finished (S5).
- **`IsHandleCurrent`** is true from `Allocate` to `Release` of this handle, and
  never again.
- **`OnBeginFrame`** is called once in a frame, when the GPU has finished with
  the last frame in this frame slot. It is the same call at the same moment as
  today.
- **All of them can be called from any thread.** One mutex guards them. A call
  with a span takes it once.

### How it works

A slot is two numbers of 32 bits. The link has one of three things in it: the
next index of the list, _last_, or _lives_. `UINT32_MAX` and the number below it
stand for the last two, so there can be 4,294,967,294 indices.

The pool has the array of slots, the first index of the free list, and for each
frame slot the first and the last index of the list that waits.

| Call                           | What it does                                                                                                                                                                                       |
| ------------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `Allocate`, some are free      | Takes the first of the free list, and writes _lives_                                                                                                                                               |
| `Allocate`, none is free       | Adds a slot with generation 1, and writes _lives_                                                                                                                                                  |
| `Allocate` with a span         | First makes room for as many new slots as it will need. Only this can throw. Then as above for each                                                                                                |
| `Release`                      | When the slot does not live or has another generation, it counts this and answers no. Otherwise it adds one to the generation, and puts the index at the end of the list of the current frame slot |
| `ReleaseNow`                   | The same, and puts it at the start of the free list                                                                                                                                                |
| `OnBeginFrame`                 | Makes this frame slot the current one. Puts its list before the free list: the last one of it gets the first free one as its next. The list is then empty                                          |
| Release in the last generation | The slot is in no list and does not live. So it is never given out again                                                                                                                           |

**A handle released twice, or a stale one?** The slot does not live, and its
generation is one more than that of the handle: then this handle was the last
one, and is released twice. In all other cases it is stale. Both are counted, as
today.

**What is counted** is what `IndexReuseTelemetry` has today. How many wait is a
number for each list, so that nobody has to walk through it.

### A frame on its way

A crate is destroyed in frame 7, and its draw has index 40:

```mermaid
sequenceDiagram
  participant O as Owner
  participant P as IndexPool
  participant G as GPU
  O->>P: frame 7, slot 1: Release(40, generation 3)
  P->>P: 40 has generation 4, waits in list 1
  Note over G: still draws frame 6 with row 40
  O->>P: OnBeginFrame(slot 2), OnBeginFrame(slot 0)
  O->>P: Allocate
  P-->>O: another index
  Note over G: frame 7 is done
  O->>P: OnBeginFrame(slot 1)
  P->>P: list 1 is free now
  O->>P: Allocate
  P-->>O: 40, generation 4
```

A view that still remembers (40, generation 3) asks whether it is current, and
gets no.

### A material that cannot be made

Memory runs out while a material is made (S5):

1. `MaterialBinder` calls `Allocate`, and gets (12, generation 1).
2. One of its arrays has to grow to `IndexCount()`, and this throws.
3. A guard calls `ReleaseNow`. No frame has seen index 12, so it need not wait.
4. The next material gets index 12, with generation 2.

`ReleaseNow` cannot fail. So the owner needs no list with room made beforehand,
and no second way back for each step, as today.

### Who uses it

| Owner                                                                                                     | Releases with          | What goes there                                                                                            |
| --------------------------------------------------------------------------------------------------------- | ---------------------- | ---------------------------------------------------------------------------------------------------------- |
| `MaterialBinder`                                                                                          | `Release`              | `free_indices_`, `next_handle_index_`, `slot_reclaimer_`, and what puts an index back when something fails |
| `GeometryUploader`                                                                                        | `Release`              | The same                                                                                                   |
| `TextureBinder`, for its entries                                                                          | `ReleaseNow`           | `free_entry_indices_`, `next_entry_index_`, and the ticket that is finished at once                        |
| The rows of shapes, draws and lights of the [GPU scene](../../../../design/proposals/gpu-scene/README.md) | `Release`, with a span | Not built yet. They begin with it                                                                          |

**Shadow maps and the products of the sky** stay with `IndexReuse` and
`RetirementState`. Their slots wait for a piece of work on the GPU and for their
readers, and not for a frame. They have a few dozen at most, in arrays of a
fixed length.

## Decisions

| #   | Decision                                                                  | Why                                                                                                                                                                               | Rejected                                                                                                                                                                 |
| --- | ------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| D1  | The lists go through the slots                                            | To release takes no memory, so it cannot fail, and nothing has to be prepared for it. An index costs 8 bytes and [2 ns](#limits)                                                  | To prepare a block and a function for each index, as today. Or one function for all that a frame releases, on top of `IndexReuse`: 50 ns, and a workaround in each owner |
| D2  | The pool has the free indices                                             | Who knows when an index is free should also keep it. Three owners have the same code for it today                                                                                 | To leave them with the owners, and call them for each index that comes back. Then a list of 30,000 cannot move at once                                                   |
| D3  | The pool gets the begin of a frame by itself, without `DeferredReclaimer` | It has one thing to do at that moment, and it takes three assignments. Nothing of the pool is held by somebody else, so it can end at any time                                    | An action in the `DeferredReclaimer`, one for each frame slot: it would have to be prepared again each time, and outlive the pool                                        |
| D4  | One class, with `Release` and `ReleaseNow`                                | The two differ in the list where the index goes. A material needs both: one when it goes, the other when it could not be made                                                     | A class for each. Or a number of frames to wait as a parameter of the class                                                                                              |
| D5  | One mutex for all, and calls for many at once                             | A call takes about 10 ns when nobody else is there. With a span, this does not count any more                                                                                     | No mutex, for owners with one thread: releases from other threads are promised today. Or lists without locks: hard to prove right, to save what a span already saves     |
| D6  | Tickets stay for what waits for the GPU itself                            | There is a ticket for each piece of work, it knows its pool also when the owner is gone, and one that is lost makes its slot unusable instead of wrong. All of it is needed there | To put all into the pool. Then it needs a way to finish one index in the middle of a list, for some dozen slots                                                          |
| D7  | `FrameDrivenIndexReuse` and `FrameDrivenSlotReuse` go                     | The pool does what the first is for. The second stands on it, and only its tests use it                                                                                           | To keep them beside the pool: two ways to do the same, of which one is 70 times slower                                                                                   |

## Limits

Measured with a program of its own, which repeats the steps of today's code, on
a Ryzen 9 9950X. One index is given out and released:

| Indices in a frame | Today  | One by one | With a span |
| ------------------ | ------ | ---------- | ----------- |
| 500                | 146 ns | 21 ns      | 2.0 ns      |
| 3,000              | 149 ns | 21 ns      | 2.0 ns      |
| 30,000             | 178 ns | 21 ns      | 2.1 ns      |

- **The explosion** of 10,000 walls takes 2.1 ms in all, with the records of the
  new draws and their places in the bins. With the code of today, it is 12 to 15
  ms.
- **Memory**: 8 bytes for each index that was ever needed at the same time. The
  array grows by doubling, and does not get smaller.
- **An index comes back** after 3 frames. An owner that replaces everything in
  each frame therefore has up to four times as many indices as things.
- **The order** in which free indices are given out is not promised. Today, the
  last one that came back is the first to go out. With the pool, the indices of
  one frame go out in the order in which they were released.

## Proof

The rows with an N take over the tests with this name of
[slot retirement](slot-retirement.md#8-acceptance-tests), for the pool.

| #   | Shows  | Given, when, then                                                                                                                                                                     | How                                               |
| --- | ------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------- |
| P1  | S1, S2 | Given a handle that is released, then it is not current at once. Its index is given out again only after its frame slot began again, and with the next generation (N01)               | Unit test                                         |
| P2  | S3, S5 | Given a handle that is released for use at once, then the next one gets its index, with the next generation                                                                           | Unit test                                         |
| P3  | S4     | Given a span, when it is given out and released, then the result is that of the same calls one by one                                                                                 | Unit test                                         |
| P4  | S6, S7 | Given a handle that was released, when it is released again, before and after its index has another life, then nothing changes, and it is counted as released twice or as stale (N04) | Unit test                                         |
| P5  | S8     | Given a pool that has to grow, when there is no memory, then `Allocate` throws, also for a span of which some would have been free, and no index is lost or given out (N07)           | Unit test in the program with failing allocations |
| P6  | D1     | Given a pool with many live indices, when no memory can be had, then `Release`, `ReleaseNow` and `OnBeginFrame` work, and take none (N08)                                             | The same                                          |
| P7  | S9     | Given threads that release and ask while another one gives out and begins frames, then no index has two owners, and none is lost (N02, N05)                                           | Unit test, with latches                           |
| P8  | S10    | Given an index in its last generation, when it is released, then it is never given out again, and no generation begins anew (N06)                                                     | Unit test, with a friend that sets the generation |
| P9  | S11    | Given a pool with indices that wait, when it ends, then nothing of it is used later                                                                                                   | Unit test, with the address sanitizer             |
| P10 | All    | Given 3,000 frames with random calls, then after each one the pool has the same live, free and waiting indices as a simple model with sets                                            | Unit test, 16 seeds                               |
| P11 | Owners | Given materials, meshes and textures that come, go and fail, then the tests that they have today pass (N12)                                                                           | Unit tests, as they are                           |
| P12 | Limits | Given 30,000 indices, then with a span each takes less than 5 ns, and one by one less than 40 ns                                                                                      | Benchmark of Nexus, new, when the maintainer asks |

## Impact

- **New:** `IndexPool.h`, and `IndexPool_test.cpp` in the program `Reuse`. P5
  and P6 go into the program `AllocationFailure`.
- **Deleted, with their tests:** `FrameDrivenIndexReuse.h`,
  `FrameDrivenSlotReuse.h` and `FrameDrivenSlotReuse.cpp`.
- **`MaterialBinder`, `GeometryUploader` and `TextureBinder`** change as
  [above](#who-uses-it). What they write to the log about Nexus stays.
- **`DeferredReclaimer`** stays as it is. Graphics uses its prepared actions
  too.
- **`TimelineGatedSlotReuse` and `DomainIndexMapper`** are not touched. Only
  their tests use them.
- **Designs to correct with it:** [slot retirement](slot-retirement.md), whose
  section 4 and the rows for materials, meshes and textures in section 6
  describe what goes, [bindless slot reuse](bindless-slot-reuse.md), whose
  strategy A becomes the pool, and
  [bindless resources](../../../../design/vortex/bindless-resources.md).

## Reference

```cpp
namespace oxygen::nexus {

template <IndexLike IndexType> class IndexPool {
public:
  using Handle = VersionedIndex<IndexType>;

  IndexPool() = default;
  OXYGEN_MAKE_NON_COPYABLE(IndexPool)
  OXYGEN_MAKE_NON_MOVABLE(IndexPool)
  ~IndexPool() = default;

  [[nodiscard]] auto Allocate() -> Handle;
  auto Allocate(std::span<Handle> handles) -> void;

  auto Release(Handle handle) noexcept -> bool;
  //! Returns how many of them were current.
  auto Release(std::span<const Handle> handles) noexcept -> std::size_t;
  auto ReleaseNow(Handle handle) noexcept -> bool;

  [[nodiscard]] auto IsHandleCurrent(Handle handle) const noexcept -> bool;
  //! How many indices there are, in whatever state. All are below this.
  [[nodiscard]] auto IndexCount() const noexcept -> std::uint32_t;
  [[nodiscard]] auto GetTelemetrySnapshot() const noexcept
    -> IndexReuseTelemetry;

  auto OnBeginFrame(frame::Slot slot) noexcept -> void;

private:
  static constexpr auto kLast = (std::numeric_limits<std::uint32_t>::max)();
  static constexpr auto kLives = kLast - 1U;

  struct Slot {
    std::uint32_t generation { 1U };
    std::uint32_t link { kLast };
  };
  struct WaitingList {
    std::uint32_t first { kLast };
    std::uint32_t last { kLast };
    std::uint64_t count { 0U };
  };

  mutable std::mutex mutex_;
  std::vector<Slot> slots_;
  std::uint32_t first_free_ { kLast };
  std::uint32_t free_count_ { 0U };
  std::array<WaitingList, frame::kFramesInFlight.get()> waiting_;
  frame::Slot current_slot_ { 0U };
  IndexReuseTelemetry telemetry_;
};

} // namespace oxygen::nexus
```

How a frame gives its indices back:

```cpp
auto& done = waiting_.at(slot.get());
if (done.last != kLast) {
  slots_[done.last].link = first_free_;
  first_free_ = done.first;
}
```
