# Working in this repository

This file has two parts: what else you must read, and the rules of every task.

## What to read

Read the code you need, and these documents, in this order:

1. **The project you change.** Find it on the left and read the file on the
   right. If you change several projects, do it for each.

   | Project                                                                             | Must read                                  |
   | ----------------------------------------------------------------------------------- | ------------------------------------------ |
   | The engine: `projects/Oxygen.Engine/`                                               | [Engine](projects/Oxygen.Engine/AGENTS.md) |
   | The editor: every `Oxygen.Editor`, `Oxygen.Editor.*` and `Oxygen.Managed.*` project | [Editor](projects/Oxygen.Editor/AGENTS.md) |
   | A project not listed above                                                          | Its `README.md`                            |

   Then read the `README.md` of each module you change, in the engine and in the
   editor, when it has one. No index lists them: their place is enough to find
   them.

2. **The kind of work you do.** Several rows can apply; read the file of each.
   Read it once, before you start that kind of work, even when you only propose
   the change in your answer. Creating, changing and deleting all count.

   | Work                                                       | Must read                                                        |
   | ---------------------------------------------------------- | ---------------------------------------------------------------- |
   | C# tests                                                   | [C# tests](rules/csharp-tests.md)                                |
   | New WinUI test project                                     | [The template](tooling/samples/AppSdkWinUITestProject/README.md) |
   | Designs, proposals                                         | [Designs](rules/designs.md)                                      |
   | Plans                                                      | [Plans](rules/plans.md)                                          |
   | Any Markdown document, these included                      | [Markdown documents](rules/documentation.md)                     |
   | Building or testing C#, WinUI, C++/CLI                     | [Managed code](rules/managed-code.md)                            |
   | Python, tooling, hooks                                     | [Tooling](rules/tooling.md)                                      |
   | Commits; and before you start, work too big for one commit | [Git](rules/git.md)                                              |

3. **The design of what you change**, before you change how it behaves or how it
   is built. Find it through [where designs are](design/README.md). Then read
   the documents it references that are relevant to the work you need to get
   done.

- When the left side of a row describes your work, read the file on its right
  before you continue. Do not guess what it says or rely on memory.
- When a document references another, read that one if it is relevant to your
  work. Skip it if it is not.
- Once read, a file stays read. Read it again only if you no longer have its
  content.

## Rules of every task

### Design and code

- Put behavior in the module and the API that own it. Respect module boundaries.
- When a public API is inadequate, fix it in its owner. Do not work around it
  with pass-through functions, ad hoc bridges or compatibility shims.
- Finish what you replace: delete the old path, unused fields and dead code in
  the same change.
- Look for an existing capability before you build a new one.
- Extract a shared mechanism when it has real users. Keep what is specific to a
  feature in that feature. Do not build frameworks for a future that may not
  come.
- Name things after what they are or do. Do not use vague names such as `util`,
  `helpers`, `common`, `misc` or `manager`.
- Identify an error by its type or its code, never by the text of its message.
- A comment says what the code does. When you change one, change the other in
  the same edit.
- C# is modern C# with zero analyzer warnings, from the first edit. An ordinary
  build does not show them: know the rules in `.editorconfig` and
  `stylecop.json`. Correct a warning in the code; never silence it to move on.
- Follow the dominant style of doc comments in the repository. Write concise and
  useful documentation, with no analyzer warnings.
- C# logging follows `projects/Aura/src/Drag/TabDragCoordinator.Logs.cs`.
- Validate data with its schema first. Write manual checks for what the schema
  cannot express.

### Decisions

- Research a decision that is not obvious. Present the alternatives and their
  tradeoffs, briefly.
- Get the maintainer's approval before you change an accepted contract.
- When a design, a rule or the scope looks wrong, say so early, with evidence,
  and stop the work that depends on it. Never weaken a rule or narrow the scope
  to fit your code.
- When two documents conflict, stop and say so. Do not guess which one is right.
- When the scope changes, correct the designs and plans it affects before you
  implement it.
- Record each decision the maintainer makes, with its reason and the rejected
  alternatives, in the document that owns the subject.
- A rule or a guide does not authorize extra work or delegation.

### Slices

- Do a task in one piece. Split it only when it does not fit in one session, or
  when the maintainer must judge one part before the next can start.
- Never split a slice you were given. If it is too large, stop and say so.

### Verifying

**A feature is verified once, when it is finished**, however many slices, steps
or sessions it takes.

| When                    | What is run                                                                                                                                                                           |
| ----------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| While you edit          | Nothing, except a test you need to find a cause.                                                                                                                                      |
| A slice is finished     | One build, then the tests of the behavior it changed, selected by name. No formatting, linting or analysis.                                                                           |
| The feature is finished | Once, before the commit, or before the merge when it has a [branch](rules/git.md#a-feature-on-a-branch): all the tests the feature touches, formatting, linting, analysis, the hooks. |

- Some of these are the maintainer's to run, such as the engine build and
  `oxytidy`. Then give the command, at the same moment and just as rarely.
- Finish all the edits first, then build once.
- When a check fails, fix everything it reported, then rerun only what failed.
- A result stays valid until you change what it covers. A new slice, a new
  session or a commit is not a reason to run it again.
- Do not verify what you already know: do not reread what you just wrote, repeat
  a search, or review the repository again after each slice.
- Anything more needs the maintainer's agreement before you run it.

### Checking your work

- Read the code or the source before you state a fact. Never present an
  assumption as a fact.
- Fix what your work turns up, such as a broken check or a small defect, in the
  same change. Trace a suspected bug until it is confirmed or ruled out. Ask
  when the fix is large or needs a decision.
- Test what can be observed, and recovery from failure. Do not test private
  calls.
- Code that compiles is not proof that a workflow works.
- Work is complete when the code, its designs and the required evidence are all
  there. If a required check was not run, the work is not complete.

### Reporting

- Say what you changed, what you verified and what remains.
- When a claim or a status turns out to be wrong, correct it promptly.

### The maintainer's files and tools

- The maintainer may edit files while you work, and the tree may be dirty. Do
  not ask for a clean tree or for the maintainer to stop.
- Preserve changes and settings that are not yours.
- Commit only after the maintainer has reviewed the changes and explicitly
  approved.
- Unless the maintainer asks you to: never push, never add attribution lines to
  commits or pull requests, and never create a worktree.
- Never commit secrets, or files that Git ignores.
- `.gitattributes` decides line endings and `.editorconfig` decides formatting.
  Look there; do not assume. Write files that way from the start.
- Preserve encoding, BOM, file permissions, and the bytes of binaries and test
  fixtures.
- Do not normalize or stage files that are not part of your task unless
  explicitly asked by the maintainer to adopt the changes.
- Never add files or settings for a particular AI product. New rules go in a
  `rules/` folder, written for people and agents alike.
