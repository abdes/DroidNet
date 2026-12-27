# Git

[AGENTS.md](../AGENTS.md) says who approves commits, and what is never done.

## What goes in a commit

**One logical change is one commit, made as soon as it works.** It has its code,
tests and documents, whatever the number of files, and the product builds with
it.

Joining small commits later is easy; taking a large one apart is not. So commit
each step when it is done, and never let a pile build up. If there is a pile
anyway, commit it as one, with a message that says what it holds. Do not sort it
into hunks.

Debugging output stays out: captures, traces, logs, binary bundles. A benchmark
result goes in only if someone will compare with it later and can reproduce it.

## The message

```text
fix(cooker): keep the wrap mode of imported textures

What was wrong or missing, what the code does now, and why this way.
What was verified.

Fixes #123
```

Write it for someone who knows the code but not the plan: no plan, milestone,
slice or review names, no list of files, no story of the work. Tell the
maintainer, not the message, which checks were not run.

## Committing

Activate the Python environment, which the hooks need:
`.venv/Scripts/Activate.ps1`. Never bypass a hook. Then:

1. Stage the files of the commit, always whole files.
2. Run `pre-commit run --files <paths>` until it passes, and stage what it
   changed.
3. If other files have uncommitted changes, put them aside. Otherwise the hooks
   do it themselves, and can lose them when a program holds one of the files.
   Make sure that no build is running, then:

   ```powershell
   git stash push --keep-index -m "aside"
   ```

   **If it reports an error, do not commit.** Bring everything back, find what
   holds the file, and start again from step 1:

   ```powershell
   git restore --source='stash@{0}' --worktree -- .
   git reset
   ```

4. Commit.
5. Run `git stash pop` at once, even when the commit failed. If it reports a
   conflict, the stash is kept: never drop or clear it before every change is
   back.

## A feature on a branch

For work that takes more than one commit. This is decided before it starts: in
the [plan](plans.md), or with the maintainer when there is no plan.

1. Create the branch in the same checkout, never in a worktree.
2. Commit each step when it works, after its own tests. When a step corrects an
   earlier commit of the branch, use `git commit --fixup <commit>`.
3. When the feature is finished, fold the corrections into their commits:

   ```powershell
   git branch <name>-backup
   git rebase --autosquash $(git merge-base <original branch> HEAD)
   git diff <name>-backup HEAD   # must show nothing
   ```

   It needs a clean tree: put uncommitted changes aside as above, and bring them
   back after it. If it stops on a conflict, run `git rebase --abort` and leave
   the corrections as they are. Never do this to commits that were pushed.

4. Merge the original branch into it, then run
   [the full verification](../AGENTS.md#verifying), once. What it makes you fix,
   `oxytidy` included, is one commit of its own.
5. Show the commits to the maintainer, and ask whether to merge with `--no-ff`.
   Delete the backup after the merge.
