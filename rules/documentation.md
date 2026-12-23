# Markdown documents

- **Purpose:** How to write, start and check any Markdown document.
- **Reviewed:** Not yet

[How a document starts](#how-a-document-starts) · [Writing](#writing) ·
[READMEs](#readmes) · [Indexes](#indexes) · [Diagrams](#diagrams) ·
[Checking](#checking) · [Root documents](#root-documents)

For READMEs, guides, references and every other document.
[Designs and proposals](designs.md) and [plans](plans.md) have more rules.

## How a document starts

With what its reader must know before relying on it, right under the title:

```markdown
# Loose root publication

- **Purpose:** How a cooked folder is published while others read it.
- **Status:** Partly built. Recovery after a crash is missing: CP-02.
- **Reviewed:** 2030-01-15
```

- **Purpose** is one sentence: what the reader finds here. It says what the
  title is too short to say, and the text below never repeats it, nor the
  status. Write it to stay true: no counts, no list of what the document holds
  today.
- **Status** is for designs, proposals and plans only. It is one word, from the
  list for [designs](designs.md#status-place-name) or for
  [plans](plans.md#the-document), then the one thing the reader must know: what
  is missing, what comes next, or what replaced it, with its link. Any other
  document describes what is there now, and has no status.
- **Reviewed** is the day the maintainer last went through the whole document
  and made sure that it is not stale. The older it is, the less the reader
  relies on the document. Set it only when the maintainer has done that review
  with you. No other edit changes it, however large. Until the first review, it
  says `Not yet`.

Add no other property. The path already says which project the document belongs
to and what kind it is, and Git says who changed it, when and why.

In a document that does not fit on two screens, the links to its sections come
next, one after the other and without a heading. Link the sections only, never
what is inside them: that list would grow with the document.

```markdown
[Scenarios](#scenarios) · [The protocol](#the-protocol) ·
[Decisions](#decisions)
```

READMEs have neither: their first paragraph is their purpose. The `README.md` of
a design with several documents is a design, and starts like one.

## Writing

- Read the code, scripts and manifests before you state something. Do not copy a
  command or a claim from an old README unchecked. Mark what you do not know
  instead of guessing, and never invent support, CI, coverage or validation.
- Update the document that owns the subject. Do not start a second one beside
  it.
- Describe what is there now. Leave out the history of the work: what changed,
  when, run results, and comparisons with an earlier version.
- When the code does not yet follow its accepted design, describe what works
  today, but never recommend what the design will remove.
- When you rewrite a document, keep its explanations, examples and diagrams. If
  something must go, show it to the maintainer first.
- Documentation work does not change code or configuration. Report the faults
  you find there.

## READMEs

A reader decides in a minute whether this is what they need. In this order:

1. What it is, what it is for and who uses it, in one paragraph.
2. The shortest example that works, or the exact commands. Take the example from
   code that uses the module today, and simplify it. Do not invent another way.
3. How it works: the few ideas a user needs, with a diagram where parts or steps
   are hard to follow in text.
4. Where to go next: links to the design, the guides and the related projects.
   Say what the reader finds behind each link.

A README is not a reference. Name only the types a user starts from, and show
how to get them. The code documents the rest.

No badges, exhaustive file trees or repeated setup. Put a list of facts in a
table. When one subject fills several screens, give it its own document and link
it.

## Indexes

An index is a `README.md` that leads to other documents, such as
`design/README.md`. It has one job: from the root of the repository, link by
link, anyone reaches the document they need, a person or an agent that was asked
a question.

- **It lists subjects**, one line each: the name of the subject, linked to its
  folder, or to its document when it has only one. The names of the documents
  and their purposes do the rest.
- **It says nothing about them.** No questions, answers, summaries, states or
  counts. Each would be a copy, and the copy goes stale when the document
  changes. What a document holds is in its [purpose](#how-a-document-starts),
  and nowhere else.
- **It does not list what is found by its place.** Every project and module may
  have a `README.md`, and whoever works on it
  [reads it](../AGENTS.md#what-to-read). The same goes for `AGENTS.md`,
  `ROADMAP.md` and the plans in `plan/`. A document with a name of its own is
  linked: from the index, or from the README of its module.
- **One index leads to a subject**: the nearest one above it. That index leads
  to the documents beside the code too, through the `Docs/` folder of their
  module.
- **It changes only when a subject appears, moves or goes**, in the same change.
  When it has to change more often, it says too much.

## Diagrams

Draw them in Mermaid, with its current syntax: `flowchart` and never `graph`,
`sequenceDiagram`, `stateDiagram-v2`, `classDiagram`, `erDiagram`.

```mermaid
flowchart LR
  author([Author]) -->|edits| doc["Open<br/>document"]
  doc -->|saves| file[("Scene file")]
  file -->|cooks| pak[("Cooked<br/>content")]
```

**No label may be cut off when the diagram is rendered:**

- Keep a label to a few words, about 20 characters a line, and break a longer
  one with `<br/>`. The explanation goes in the text under the diagram.
- Quote a label that has punctuation, brackets or a line break.
- Keep the titles of subgraphs shorter than what is inside them.
- Do not set fonts, font sizes, bold text or fixed widths: they make the text
  wider than the box that was measured for it.
- One diagram shows one idea, with about ten boxes at most. Split a larger one.

Render each diagram you add or change, and look at it: every label is complete
and no line crosses a text. To render without installing anything, load Mermaid
11 from a CDN in a temporary HTML page outside the repository, and open it in a
browser. If you cannot render it, say so. When the code changes, correct the
diagram; never remove one without a replacement.

## Checking

Once, when the document is finished, from the repository root:

```powershell
uv run --locked --no-sync --no-active pre-commit run --files rules/documentation.md
uv run --locked --no-sync --no-active pre-commit run markdownlint --hook-stage manual --files rules/documentation.md
```

- The hooks wrap the text at 80 columns and rewrite the file, so the first run
  may report a failure. Run them again: they must pass.
- The second command must pass too. It never runs on a commit, so run it
  yourself. The usual fault is bold text used as a heading: make it a heading,
  or put it in a sentence.
- Check that links and anchors work. Say what was not checked.

## Root documents

Each of these answers one question about a project, and its place is the
project's root. Not every project has them all: do not create a missing one, or
move an existing one, unless you are asked to.

| Document            | Answers                                                                                                                                  |
| ------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- |
| `README.md`         | What is this? How do I get it running? Where do I go next?                                                                               |
| `ARCHITECTURE.md`   | What are the parts, why these, what does each own, and what must never happen between them?                                              |
| `BUILD_SYSTEM.md`   | How does it build, and what must I respect when I change that?                                                                           |
| `PROJECT_LAYOUT.md` | Where does a new file go?                                                                                                                |
| `ROADMAP.md`        | What are we doing now, what comes next, what is for later, and what is done? One line per item, linked to its [plan](plans.md) or issue. |
| `design/README.md`  | Which subjects have designs, and where are they? It is an [index](#indexes).                                                             |

They describe the project as it is now and leave detail to the designs. Only
`ROADMAP.md` carries status.

In a `ROADMAP.md`, the title of a project that has milestones starts with an
icon, so that the eye finds it. No other title has one. The section of a version
starts with the links to its projects. Beside a code, say in words what it
stands for.

A roadmap tracks the projects and their milestones, so that the reader knows
where we are. The milestones of a project are in their order. How the work is
scheduled is decided in the [plans](plans.md): the roadmap only warns the
planner.

Such a warning is a note under the table, and its number (¹) stands beside the
milestone whose planner needs it. Before you write one, ask who would plan
differently after reading it. If nobody would, leave it out.
