# Import jobs

- **Purpose:** When an import runs, on which threads, and how it ends.
- **Status:** Built, with one exception: a progress callback that fails can end
  the import of a model: [#186](https://github.com/abdes/DroidNet/issues/186).
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Design](#design) · [Decisions](#decisions) · [Limits](#limits)

This is the part of [importing content](README.md) that runs the work. A program
hands an import to the service and goes on. The service answers at once whether
it takes it. If it does, the program hears exactly one ending, whatever happens:
it worked, it failed, or it was stopped. The coordination of all imports happens
on one thread of their own, and only the heavy work is spread over the others.

## Why

A build agent imports two hundred files of the harbour. On a machine with
sixteen threads it should not do them one after the other. It should not start
them all at once either: two hundred open models do not fit in memory.

At the same time a designer imports one ship from a program with a window. That
window must not freeze. When the designer cancels, the import must stop soon.
When the designer closes the program, it must not disappear while an import is
writing. And in every case the program must learn how it ended, because it has a
progress bar to remove and a button to enable again.

The hard part is the last one. An import can end before it starts, in the middle
of its work, or in the moment in which it is cancelled. If one of these ways has
no answer, the button stays grey for ever.

## What happens

The numbers `S` are those of the [introduction](README.md#what-happens).

| #   | Situation                                           | What the program sees                                                                   |
| --- | --------------------------------------------------- | --------------------------------------------------------------------------------------- |
| S1  | An import is accepted                               | A job number at once, later progress, and one report.                                   |
| S12 | There is no room, or the service is closing         | No job number, and nothing else ever. The request can be made again later.              |
| S4  | The import fails, also by an exception              | One report with the errors. Other imports go on.                                        |
| S5  | A running import is cancelled                       | One report: cancelled, with what was found so far, and `import.canceled`.               |
| J1  | A waiting import is cancelled                       | It never starts to work. Its report comes when its turn comes.                          |
| J2  | An import is cancelled that has already ended       | The answer "no": there is nothing to cancel.                                            |
| S6  | The cancellation arrives while the import publishes | Either cancelled or succeeded, and the report is true.                                  |
| S13 | The service is stopped                              | Every accepted job ends with a report, waiting ones as cancelled. Then the thread ends. |
| J3  | The program's own callback throws                   | It is written to the log. The import and the others go on.                              |
| J4  | The settings give a pipeline no room at all         | The job is accepted, and ends as failed with `import.concurrency_invalid`.              |

## The idea

**One thread decides, many threads compute, and every job that got a number gets
an ending.**

- All that has an order, such as the state of a job, the tables and the index,
  is touched on the import thread only. So most of the import needs no locks.
- Work that only turns bytes into other bytes goes to the thread pool. It knows
  nothing of jobs.
- Reading and writing files does not hold a thread: the job is put aside until
  the bytes are there.

```mermaid
flowchart LR
  subgraph callers["Any thread"]
    host["Host"]
  end
  subgraph import["Import thread"]
    queue["Waiting<br/>jobs"] --> running["Running<br/>jobs"]
  end
  subgraph workers["Thread pool"]
    cpu["Decode,<br/>compress, hash"]
  end
  host -->|request| queue
  running <-->|bytes| cpu
  running <-->|reads, writes| disk[("Files")]
  running -.->|progress, report| host
```

## Design

### Parts of this part

| Part                                                                     | It decides                                      | It refuses to                                 |
| ------------------------------------------------------------------------ | ----------------------------------------------- | --------------------------------------------- |
| [Import service](../../../src/Oxygen/Cooker/Import/AsyncImportService.h) | Whether a request is taken                      | Make a caller wait                            |
| [Importer](../../../src/Oxygen/Cooker/Import/Internal/AsyncImporter.h)   | Which waiting job runs next                     | Know what a job does                          |
| [Job](../../../src/Oxygen/Cooker/Import/Internal/ImportJob.h)            | What its report says, and that there is one     | Leave work behind when it ends                |
| [Pipeline](../../../src/Oxygen/Cooker/Import/Internal/ImportPipeline.h)  | How one kind of content is cooked, step by step | Write a cooked file, or know another pipeline |

What they promise:

- **The service** can be called from any thread. It never waits for the disk or
  for a job, with one exception: `Stop` waits until all has ended. A program
  must call it before it destroys the service. Forgetting it is a mistake in the
  program, and ends it at once with a message.
- **The importer** starts jobs in the order in which they were accepted, up to
  the number that may run together.
- **A job** ends only when all that it started has ended. When its report
  arrives, it has no open file and no work in flight.
- **A pipeline** returns results in memory. It is the only part that knows how a
  mesh or an image is cooked, and it can be tested without a disk or a job.

### The life of a job

```mermaid
stateDiagram-v2
  [*] --> Waiting: accepted
  Waiting --> Running: a place is free
  Waiting --> Cancelled: service stopped
  Waiting --> Failed: impossible settings
  Running --> Succeeded: published
  Running --> Failed: an error
  Running --> Cancelled: stopped
  Succeeded --> [*]
  Failed --> [*]
  Cancelled --> [*]
```

A request becomes a job when there is room. The room counts jobs that wait and
jobs that run, from the moment in which the service says yes, so two threads
that ask at the same time cannot both get the last place. A place is given back
just before the report is delivered. So a program can hand in the next request
from inside the callback that reports the last one.

The kind of request decides which job is made: a model, a texture, a buffer, a
script, an input source, a physics or scripting companion of a scene, or the
description of a material, a physics material, a collision shape, a geometry or
a scene. All of them follow the same rules. A test can hand in a job of its own.

### How a job ends

There are three endings, and a report says which:

| Ending    | Means                                                                      |
| --------- | -------------------------------------------------------------------------- |
| Succeeded | It finished, and what it made is published. There can be warnings.         |
| Failed    | At least one error. Nothing that this job made is published.               |
| Cancelled | Somebody asked it to stop before it published. Nothing of it is published. |

The order at the end is always the same: the last progress event, then the
report, both on the import thread. The last event names the same ending as the
report.

An exception anywhere in the job is an error like any other, with the code
`import.exception`, or a code of its own where the cause is known. The report of
a job that was cut short still holds the diagnostics gathered until then,
because they often explain why somebody stopped it.

### Stopping a job

To cancel is to ask. The service passes the wish to the import thread, never
acting on the job from the thread of the caller: continuing a suspended job on
another thread would break the rule that one thread decides.

There the job closes its work in this order:

1. It asks all its work to stop. A computation that has begun looks at the
   request now and then, and finishes its current piece. A file operation is
   cancelled by the system.
2. It waits until everything has ended.
3. It leaves its cohort, which then
   [publishes nothing](publishing-results.md#when-one-job-of-a-cohort-ends-badly).
4. It reports.

From the moment in which a job begins to commit, the wish comes too late. The
commit is short and is never interrupted. The report is then a success, and that
is the truth.

A waiting job that is cancelled keeps its place in the queue until its turn. It
then ends without having read anything. Taking it out earlier would need a
second way in which a job can end, for a gain of a few seconds.

### Stopping the service

When a program closes, it stops the service:

1. New requests are refused.
2. Every running job is cancelled, and every waiting one ends as cancelled.
3. The import thread runs what was already handed to it, so a job that was
   accepted in the last instant also gets its ending.
4. The thread ends, and `Stop` returns.

A program that must not wait can first ask for the shutdown, do something else,
and call `Stop` later.

### Telling the program

Progress and reports arrive on the import thread. A callback that takes long
holds up every job, so a program with a window only notes what it heard and
draws it later, on its own thread.

A progress event has the phase of the job, a share between 0 and 1, and for a
model the part that has just started, finished or been collected. The phases
come in this order: waiting, loading, planning, working, finalizing, and one of
the endings.

The share is for people. It counts the parts of a model, not the time that each
one takes, so it does not move evenly.

A callback is a guest. Whatever goes wrong in it is logged, and does not change
the outcome of an import.

> **Not yet so everywhere.** The progress of the parts of a model is delivered
> without this protection. A callback that throws there ends the import with
> `import.exception` ([#186](https://github.com/abdes/DroidNet/issues/186)).

### Order between jobs

The service knows no order between jobs. When a scene needs a geometry of the
same batch, whoever runs the batch hands in the geometry first, waits for its
success, and then hands in the scene. The
[batch command](../../../src/Oxygen/Cooker/Tools/ImportTool/README.md) does this
from the `depends_on` of the manifest. If the geometry fails, the scene is
skipped, and so is what needs the scene.

"Succeeded" means published, so the scene finds the geometry in the index like
any other content. It needs no second way to look at work in progress.

### Room for work

Each pipeline has a number of workers and a number of pieces that it may hold,
from the moment in which a piece is handed in until its result is taken. The
usual values:

| Pipeline | Workers | Pieces |
| -------- | ------- | ------ |
| Texture  | 2       | 64     |
| Buffer   | 2       | 64     |
| Material | 2       | 64     |
| Mesh     | 2       | 32     |
| Geometry | 1       | 16     |
| Scene    | 1       | 8      |

The number of pieces bounds the memory. A decoded image of 4,096 by 4,096 pixels
has 64 MiB, and a model can have hundreds of them. When a pipeline is full, the
job waits before it hands in the next piece. The values belong to one job, so
sixteen running models can hold sixteen times as much.

A host can set the values for the service, and for a single request.

## Decisions

| #   | Decision                                                        | Why                                                                                                               | Rejected                                                                                                                    |
| --- | --------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------- |
| D1  | One import thread for all coordination                          | The state of a cooked root is shared by its jobs. With one thread, an order between them exists without locks.    | A thread for each job. Every table and index would need locks that nobody can see from the outside.                         |
| D2  | A request that does not fit is refused, never made to wait      | A window must not freeze because a queue is full. The caller knows best when to try again.                        | A call that waits for room, or a queue without a limit, which only moves the problem into memory.                           |
| D3  | A refused request gets no callback                              | The caller has the answer in its hand already. A second one would have to be told apart from the ending of a job. | A report also for requests that never became jobs.                                                                          |
| D4  | Callbacks on the import thread                                  | The Cooker does not know the threads of its host.                                                                 | An own thread for callbacks. The host would still have to pass the message on to the thread that draws.                     |
| D5  | A computation is asked to stop, never ended by force            | It holds memory and buffers that somebody must give back.                                                         | End the thread.                                                                                                             |
| D6  | Pipelines are separate types that share rules, not a base class | A mesh and an image have nothing in common but the way in which they are handed in and collected.                 | One base class. Its input and output would have to be of a type that says nothing, and each pipeline would have to convert. |

## Limits

- At least one job must fit, and each pipeline needs room for at least one
  piece.
- A computation that has begun finishes its current piece before it stops. A
  large image can take seconds.
- A callback delays every job by the time that it takes.
