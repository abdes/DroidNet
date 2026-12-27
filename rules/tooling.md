# Python, tools and hooks

One `.venv` and one `uv.lock` at the repository root serve every tool and every
engine build tree. Never create another environment.
[Python tooling](../tooling/PYTHON.md) explains how it is set up.

## Running a command

From the repository root, unless a project's rules say otherwise. This form
works in any shell, and installs nothing:

```powershell
uv run --locked --no-sync --no-active pre-commit run --files AGENTS.md
```

The short form, `pre-commit run --files AGENTS.md`, works only in a shell where
`.venv/Scripts/Activate.ps1` was run. The same is true of `python`, `ruff`,
`pyright`, `traverse` and `get-artifacts`.

Run `./init.ps1` only when the environment is missing or broken: it installs
packages, .NET tools and hooks. Add `-NoRestore` to skip NuGet. Run it too after
a [skill](../tooling/doc/init.md#skills) changed, to copy it to the machine.

## Python code

- Type everything: parameters, results and data. Do not return a different type
  depending on a flag.
- The files you change are clean under both of these. Correct the code, never
  the settings of the checker:

  ```powershell
  uv run --locked --no-sync --no-active pyright tooling/format_xaml.py
  uv run --locked --no-sync --no-active ruff check --select F,E,W,I,B,UP,SIM,RUF,PIE,PTH,C4,RET tooling/format_xaml.py
  ```

- Start a new file with `# pyright: strict`.
- Write text files with `encoding="utf-8"` and `newline="\n"`: on Windows,
  Python writes CRLF by default.

## Tests of the tooling

Run the test file of what you changed:

```powershell
uv run --locked --no-sync --no-active python -m unittest discover -s tooling/tests -p test_editor_module_boundaries.py
```

Without `-p`, it runs them all. Do that once, when the work is finished.

## Dependencies

Ask the maintainer before you add one or update one. Then change the
`pyproject.toml` that owns it, run `uv lock`, and `uv sync --locked`. To update
a single package, use `uv lock --upgrade-package <name>`.

## Hooks

- Run them on the files you changed, never on the whole repository.
- They check C++, Python, XAML and text files. They do not analyze C#.
- When you add or change one, fix every version it uses, its language included.
  Then try it as a new machine would, with an empty cache:

  ```powershell
  $env:PRE_COMMIT_HOME = "$env:TEMP\empty-hook-cache"
  ```

- A check that is useful but slow or noisy goes in the `manual` stage: it then
  runs on demand, never on a commit.
