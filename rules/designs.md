# Designs and proposals

- **Purpose:** How to write a design or a proposal, and how to change one.
- **Reviewed:** Not yet

[Work in this order](#work-in-this-order) · [The document](#the-document) ·
[Strong and weak](#strong-and-weak) ·
[A pack of documents](#a-pack-of-documents) ·
[Before you hand it over](#before-you-hand-it-over) ·
[Changing a design](#changing-a-design) ·
[Status, place, name](#status-place-name)

A design lets two people succeed: the one who needs the software, and the one
who must change it in two years without its author. Their common enemy is
whatever makes a system hard to understand or change. Some of that belongs to
the problem. The rest is what we add: every class, state, cache and special
case. A design brings the first out in the open and adds as little as possible
of the second.

This page is complete. You need no other design to learn how to write one.

## Work in this order

1. **Read what exists:** the code you will touch, the designs that govern it,
   and how others solved the problem. Note each fact with its file. Most of what
   you need may already be there.
2. **Settle the questions.** Decide the technical ones yourself. Ask the
   maintainer only about what users need and how far to go: one message, each
   question with your recommendation, before you write. Then write no open
   question into the design.
3. **Think it through** before you write it down. Walk two situations from start
   to end, one that works and one that fails. If a step is vague, the design is
   not done.
4. **Remove.** Take out every part, state and option that no situation needs.
5. **Write the document** below, then check it with
   [the last section](#before-you-hand-it-over).

## The document

Use these sections, with these titles, in this order. **Bold** ones are always
there. Leave out another one when it has nothing to say; never write "not
applicable".

| #   | Section               | The question it answers                                        |
| --- | --------------------- | -------------------------------------------------------------- |
|     | **Title and summary** | What is this, and what is the idea?                            |
| 1   | **Why**               | Who needs what, and what do they go through today?             |
| 2   | **What happens**      | What does each person do and see, also when it goes wrong?     |
| 3   | Today                 | What exists in the code, and what is missing?                  |
| 4   | **The idea**          | Which one decision makes the rest simple?                      |
| 5   | Terms                 | What exactly do our words mean?                                |
| 6   | **Design**            | Which parts are there, what do they promise, how do they work? |
| 7   | **Decisions**         | Why this way, and not the obvious other ways?                  |
| 8   | Limits                | What must it withstand?                                        |
| 9   | **Proof**             | How will anyone know that it works?                            |
| 10  | Impact                | What else changes or disappears?                               |
| 11  | Reference             | Layouts, fields and signatures to look up.                     |

**Title and summary.** The title,
[the purpose, status and review](documentation.md#how-a-document-starts), then
three to six sentences: who gets what, the idea, and the most important limit.
Someone who stops here must have understood the point.

**1. Why.** The need, told through one concrete example that you keep to the
end. No technology: a class, a table or an API here means you started from a
solution. Close with what is in scope, and what is not and who owns that
instead.

**2. What happens.** A table: `S1`, `S2`…, the situation, what the person does
and sees. Start with the common ones. Then look for trouble: empty, repeated,
interrupted, in the other order, too large, the thing it relies on is gone, two
at once. Each failure has its row, with what the person can do about it. When
people see something new or changed, build a mockup.

**The mockup** is an interactive HTML page, not a drawing in text. It is one
file, `mockups/<name>.html` beside the design, that opens in a browser with
nothing to install or download. It looks like the real application: read its
styles and existing screens first. Its controls work, and a selector switches to
each `S` that shows something, failures included. Link it from this section. It
shows behavior; it is not product code.

**3. Today.** Facts only, each linked to the file you read: what is reused as it
is, what is in the way, what is missing.

**4. The idea.** One sentence. Then what follows from it, and a picture of the
whole. If it takes a paragraph, or if each situation needs its own mechanism,
you have not found it.

**5. Terms.** Each concept in the words people use: what it is, what is always
true of it, its states and what moves it between them. Use these words
everywhere, also in the code and the interface.

**6. Design.** Start with a table of the parts: its name, the module it lives
in, the one thing it decides, what it refuses to do. Each decision is made in
one place, and dependencies point at what changes least. Then, under headings
your subject chooses:

- for each part, its **promise**: what must be true before, what is guaranteed
  after, also on failure; on which thread; who owns what is handed over. How it
  does it comes after, and only where that is not obvious;
- a **walk through** the parts for one situation that works and one that fails,
  by number, each with a Mermaid diagram: a sequence when parts talk, states
  when something has a life, a timeline when order or frames matter.

**7. Decisions.** A table: `D1`, `D2`…, the decision, the reason, what was
rejected and why. Only choices that would be expensive to undo. Always include
the simplest alternative: the reader will think of it too.

**8. Limits.** The qualities that shape this design, with numbers: how many, how
large, how fast, on which thread. For each one, what it forces. When a number
carries the whole design, measure it, or say what the design does if it turns
out worse.

**9. Proof.** A table: each `S` of section 2, the example that shows it (given,
when, then), and how it is checked: unit test, integration test, by hand.
Someone else must be able to say yes or no.

**10. Impact.** Formats, other designs, existing content and tests that change,
and what is deleted. Not the order of work: that is a [plan](plans.md).

A small design has the bold sections and fits on a page. In a small one, section
6 can be one part and one walk through.

## Strong and weak

| Section      | Strong                                                                                                                                                | Weak                                         |
| ------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------- |
| Why          | Parking five cars means creating every door and wheel by hand. When the artist exports the car again, nothing updates.                                | Scene composition lacks flexibility.         |
| What happens | The artist renamed a door you had opened. The car updates; your change is kept, listed, and applies again if the door returns. The scene still cooks. | Missing nodes are handled gracefully.        |
| The idea     | An instance stores only what you changed. Everything else comes from the source.                                                                      | A flexible, modular instancing framework.    |
| Terms        | A _kept change_ is a change whose node is gone: inert, listed, removable.                                                                             | Orphaned overrides may exist.                |
| Promise      | Returns every node with its final values, and the changes that found no node. Builds nothing and touches no live scene.                               | `SceneComposer` manages composition.         |
| Decision     | One function resolves values for the cooker, the runtime and the editor. Four copies would be four chances to disagree.                               | We use a service for separation of concerns. |
| Limit        | The render thread never waits for the disk, so a missing page draws its coarser parent.                                                               | It must be fast.                             |
| Proof        | Given a changed door, when the scene file is renamed, then the change still applies.                                                                  | Unit tests cover the feature.                |

- State as fact only what you read, and link it. Say when something is an
  assumption.
- Leave out the story of your work, progress, slices and dates.
- Say it once. A table, a diagram and a paragraph that repeat each other cost
  the reader three times.

## A pack of documents

Split when the parts belong to different modules, or when one document can no
longer be read in one sitting. A pack is a folder with the subject's name:

```text
scene-instances/
├── README.md         sections 1 to 5 and 7 for the whole, and the table of the parts
├── composition.md    one part: its promise, its design, its own decisions and proof
└── editing.md
```

- `README.md` can be read alone and gives the reader the whole. Its table of
  parts links each file, with its module and what it decides.
- A part starts with its own
  [purpose, status and review](documentation.md#how-a-document-starts), and one
  sentence on its place in the whole. It uses the terms and the `S` and `D`
  numbers of `README.md` and never repeats them.
- A part that belongs to the engine stays free of the editor. The editor's part
  links to it, never the other way round.

## Before you hand it over

Check, and fix what fails:

- The mockup opens, its controls work, and it shows every `S` that has something
  to see, in the words of section 5.
- Every `S` is served by a part in section 6, which also says who shows what the
  person sees, and has a row in section 9.
- Every part in the table has a promise, and every box in a diagram is in the
  table.
- Every promise is true in every situation and at every size in section 8. If it
  has an exception, the promise itself says so.
- Every `S` was compared with the accepted designs it touches. Tell the
  maintainer about each conflict, between your design and one of them or between
  two of them, with both places. Do not pick a side silently.
- Every term is used with its one meaning.
- Every statement about today's code links to a file you opened.
- There is no open question, no "to be decided", no "handled gracefully".

Then read it as someone who was not there. From the text alone, can you explain
what it does and why not the simpler way, predict a situation it does not
mention, and point to what would change if the need changed? If not, it is
unfinished.

## Changing a design

- **Never cut, shorten or summarize design thinking**: situations, diagrams,
  examples, reasons, rejected alternatives. The code does not hold them. This
  includes designs of what we have replaced.
- Correct a wrong statement where it stands, with the smallest edit. An existing
  design keeps its own structure: restructure, move, rename or delete it only
  when that is your task, and delete only after the maintainer has seen the text
  and agreed.
- When code and design disagree, ask which was intended. Never weaken the design
  to match incomplete code.
- To review a design with the maintainer, compare all of it with the code; for a
  proposal, its section 3. Only then does its `Reviewed` date change.
- Keep the identifiers of requirements and decisions. When you merge documents,
  check that nothing of the source was left behind.

## Status, place, name

The status is the first word of the `Status` line at the
[start of the document](documentation.md#how-a-document-starts). What follows it
links the open issues or the plan.

| Status           | Means                                                         | Place                               |
| ---------------- | ------------------------------------------------------------- | ----------------------------------- |
| **Proposed**     | Under discussion. Do not build on it.                         | `design/proposals/<name>/README.md` |
| **Accepted**     | The maintainer said yes. Only the maintainer sets this.       | The same                            |
| **Partly built** | Some of it exists. Each missing part says so, with its issue. | Its own place                       |
| **Built**        | All of it exists.                                             | Its own place                       |
| **Replaced**     | Another design took over. The two link to each other.         | `design/<subject>/replaced/`        |
| **Rejected**     | The maintainer said no. It says why.                          | `design/proposals/<name>/README.md` |

- `design/` is the one in the project's folder.
  [Where designs are](../design/README.md) leads to all of them.
- **Its own place** is beside the code, in the module's `Docs/` or `docs/`, when
  one module is enough to understand it. Otherwise it is `design/<subject>/`. A
  built proposal moves there whole, and says what exists.
- **The name** is the subject, in lowercase with hyphens: `scene-instances.md`.
  No version, date, milestone or kind of document.
