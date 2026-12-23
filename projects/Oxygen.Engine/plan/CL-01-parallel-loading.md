# CL-01: loading in parallel

- **Purpose:** Load independent dependencies together, with
  [asynchronous reading](../src/Oxygen/Serio/Docs/async_io.md).
- **Status:** Active. Most of S1 is in the engine; physics and the proof remain.
  The branch of the rest is not decided yet.
- **Reviewed:** Not yet

At the end, an asset starts the loads of its independent dependencies together,
so their reads overlap on the disk. The code does this today for everything but
physics; no test and no measurement shows it.

## Not included

- The Windows I/O ring. The
  [design](../src/Oxygen/Serio/Docs/async_io.md#backends) says why.

## Slices

One slice: it is one change of how dependencies are bound. The slicing is final.

| Slice             | Result                                         | Needs | Size      | State       | Proof |
| ----------------- | ---------------------------------------------- | ----- | --------- | ----------- | ----- |
| S1                | Independent dependencies load at the same time | -     | Not sized | In progress | -     |
| Full verification | Once, for the whole feature                    | S1    | -         | Not started | -     |

## S1: dependencies together

**Today.** `BindCollectedResourcesAsync` and the `BindDependenciesAsync` of
geometry, scenes and input, in `Content/AssetLoaderLoading.cpp`, start the loads
of a list together in one nursery, and their payloads are awaited under a byte
budget (`b1bded00c`). The one of a physics scene still reads its descriptors one
after the other. That and the proof below are left.

**What changes.** The descriptors of a physics scene load together too, as the
[design](../src/Oxygen/Serio/Docs/async_io.md#example-independent-loads-together)
says. Read
[awaiting or blocking](../src/Oxygen/Serio/Docs/async_io.md#awaiting-or-blocking)
first.

**Done when:**

- The reads of an asset with many dependencies overlap, and its load is
  measurably shorter from a cold disk.
- Loading twice gives the same result, whatever the order of the reads. A test
  forces another order.
- The budget is respected, and a failed or cancelled dependency ends the others.
