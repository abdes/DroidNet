# Markdown documents

For READMEs, guides, references and every other document.
[Designs and proposals](designs.md) and [plans](plans.md) have more rules.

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
- Start a long document with a short linked summary of its parts.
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
| `design/README.md`  | Which design answers my question? Every design is listed there.                                                                          |

They describe the project as it is now and leave detail to the designs. Only
`ROADMAP.md` carries status.
