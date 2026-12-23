# Code review

For reviewing a subsystem that already works. Its result is a list of findings,
each with a failing scenario.

## Before you hand it over

- Choose code that one reviewer can read whole. Seventeen sets of 5,000 to
  20,000 lines covered the content pipeline.
- It builds, and every test passes.
- Write its **critical points**: the few statements that decide whether the code
  is correct, each one a claim that can fail.

## How it is reviewed

- **It is a review, not a validation.** The reviewer never builds, runs or
  changes anything. Tests are read as code: what does each prove, and what could
  break without one failing?
- Read the documents first, then the public headers, the implementation, and the
  tests.
- A finding names its file and line, a concrete input or sequence that fails,
  its severity and the smallest fix. Without a failing scenario it is a
  question.
- Every critical point holds, fails or is untested. What reading cannot settle
  is untested, with the evidence that would settle it.

## What is always checked

- **Untrusted input.** Every count, offset, size and index from a file is
  bounded before use, multiplication included. No read past a buffer, and no
  allocation sized by an unchecked field.
- **Typed failures.** Every refusal has a stable code, with the data that
  explains it. One place owns the codes, no two name one rule, and no general
  error hides a specific one.
- **One owner for each rule.** A grammar, a layout or an identity rule has one
  implementation. Report copies, fallbacks and converters of old forms.
- **Documents match the code**, in today's vocabulary.
- **Unfinished capability.** List the fields and stubs that nothing uses, and
  whether a manifest, a command line or the public API can reach them.
- **Tests by contract.** They assert codes and outcomes, use the shared
  builders, and write no cooked bytes by hand.
- **Concurrency.** Shared state names its thread or its lock. A coroutine holds
  no reference across a suspension that it does not own. Cancelling leaves
  nothing half published.

## The prompt

Fill in the placeholders. The constraints and the report format never change.

```markdown
# Code review: Oxygen engine <set title>

You are an expert C++23 reviewer of <the set's domain>. You review one subsystem
of the Oxygen game engine. Judge the code on its merits, not on its comments.

## Context

<What the subsystem does, who calls it, and what depends on it.>

Engine root: `projects/Oxygen.Engine`; paths are relative to
`projects/Oxygen.Engine/src/Oxygen/` unless they start with `projects/` or
`design/`.

## Scope

<The files, in reading order: docs, public headers, implementation, tests.>

Review against the engine's `AGENTS.md`, `rules/cpp.md` and
`rules/native-tests.md`, and `src/Oxygen/Core/Constants.h`.

## Objectives

<What the review must establish.>

## Critical points

Report each as Holds, Fails or Untested, with file:line evidence and, for Fails,
a concrete failing input or sequence.

<The critical points, numbered.>

Across the scope, also check: untrusted input, typed failures, one owner per
rule, docs matching code, unfinished capability, tests by contract, concurrency.

## Constraints

- This is a code review, not a validation. The code builds and every test
  passes. Do not build, run or modify anything. Judge the tests by reading them:
  what each proves, and what could break without a test failing.
- Never guess. If reading the code cannot settle a point, mark it Untested and
  say what evidence would settle it.

## Report format

1. Summary: at most 5 lines; the verdict and the three most important findings.
2. Critical points table: number, Holds, Fails or Untested, one-line reason with
   file:line.
3. Findings, most severe first: severity (Defect, Contract gap, Test gap, Debt),
   file:line, the failing scenario, the smallest fix and the test that would
   prove it.
4. Questions: what looks wrong but could not be proven, with the evidence that
   would settle it.
5. Not reviewed: anything in scope skipped, and why.
```
