# Publishing results

- **Purpose:** How the results of imports that run side by side reach one cooked
  root, all of them or none, and never half of one.
- **Status:** Built, with one exception: a job that starts in the exact moment
  in which another one ends can make both fail:
  [#187](https://github.com/abdes/DroidNet/issues/187).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

This is the part of [importing content](README.md) that writes. Jobs that work
on the same cooked root at the same time share its tables and data files, so
they also share the last step: one index is written for all of them. Each job
writes its results as soon as it has them. They stay unknown until that index
names them. A job that fails drops out and leaves the others alone. A job that
is torn away in the middle takes the others with it, because they may already
build on something that it never finished.

[Loose root publication](../cooked-sources/root-publication.md) says how an
index replaces another one under the eyes of readers. This design says how
several jobs get to that point together.

## Why

Two hundred files of the harbour are imported into one folder. The ship and the
fishing boat both use the image of the same rope. It should be stored once, so
the job of the boat takes the row that the job of the ship has just added.

Now the ship is cancelled, and the bytes of the rope were not written yet. The
boat is finished and correct, and its material names a row with nothing behind
it.

The opposite case is as bad. If each job published alone, the index would be
written two hundred times, and each time everything would have to be on the disk
first. And the jobs would have to wait for each other at the tables.

## What happens

The numbers `S` are those of the [introduction](README.md#what-happens).

| #   | Situation                                               | What the person sees                                                                              |
| --- | ------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| S8  | Many jobs work on one root                              | They report at about the same time, when their common index is written.                           |
| P1  | One of them has an error                                | It is reported as failed. The others are published.                                               |
| P2  | One of them is cancelled or stops by an exception       | The others that were running then fail with `import.cooked_root_interrupted`. They can run again. |
| P3  | Two sources want to be the same asset                   | The second one is refused with `import.identity_collision`, and the cohort with it.               |
| P4  | The disk is full while a mesh is written                | The import fails and names the file. The cohort publishes nothing.                                |
| P5  | A mesh was removed from the ship                        | After the import the root no longer lists it.                                                     |
| P6  | Nothing has changed since the last import               | Nothing is written twice. The same bytes are found and used.                                      |
| P7  | A script is put on a scene while that scene is imported | Both changes are in the result, whichever came first.                                             |
| P8  | A job starts in the moment in which others finish       | It waits a moment, and belongs to the next index.                                                 |
| S10 | Another program works on the root                       | `import.cooked_root_busy`, before anything is written.                                            |

## The idea

**Jobs that share tables share their fate. The index that names their results is
written once, when the last of them is done.**

```mermaid
sequenceDiagram
  participant S as Ship
  participant R as Tables and data files
  participant B as Boat
  participant I as Index
  S->>R: rope: new row
  B->>R: rope: same row
  S->>R: write the bytes
  Note over B: finished
  B->>I: my results
  Note over B: waits
  Note over S: finished
  S->>R: write the tables
  S->>I: my results
  Note over I: written once
  I-->>S: published
  I-->>B: published
```

## Terms

- **Cohort**: the jobs that take part in one index. It begins with the first job
  on a root and ends when none is left.
- **Session**: the part of one job in a cohort.
- **Emitter**: takes a cooked result, gives it its row or name at once, and
  writes it in the background.
- **Register**: tell the index in memory what was made. It cannot be taken back.
- **Leave**: go without contributing. **Abort**: go and stop the cohort.
- **Retire**: no longer list something that an earlier index listed.

## Design

### Parts of this part

| Part                                                                                    | It decides                                        | It refuses to                              |
| --------------------------------------------------------------------------------------- | ------------------------------------------------- | ------------------------------------------ |
| [Session](../../../src/Oxygen/Cooker/Import/Internal/ImportSession.h)                   | Whether a job contributes, leaves or aborts       | Report success before the index is written |
| [Emitters](../../../src/Oxygen/Cooker/Import/Internal/Emitters)                         | The name and place of a result                    | Make a job wait for the disk               |
| [Table registry](../../../src/Oxygen/Cooker/Import/Internal/ResourceTableRegistry.h)    | Which row a payload gets                          | Give the same bytes of a file to two jobs  |
| [Index registry](../../../src/Oxygen/Cooker/Import/Internal/LooseCookedIndexRegistry.h) | When a cohort ends, and whether it publishes      | Write an index while a job is still in it  |
| [Cooked storage](../../../src/Oxygen/Cooker/Cooked/CookerStorage.h)                     | How bytes reach the disk, or the memory in a test | Leave half a file under its final name     |

### Writing a result

A payload goes to the end of a data file. The table gives out ranges that do not
overlap, so many writes can run at once and end in any order. A row is added
with it.

Before a row is added, the table looks for one that is the same in everything
but its place. The SHA-256 of the bytes is part of that, so two rows are the
same only if the payloads are. Then the existing row is used, also one from an
earlier import. The place must also suit the alignment that is asked for.

A descriptor gets a file of its own. Its name contains a part of the digest of
its content, so new content never overwrites old. If the file is there with the
same bytes, nothing is written.

Emitting returns at once, with the number or key that others need. The writing
goes on in the background. The first error is kept and found at the end.

### The end of a job

1. **Wait for the writes.** A failed write is an error.
2. **Check the sources.** See
   [checking again](reading-sources.md#checking-again). This is the last moment
   at which a cancellation is heard.
3. **Finish the tables.** The last job of the cohort makes the data files safe
   on the disk and writes the tables with the rows of all.
4. **Prepare the report.** Everything that can still go wrong for this job alone
   is tried here: is each result there, what does it need from other mounts.
5. **Register** the results.
6. **Retire** what this source made before and does not make any more.
7. **End.** The last job writes the index, and the others wait for it. Then all
   of them report success.

Step 4 comes before step 5 because registering cannot be undone. What fails
before it, costs one job. What fails in it or after it, costs the cohort.

### The cohort

A cohort has no plan and no list of members. A job that starts on a root while
others work on it joins them. When the last one is gone, the index is written,
and the next job begins a new cohort.

Between two cohorts there is a door. While the last job of a cohort writes the
tables and the index, no new job may enter: the tables that it would read are
about to be replaced. It waits, and then reads the new index and the new tables.

> **A gap in the door.** A job looks at the door first, and enters a moment
> later. If the last job of the cohort closes it in between, the new job fails
> with `import.exception` and the other one with
> `import.cooked_root_interrupted`. Nothing is damaged, and both can run again
> ([#187](https://github.com/abdes/DroidNet/issues/187)).

### When one job of a cohort ends badly

| How it ends                          | What the others see    | Why                                                                          |
| ------------------------------------ | ---------------------- | ---------------------------------------------------------------------------- |
| With an error that it reports itself | Nothing. They publish. | Its writes are complete. The rows that it added are good, if perhaps unused. |
| A payload could not be written       | They fail.             | A row without bytes may already be used by another job.                      |
| Cancelled, or an exception           | They fail.             | Its writes were cut off.                                                     |
| The index refuses what it registers  | They fail.             | A part of it may already be registered.                                      |
| The index cannot be written          | They fail.             | They share it.                                                               |

The others then report `import.cooked_root_interrupted`. It is no fault of
theirs, and running them again is enough. What they wrote is still on the disk
only until the next job begins: a new cohort first removes all that no index
lists.

A row that a failed job has added stays in the table when others publish. It is
unused, and the next import of the same content finds and uses it.

### A cooked source replaces its earlier results

Every result records the source that made it. When a source is imported
completely and without error, what it made before and has not made now is
retired. So the root does not keep the meshes that the artist has deleted.

What another source has made is never touched. If two sources want the same
identity, the second one is refused. The alternative would be that the result
depends on which one ran last.

A retired file is not deleted while somebody still reads the index that lists
it.

### Two jobs change one scene

A scene can get scripts from a file beside it. That job reads the cooked scene,
adds the scripts and writes the scene again. At the same time, the scene itself
may be imported again and wants to keep the scripts that it had. If both read
the same old scene, the second one to finish would lose the change of the first.

So a job that changes an existing descriptor first takes the lock of that asset:

- It takes it before it reads, and gives it back when its result is registered.
- It reads what its cohort would publish now, not what the index on the disk
  says. The index does not know the changes of this cohort yet.
- It holds at most one such lock, and none while it waits for the index. So two
  jobs can never wait for each other.

Both changes are then in the result, in whichever order they came.

### What a failed import leaves on the disk

Files and rows that no index lists. They cost space and nothing else. The next
job on that root removes them before it starts, also after a crash. See
[recovery](../cooked-sources/root-publication.md#recovery).

## Decisions

| #   | Decision                                               | Why                                                                                                              | Rejected                                                                                                                                        |
| --- | ------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | One index for all jobs that overlap                    | They share rows, so none is valid alone. It also writes and secures the files once instead of two hundred times. | An index for each job. Each would have to wait for the writes of every job whose rows it uses.                                                  |
| D2  | A job that is cut off stops its cohort                 | Nobody records who uses whose row. Being wrong here means content that is silently broken.                       | Keep a list of who uses what, and stop only those. It would save repeating a few jobs after a rare event.                                       |
| D3  | A job that fails properly does not                     | In a batch of two hundred, one bad file is normal.                                                               | All or nothing for the whole batch.                                                                                                             |
| D4  | Rows are found by the digest of their bytes            | Models share images. The same image is stored once, without a list of who shares what.                           | Compare source paths. Two copies of one image in two folders would be stored twice, and one path with changed bytes would be taken for the old. |
| D5  | Results are written before it is known who succeeds    | The memory is free as soon as a result is written.                                                               | Keep everything until the end. A large model does not fit.                                                                                      |
| D6  | An interrupted job is reported, not repeated by itself | The host knows whether the person cancelled everything or one thing.                                             | Repeat inside the service.                                                                                                                      |

## Limits

- A job reports when its cohort has published. A small image that is imported
  beside a large model is written early and reported late, and keeps its place
  among the running jobs until then.
- One process writes a root at a time.
- The number of a row is good for one index only. The next import may give the
  same image another one.
