---
name: what-next
description:
  Answer "what's next?", "what should we work on?" or "what now?" for this
  repository or one of its projects, from its roadmaps, plans, Git state and
  code. Use for /what-next, /what-next <project>, and any question about which
  work to do next.
---

# What next

- **Purpose:** How to answer "what's next?" with one recommendation that is true
  and can start now.
- **Reviewed:** Not yet

[List the open work](#1-list-the-open-work) ·
[Narrow to three](#2-narrow-to-three) ·
[Prove each of the three](#3-prove-each-of-the-three) ·
[Attack your choice](#4-attack-your-choice) · [Answer](#5-answer)

The maintainer asks this several times a day, and acts on the answer. A wrong
state costs them a day; a long survey costs them the morning. You only read:
change nothing, build nothing, run no tests.

The question can name a project, as in `/what-next editor`. Without one, answer
for the whole repository, and still recommend one thing.

Everything you need is in the repository today. Names, order and states from
memory, from an earlier answer or from this file are not evidence.

## 1. List the open work

From the root of the repository, with the project when the question names one:

```powershell
uv run --locked --no-sync --no-active python tooling/skills/what-next/list_open_work.py [project]
```

It reads every roadmap and plan, and prints: the work in flight, the open
milestones, what nothing open blocks, how much waits for each, what is blocked,
and where the plans speak of order. Do not read the roadmaps and plans yourself
on top of it; they are long. Open only the lines it points to.

- `!` marks what it could not read. Read that yourself, or the answer has a
  hole.
- If it finds no roadmap or fails, do the same by hand: the roadmaps, then the
  status line and the slice table of each active plan. Do not repair the script,
  and do not try other ways to start it.
- When it failed, or could not read a file, begin the answer with that: the
  message it printed, and what you read by hand instead. The maintainer has to
  know that the answer is less certain, and that the script needs a repair.
- It repeats what documents say. Nothing in it is a fact yet.

## 2. Narrow to three

Rank with these rules, in this order. The first rule that separates two
candidates decides, so that two people who ask today get the same answer.

1. **What can really start.** Drop what is blocked. A design to complete, a
   review or a decision by the maintainer is a blocker too: then the next step
   of that work is the design or the decision, and it ranks as such.
2. **The maintainer's own order.** Open every line about order that touches a
   candidate, with the lines around it. An order they wrote beats everything
   below. Note how far it reaches: an order inside one plan ranks the rows of
   that plan, and says nothing about another plan.
3. **Finish what is open.** Work on a branch that is not merged comes before
   work that has no branch, the current branch first, then its parent. The plan
   that names the branch says which step is next. A milestone "in progress"
   without a branch is not open work in this sense: it only has parts left.
4. **What waits for it.** Prefer what frees the most work in other plans, then
   the start of the longest chain. A plan's own later slices do not count: they
   wait for any first slice.
5. **The smaller one**, when nothing above separates them.

A question about one project gets an answer about that project. When the current
branch is about something else, give it one line, apply the rules to the
project's own work, and do not count that branch. A branch merges into its
parent, the one it was cut from: do not assume another target.

Keep the first three. A milestone called "next" or "current" is a candidate, not
an answer.

## 3. Prove each of the three

Documents are often wrong about what is done, in both directions. For each
candidate, read its section in the plan, then its issue if it has one, then the
code:

- Find the code that would do the thing, and **read the body of the function**,
  and of what it calls. A name, a call, a comment or a commit message proves
  nothing.
- "Not built", "no test" and "nothing uses it" are claims too, and the easiest
  to get wrong. Search the whole project, not the folder you expect, by what the
  code does and not only by the name you expect. Then write what you searched.
  This holds as well when a plan says it: a plan repeats what its writer missed.
- When you give a number, say what you counted, and where.
- Look for its test. Code without the proof that the plan asks for is not done.
- For each claim the plan makes about today ("today it does not…"), check that
  it still holds.
- For each thing it needs, check that it is really there.

If the proof changes the state of a candidate, go back to step 2 with the truth.
Stop when the first choice is proven and you can say why the second is second.
Fifteen to twenty-five tool calls are enough. Do not check what cannot change
the answer.

## 4. Attack your choice

Before you answer, try to break it:

- What would the maintainer say against it? If they would say "but X blocks it",
  "that is done" or "I decided otherwise", did you check?
- Is it the first step that somebody can start this morning, or the name of a
  milestone?
- Would the second candidate win if one assumption were wrong? Name that
  assumption in the answer.
- Which rule of step 2 put it first? Name it in the answer, in plain words.
- Which part is written by the maintainer, and which part is your judgment? Say
  it. Never present your ranking as theirs.

## 5. Answer

Short: 250 words at most, the table included. Cut what does not help to decide.
Lead with the recommendation. Link each file and issue you name. Give each code
with what it means, because nobody remembers codes.

```markdown
**Next: <the first concrete step, in plain words>** (<code>)

**Why:** <what it frees or ends; the maintainer's own order, if there is one>

**State:** <what exists and what is missing in the code, with file:line>

**Start with:** <the first action>, after reading <at most three documents>

**Before it:** <a decision, a size or a branch that the plan still lacks>

| Not now            | Why                                 |
| ------------------ | ----------------------------------- |
| <second candidate> | <the reason, and when it would win> |
| <third candidate>  | <the reason>                        |

**In flight:** <what is uncommitted or waiting, and what ends it>

**Found wrong:** <each false state or contradiction met on the way, and where>

**Not checked:** <what the answer rests on and you did not verify>
```

Leave out a line that has nothing to say.

If the honest answer is that a decision of the maintainer comes first, the
recommendation is that decision: what to decide, the options, and the one you
would take.
