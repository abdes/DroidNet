# Better designs for Oxygen

Last updated: 2026-12-22

This is the working paper for
[S6 of the documents plan](../oxygen-documents.md#s6-contains-what-it-should):
improving the design documents of Oxygen.Engine and of the Oxygen Editor. It
says what we are after, what I learned from your designs and from other
projects, what I will do, how we will know it worked, and where you decide. It
goes away when the job is done.

- [The goal](#the-goal)
- [What your designs taught me](#what-your-designs-taught-me)
- [What other projects taught me](#what-other-projects-taught-me)
- [The strategy](#the-strategy)
- [What each root document holds](#what-each-root-document-holds)
- [Names and places tried on real documents](#names-and-places-tried-on-real-documents)
- [How we will know it works](#how-we-will-know-it-works)
- [Where you decide](#where-you-decide)

Every document follows the rules for [designs](../../rules/designs.md) and
[root documents](../../rules/documentation.md#root-documents). Beside this page:
[the documents we have](documents.md). What I find in code and in designs goes
in the [roadmap](../../ROADMAP.md#to-decide).

## The goal

You named four problems: designs mixed with plans, designs too big to check and
maintain, designs without a focus in scattered places, and no shared way to take
an idea from proposal to accepted to built. My first answer attacked the
documents. The problems are about people, so the goal is stated as what people
can do.

> A person who joins Oxygen, or you after a year away from a subsystem, can open
> its design, understand how it works and why it is that way, know what is
> really there, and change it without breaking the idea behind it.

Seven outcomes follow. When two of them pull apart, the earlier one wins.

1. **No thinking is lost.** Every scenario, diagram, timeline, worked example,
   derivation, reason and rejected alternative in the documents today is still
   there at the end, or you decided otherwise after seeing it. That includes the
   designs of systems we have replaced.
2. **The idea comes across.** After one sitting, a reader can explain a
   subsystem's central idea and answer "why not the simpler way?".
3. **What is built is plain.** Anyone can tell, section by section, what exists,
   what does not, and when that was last true, without searching the code or a
   ledger.
4. **Things are where you look for them.** From the project's front page, a
   question leads to its document in a couple of steps, and each document stays
   on one subject.
5. **The engine stands on its own.** Oxygen.Engine is a project with its own
   designs, and nothing in it needs the editor to be understood. The editor is a
   project that depends on the engine and says what it needs from it. DroidNet
   holds both and owns neither's designs.
6. **An idea has a path.** How a proposal is written, discussed, accepted, built
   and turned into the design is learned by reading a good one from this repo.
7. **It costs little to keep true.** Changing the code and its design together
   is the easy way to work. Nobody maintains a second copy, a tracker or a form.

What the goal is not: fewer lines, uniform documents, or a check that passes.

## What your designs taught me

I read the opening and structure of every design of both projects, and a smaller
number in depth, which [the document list](documents.md) marks.

### What makes the best ones good

| Design                                                                                                          | What it does that I should learn from                                                                                                                                                 |
| --------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| [Occlusion](../../projects/Oxygen.Engine/design/vortex/occlusion.md)                                            | Gives the safety idea before any mechanism: history only decides in which phase a draw is drawn, never whether it is drawn. Every later section can be checked against that sentence. |
| [Scene instances](../../projects/Oxygen.Editor/design/scenes/scene-instances.md)                                | Opens with five cars on a quay and a watchtower placed four times. The same Harbor scene then carries every term, rule and decision to the end.                                       |
| [Bindless architecture](../../projects/Oxygen.Engine/design/vortex/bindless-architecture.md)                    | Separates three identities people confuse, then gives one question that settles which one you need.                                                                                   |
| [Cascaded shadows](../../projects/Oxygen.Engine/design/vortex/replaced/conventional-shadow-map-architecture.md) | Teaches the theory with its papers, then says which part Oxygen takes and which attempt failed and how badly.                                                                         |
| [Asynchronous IO](../../projects/Oxygen.Engine/src/Oxygen/Serio/Docs/async_io.md)                               | Puts each rule beside the lifetime that explains it, then shows a whole class that follows them.                                                                                      |
| [Input triggers](../../projects/Oxygen.Engine/src/Oxygen/Input/Docs/Triggers/Chain.md)                          | Draws what happens over time. For a chain, the timeline is the design.                                                                                                                |

They have no common outline. What they share is an order: a situation, an idea,
then the mechanism, with the reason beside each choice.

### What gets in the way elsewhere

These are the causes I found, with the place that shows each most clearly.

- **A template that cuts ideas apart.** The editor asks every design for the
  same fifteen sections, and 32 of its designs follow it. In
  [viewport and tools](../../projects/Oxygen.Editor/design/scenes/viewport-and-tools.md),
  looking through and piloting a camera, a lovely piece of design, sits under
  "Data Contracts", because the outline has no place for it. Scene instances is
  the clearest of the editor's designs, and it left the outline behind.
- **Delivery written into the design.**
  [Post-processing](../../projects/Oxygen.Engine/design/vortex/post-process-service.md)
  has real depth on exposure over time, sharing and recovery. A reader meets
  slice numbers, a past milestone and byte offsets first. Across Vortex, headers
  still say `ready` or `in_progress` with a phase and a deliverable number, even
  where the work has long been validated.
- **One subject in two documents.** Geometry, material, buffer and texture
  cooking each have an architecture under `design/content-pipeline/` and a
  pipeline design beside the code, and both explain the stages.
- **Engine design kept in the editor.** What the engine does to compose scenes,
  928 lines from node identity to the live API, is section 7 of the editor's
  scene instances. The engine's own document sends its readers there. Thirty-one
  engine documents, milestone records included, link into the editor's designs.
- **Reasons separated from the system that uses them.** Vortex fits shadow
  cascades to visible receivers and culls with a receiver mask. Its
  [shadow service](../../projects/Oxygen.Engine/design/vortex/shadow-service.md)
  lists the steps. The papers behind them, the first attempt that culled
  nothing, and the reason for a coarse and a fine mask are only in the design of
  the previous renderer, and nothing connects the two. That design also argues
  for a depth test Vortex does not have, which is a question worth asking you. I
  had deleted it as retired.
- **Proposals that never became designs.** Cooked sources, cooked content
  builders, the examples project, source mounts and root publication are built
  and still sit under `proposals/`.
- **No front door to the engine's designs.** Vortex has one, and it is good: it
  starts from the reader's question. The engine's `design/` folder has none.

None of these is cured by removing text.

## What other projects taught me

I read the sources below, except where noted. I took what serves the goal and
left the rest.

| Source                                                                                                                                                                                 | What it shows                                                                                                                                                              | What I take                                                                                                                                            |
| -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Peter Naur, [Programming as Theory Building](https://gist.github.com/onlurking/fc5c81d18cfce9ff81bc968a7f342fb1) (most of it)                                                          | What matters is the understanding people hold of why a program is as it is. Documents carry only part of it, and a program whose theory is lost decays even while it runs. | The designs are the best trace of your theory of Oxygen. I can carry it, connect it and protect it. Where it is missing I must ask you, not invent it. |
| [SQLite, Atomic Commit](https://www.sqlite.org/atomiccommit.html)                                                                                                                      | One subject at length: assumptions first, then the commit step by step with a picture for each, then what can go wrong.                                                    | Length is fine when each step builds on the last. Use pictures for things that happen over time.                                                       |
| [PostgreSQL, B-tree README](https://raw.githubusercontent.com/postgres/postgres/master/src/backend/access/nbtree/README)                                                               | Lives beside the code. Starts from the papers, says where PostgreSQL differs and why, and puts the reason next to each rule.                                               | Keep the lineage and the reasons where the mechanism is explained.                                                                                     |
| [TigerBeetle, Architecture](https://raw.githubusercontent.com/tigerbeetle/tigerbeetle/main/docs/ARCHITECTURE.md)                                                                       | A problem, an overview, then one decision after another with its motivation, and links to deeper documents.                                                                | A project's top document can be a chain of reasons, not a list of modules.                                                                             |
| [Filament](https://google.github.io/filament/Filament.md.html) (its opening and part of the text)                                                                                      | States its principles in order, then justifies each choice against them. Marks unfinished parts where they belong.                                                         | Say "not built yet" in the section it concerns.                                                                                                        |
| [Rust compiler guide](https://rustc-dev-guide.rust-lang.org/overview.html)                                                                                                             | What the compiler does before how it does it. Facts that age carry their date.                                                                                             | Date the statements that age, not the whole document.                                                                                                  |
| matklad, [ARCHITECTURE.md](https://matklad.github.io/2021/02/06/ARCHITECTURE.md.html)                                                                                                  | A short map: where things are, how they relate, and which rules hold by absence.                                                                                           | A front page for each project that only holds what rarely changes.                                                                                     |
| Diátaxis, [explanation and reference](https://diataxis.fr/reference-explanation/)                                                                                                      | Understanding and looking things up are different acts, and each spoils the other when they are interleaved.                                                               | Move byte layouts and field tables to their own part of a document. Keep them.                                                                         |
| Malte Ubl, [Design Docs at Google](https://www.industrialempathy.com/posts/design-docs-at-google/)                                                                                     | A design records trade-offs. Without a real trade-off, there is nothing to write.                                                                                          | The test for whether a proposal is needed.                                                                                                             |
| [Rust](https://github.com/rust-lang/rfcs/blob/master/0000-template.md) and [Bevy](https://github.com/bevyengine/rfcs/blob/main/template.md) RFCs                                       | A proposal first teaches the idea as if it already existed, and only then specifies it. Acceptance follows a discussion.                                                   | The order for our proposals. Our best ones already do it.                                                                                              |
| [Fuchsia RFCs](https://fuchsia.dev/fuchsia-src/contribute/governance/rfcs/TEMPLATE)                                                                                                    | A proposal is not the documentation of the feature.                                                                                                                        | The step we are missing: turning the accepted proposal into the design.                                                                                |
| [Kubernetes enhancements](https://github.com/kubernetes/enhancements/blob/master/keps/sig-architecture/0000-kep-process/README.md)                                                     | States, checklists and sign-offs, and an open admission that the process breeds resentment.                                                                                | What to stay away from, with one owner and no committee.                                                                                               |
| [Godot proposals](https://github.com/godotengine/godot-proposals)                                                                                                                      | A proposal must start from a problem someone has. It may not be written by an AI.                                                                                          | The idea and its reasons must come from you. I can draft, question and check. I cannot be where the thinking comes from.                               |
| Lethbridge, Singer and Forward, [a study of how engineers use documentation](https://courses.cs.duke.edu//cps196.1/fall11/classwork/Lethbridge-Singer-Forward-2003.pdf) (summary only) | Outdated documentation often stays useful.                                                                                                                                 | A design with an old detail is worth correcting, not replacing.                                                                                        |

I looked for how Frostbite and Our Machinery kept their internal designs, and
found nothing I could rely on.

## The strategy

### One set at a time

1. **The documents are in their places first**, by
   [the plan for that](../oxygen-documents.md).
2. **Then one set at a time.** A set is a subject small enough to be read whole,
   with its code, in one piece of work, and it is finished before the next one
   starts. No decision about a document comes from reading part of it.
3. **At the end, everything once more**, to find what was missed between sets
   and where I drifted from the goal.

Within a set, in this order:

1. **Read all of it**, and the code it describes. No judgement from a title, a
   header or a search.
2. **Write down what it teaches**: its central idea, its reasons, its pictures
   and examples. This is what I must not damage, and you can correct me before I
   start.
3. **Propose what each document needs**, from the ways below, and wait for you.
   Many need only a correction and a true header.
4. **Do it, check it against the outcomes**, and show you the result.

### Seven ways to help a document

| Way           | When                                             | What happens to your text                                                                                                       |
| ------------- | ------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------- |
| **Keep**      | It already teaches well                          | Stays. Wrong facts are corrected in place.                                                                                      |
| **Open**      | The depth is there, the way in is missing        | Stays. It gains a beginning: a situation, the central idea, a picture. I draft it from your text and you confirm it.            |
| **Untangle**  | Design, delivery and reference are interleaved   | Moves whole. The design reads on its own, layouts become its reference part, and delivery history goes to its milestone record. |
| **Divide**    | One document answers several separate questions  | Moves whole, cut where one question ends and the next begins.                                                                   |
| **Join**      | Two documents explain one subject                | Both are read side by side and each explanation gets one home. Where they disagree, the code and you decide.                    |
| **Connect**   | It describes a system we replaced                | Stays, marked as an ancestor. It says what replaced it and which ideas live on, and the living design links back to them.       |
| **Set aside** | It is a plan, a review or a record, not a design | Untouched. We look at these last, one by one, together.                                                                         |

Nothing is deleted under any of them. If I think something should go, I show you
the text and say why, and you decide.

### Where things go, and showing what is built

The rules settle the root documents, the folders, the header, the statuses and
the names. Two things about how we apply them:

- **Moves come apart from edits.** A document is moved or renamed in one step
  and its words are changed in another, so you can always see what changed.
- **Engine text found in the editor's documents goes home to the engine**,
  whole. Where an engine document explains itself through the editor, it names
  the need instead: a host that authors scenes, a tool that previews them.

### From an idea to a design

I will propose this path at its checkpoint, using
[virtual geometry](../../projects/Oxygen.Engine/design/proposals/virtual-geometry/README.md)
and
[portable references](../../projects/Oxygen.Engine/design/content/portable-references/README.md)
as the examples to learn from:

1. **Someone has a problem.** The proposal starts from their situation and says
   what they should experience instead.
2. **The idea is taught** before it is specified, with the choices that were
   weighed.
3. **You discuss it**, and accept it when you are convinced. The proposal keeps
   what the discussion changed and why.
4. **It is built**, and what building teaches goes back into the text.
5. **The proposal becomes the design.** The same document moves to its place,
   now speaking about what exists. Its scenarios and reasons come with it.

[The rules for designs](../../rules/designs.md) say which questions a good
design answers.

### Tracking what I find

A finding goes in the roadmap of the engine, of the editor, or of the
repository, under "To decide". It must be exact: which document and line, what
it says, which code and line, and what the code does. Until that is done it is
marked as suspected.

| A confirmed finding                             | What happens                                                                      |
| ----------------------------------------------- | --------------------------------------------------------------------------------- |
| The text is wrong and we agree on what is right | It is corrected in the document at once.                                          |
| Anything else, in code or in design             | It stays in the roadmap until you decide: a proposal, a GitHub issue, or drop it. |
| I cannot tell what was intended                 | I ask you, with both sides quoted. Then it is one of the two above.               |

A set is finished only when each of its findings is corrected or in the roadmap.

## What each root document holds

For writing the ones that are missing or weak.

### README.md

_"What is this, and where do I go?"_ For anyone who arrives.

- What the project is and what it is for, in a paragraph a stranger understands.
- The shortest path that works from a fresh clone to something running.
- Where to go next: the other root documents, the designs, the roadmap.

It has no design, no build theory and no list of features to come.

### ARCHITECTURE.md

_"What are the parts, and why these?"_ For whoever is about to change something.

- The forces that shaped the project, and the principles that follow from them.
- A picture of the parts and what flows between them.
- Each part: what it owns, what it refuses to own, and a link to its design.
- One journey from end to end: a frame in the engine, an edit in the editor.
- The boundaries that must hold, above all the things that must never happen.

It holds only what rarely changes. How a part works inside is in its design.

### BUILD_SYSTEM.md

_"How does it build, and what must I respect when I change that?"_ For whoever
changes the build.

- Who the build serves, and the principles behind it.
- Tools and versions, by linking to the file that decides each one.
- How source becomes output: dependencies, generation, compilation,
  installation.
- How to add a module, a dependency, a generator or a test.
- What the project gives to others, and what it takes from them.
- The everyday commands.

The engine has one. C# projects share `tooling/doc/build.md` and
`rules/managed-code.md`.

### PROJECT_LAYOUT.md

_"Where does this go?"_ For whoever is about to add a file.

- The top-level folders, each with its purpose.
- The shape of a module or project, and of its tests.
- The questions that settle where new code belongs.
- What is generated and never committed.

### ROADMAP.md

_"What are we doing now, and what comes next?"_ For whoever picks up work, and
for the maintainer who decides the order.

DroidNet, the engine and the editor each have one. It holds the order of the
work and points to the plans. Each plan is a document of its own in `plan/`,
written as [the rules for plans](../../rules/plans.md) say.

- The goal of the current version, in a few sentences.
- **Now**, **Next**, **Later** and **Done**: one line for each piece of work,
  with what it gives and a link to its plan. Work without a plan yet links to
  its issue.

Moving a line from one list to another is the only status it carries. The slices
and their state are in the plan and are never repeated. DroidNet's roadmap has
the work of its own projects, and links to the roadmaps of the engine and the
editor.

### design/README.md

_"Which design answers my question?"_ The map of the designs, ordered by the
questions people ask, with one line for each. A design it does not list does not
exist as far as a reader is concerned.

### One more, when a project has it

**PRD.md** says what users need and what is out of scope. The editor has one and
keeps it. I do not propose to invent one for the engine.

## Names and places tried on real documents

The rules tried on documents of every kind. A document gets its name when its
set is worked on.

| Today                                                              | Under the baseline                                                            | Status at its top               |
| ------------------------------------------------------------------ | ----------------------------------------------------------------------------- | ------------------------------- |
| `design/vortex/occlusion.md`                                       | `design/vortex/occlusion.md`                                                  | Built, not checked yet          |
| `design/vortex/sceneprep-refactor.md`                              | `design/vortex/scene-preparation.md`                                          | Built, not checked yet          |
| `design/proposals/temporal-resolve/README.md`                      | `design/proposals/temporal-resolve/README.md`                                 | Accepted                        |
| `design/vortex/milestones/VTX-M05D/`                               | `plan/vortex/VTX-M05D/`                                                       | A plan: done                    |
| `design/vortex/replaced/conventional-shadow-map-architecture.md`   | `design/vortex/replaced/cascaded-shadow-maps.md`                              | Replaced, by the shadow service |
| `design/proposals/cooked-sources/README.md`                        | Beside the Cooker, `Docs/cooked-sources.md`                                   | Built, not checked yet          |
| `design/proposals/virtual-geometry/`                               | Stays                                                                         | Proposed                        |
| `src/Oxygen/Input/Docs/Triggers/Chain.md`                          | `src/Oxygen/Input/Docs/triggers/chain.md`                                     | Built, not checked yet          |
| `src/Oxygen/Cooker/Docs/Import/geometry_work_pipeline_v2.md`       | `src/Oxygen/Cooker/Docs/Import/geometry-pipeline.md`, if it stays separate    | Decided with its twin           |
| `projects/Oxygen.Editor/design/scenes/scene-instances.md`          | `design/scenes/scene-instances.md` in the editor; section 7 to the engine     | To be settled by its set        |
| `projects/Oxygen.Editor/plan/scene-explorer-dynamictree-design.md` | `design/scenes/scene-explorer.md`, read together with the design of that name | To be settled by its set        |

## How we will know it works

Each outcome has a test that can fail. I run them on every document I change,
except the last two, which only you can judge.

| Outcome                      | Test                                                                                                                                                                                                                  | It fails when                                                 |
| ---------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------- |
| 1. No thinking is lost       | Every paragraph, table, diagram and listing of the old text is matched to its place in the new one. You get the list of everything not carried word for word, each with its reason.                                   | One block has no place and no decision from you               |
| 2. The idea comes across     | Before I touch a document, I write the questions it should answer, mostly "why" and "what happens if", and you add yours. A fresh reader with no other context answers them from the old text, then from the new one. | The new text does worse on any question, or no better overall |
| 3. What is built is plain    | Pick five statements at random and tell from the document alone whether each is built. Then check the code.                                                                                                           | The document does not say, or says it wrong                   |
| 4. Things are where you look | You give me questions in your own words. Someone follows them from the project's front page.                                                                                                                          | The path is guessed, or takes more than a few steps           |
| 5. The engine stands alone   | Read the engine's document without opening anything outside `projects/Oxygen.Engine`.                                                                                                                                 | Something needed is missing                                   |
| 6. An idea has a path        | Your next real proposal is written this way.                                                                                                                                                                          | You find yourself working around it                           |
| 7. It costs little to keep   | The next feature changes code and design together.                                                                                                                                                                    | The design was updated afterwards, or not at all              |

The fresh reader in the second test is an AI agent. It can show that a text got
worse. It cannot show that a person was helped, so it never replaces your
judgement.

## Where you decide

I stop at each checkpoint and wait. Nothing is committed until you say so, your
code is never touched, and each step is small enough to read in one sitting.

| Checkpoint                 | What I bring                                                                                   | What I need from you                                                 |
| -------------------------- | ---------------------------------------------------------------------------------------------- | -------------------------------------------------------------------- |
| **0. The goal**            | This paper                                                                                     | Done: mostly good, the common rules were missing.                    |
| **1. The rules**           | [`rules/`](../../rules)                                                                        | Done.                                                                |
| **2. The first set**       | The input documents: the rules applied, facts corrected                                        | Do the rules work? Is this how carefully you want your text handled? |
| **3. The root documents**  | Those of the engine, then those of the editor                                                  | Would a newcomer find their way in?                                  |
| **4. A hard one, before**  | Post-processing: what I think it teaches, the reader's questions, and where each part would go | Did I understand it? Add the questions I missed.                     |
| **5. The hard one, after** | The new text beside the old one, with the test results                                         | Would you give this to an engineer joining the renderer?             |
| **6. The way of working**  | How a proposal becomes a design, explained through your own best documents                     | Is this how you want to work?                                        |
| **Then, set by set**       | Before: what the set teaches and what I would do. After: the result.                           | Go, change, or leave alone                                           |
| **Last**                   | Plans, reviews and records, then the pass over everything                                      | What stays, and whether the goal was met                             |

If a checkpoint shows I misunderstood, I go back to the goal before I try again.
If it happens twice in a row, we stop and you decide whether I am the right one
for this job.

I give no estimate for the whole. After checkpoint 5 I will know what a hard
document costs, and I will tell you then.
