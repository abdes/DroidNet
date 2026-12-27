# Plans

- **Purpose:** How to plan work in slices, and keep the plan true.
- **Reviewed:** Not yet

[Before you write it](#before-you-write-it) · [The document](#the-document) ·
[No rules in a plan](#no-rules-in-a-plan) · [A good slice](#a-good-slice) ·
[Keeping it true](#keeping-it-true) · [Place and name](#place-and-name) ·
[Before you hand it over](#before-you-hand-it-over)

A plan says in what order the work is done, what each step gives, and how we
know it is finished. The maintainer reads it to decide what to start, what to
cut and when to stop.

It explains no mechanism and makes no design decision: that is the
[design](designs.md)'s job. If a decision is missing, settle it in the design
first, then plan.

## Before you write it

- Read the designs it delivers and the code they change. A plan made from
  documents alone misses what is already built and what stands in the way.
- **Challenge the design before you plan it.** Follow each situation through
  today's code, then look where faults hide:
  - everything that changes the same state, not only the path the design names;
  - each kind or implementation on its own: they may not store or behave alike;
  - other work that touches what the design keeps: rename, move, delete, close,
    a cancelled operation;
  - a stop between any two writes;
  - each promise, against the design's own limits and the accepted designs it
    touches.
- **Report every fault to the maintainer, and plan only once they are settled.**
  A mismatch between the design and the code is a fault, even when the plan
  could work around it. Say in a few lines what you traced and what you did not.
- Look for a plan that already covers the work, and extend it. Work has one
  plan.

## The document

1. **Title and header**: the
   [purpose, status and review](documentation.md#how-a-document-starts), then
   two or three sentences: what exists at the end that does not exist today.
2. **Not included**: what a reader could expect and will not get.
3. **Slices**: why the work is sliced this way, then the table, in the order of
   the work.
4. **One section per slice**: the details.
5. **Postponed**: only what the maintainer agreed to postpone, one line each,
   linked to its issue. Leave the section out when there is nothing. It is not a
   place for questions: ask them.

```markdown
- **Purpose:** Deliver [asset thumbnails](../design/...md).
- **Status:** Active on the new branch `feature/asset-thumbnails`. S2 is next.
- **Reviewed:** 2030-01-15

Two slices. The maintainer must choose the size and the background of a
thumbnail in S1, before S2 renders one for every asset of a project. S1 also
measures how long one takes to render. Above 50 ms, rendering moves out of the
editor's process, and that becomes a slice before S2.

| Slice             | Result                                   | Needs | Size      | State       | Proof                    |
| ----------------- | ---------------------------------------- | ----- | --------- | ----------- | ------------------------ |
| S1                | A material shows its thumbnail           | -     | 1 session | Done        | ThumbnailRenderTests 9/9 |
| S2                | Every asset shows one, always up to date | S1    | 1 session | Not started | -                        |
| Full verification | Once, for the whole feature              | S2    | -         | Not started | -                        |
```

- The plan's status is `Planned`, `Active` or `Done`, then its branch and the
  next slice.
- A slice's state is `Not started`, `In progress`, `Waiting for the maintainer`
  or `Done`.
- The size is an estimate made after reading the code. Write `Not sized` when
  you have not read it, and size it before it starts.

**Why it is sliced this way** stands above the table, in a few sentences:

- why these slices, and why each one cannot be part of the one before it. For a
  single slice, one sentence is enough;
- what would change the slicing: a fact that is not known yet, the slice that
  settles it, and what changes then. "If the work becomes too much" is not such
  a fact. If there is none, say that the slicing is final.

**The section of a slice** says:

- what changes, by project, symbol and path, never by line number, and which
  part of the design it builds;
- what it deletes;
- which tests it adds, changes or removes;
- **Done when**: what must be observed, the few tests that show it, by name, and
  what the maintainer checks in person.

**The full verification** is one line after the last slice of a feature: what
[AGENTS.md](../AGENTS.md#verifying) asks for when a feature is finished. Never
repeat it in the slices.

**The branch** is decided here, before the work starts, and the maintainer
approves it with the plan:

- **Same branch**: the feature is one commit, made after the full verification
  and the maintainer's review.
- **New branch**, with its name: the feature cannot or should not be one commit.
  Each slice is committed there when it is finished, without asking again. The
  maintainer reviews before the [merge](git.md#a-feature-on-a-branch).

## No rules in a plan

How we code, test, build, commit and document is in [AGENTS.md](../AGENTS.md)
and in the rules it leads to. A plan never repeats, changes or adds to them.
Most plans have nothing to say about it.

What stays is true only for this work and ends with it, in a section named
`Only for this work`:

- how to run its benchmarks, or how to use a tool that it needs;
- a limit the maintainer sets for a while, such as leaving half of the GPU free;
- a state that lasts for some slices, such as tests that a later slice corrects.

If a sentence would still be true after the plan is done, it does not belong
here. When it is worth having, propose it to the maintainer as a rule.

## A good slice

- It gives something that works from end to end, however small. "All the
  interfaces" or "the data layer" is not a slice.
- It is complete: its tests, the documents it affects and the removal of what it
  replaces are in it, not in a clean-up slice at the end.
- It handles the failures of what it delivers. Never make one slice for what
  works and another for what goes wrong.
- It leaves the product working. It does not break something for a later slice
  to repair.
- It exists for a reason in [AGENTS.md](../AGENTS.md#slices). One feature is one
  slice until you can name that reason. A different file, layer, project or test
  suite is not one.
- It fits in one session.
- The riskiest one comes as early as its needs allow.

## Keeping it true

- Update the slice's state and proof as soon as it is finished, and commit them
  with its work.
- A slice is `Done` when everything under its "Done when" was observed. The
  proof names the checks and their results. Put long evidence in a file beside
  the plan, and do not rewrite it later.
- A slice's state is written in one plan. A plan that orders the work of others
  links to them and does not repeat their state.
- A gap found along the way is fixed in its slice. If it is too large, tell the
  maintainer, who decides: a new slice, or an issue.
- Change the order or the scope only after the maintainer agreed, and write why.
- Keep the identifiers of plans, slices and items.
- A plan is not permission to start. Two slices run at the same time only if
  neither needs the other and they change different files.

## Place and name

A new plan goes in the `plan/` folder of its project. An existing plan stays
where it is until you are asked to move it. The name says what is delivered,
`asset-thumbnails.md`, after the milestone's identifier when it has one:
`ED-M10-input-authoring.md`.

## Before you hand it over

Check, and fix what fails:

- Every situation of the design is delivered by a slice, or is under "Not
  included" or "Postponed".
- After each slice, you can say what works now that did not before.
- Everything the design replaces is deleted by a named slice.
- Every "Done when" can be observed, and every command in it was run or read
  from its source.
- No slice can be merged with the next one, and no slice contains the full
  verification.
- There is no open question.
