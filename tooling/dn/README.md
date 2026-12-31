# dn

`dn` builds, tests and starts the .NET projects of this repository, Interop
included. It never touches the engine. The maintainer uses its prompt; an agent
uses one line, which can do less.

## For an agent

**Build or test only when the maintainer has said that you may.** Then, from the
repository root, in any shell, put this before each command:

```powershell
uv run --locked --no-sync --no-active dn build affected
```

| Command                                         | What it does                                           |
| ----------------------------------------------- | ------------------------------------------------------ |
| `dn build affected`                             | Builds the projects that contain uncommitted edits     |
| `dn test affected --build --only TopologyTests` | Builds their tests, runs those with this in their name |
| `dn build docking editor.shell`                 | Builds these, and what they use                        |
| `dn test docking --build`                       | Builds and runs the tests in Docking's folder          |
| `dn test failed --build`                        | Only the tests that failed last time                   |
| `dn show errors`                                | The errors and warnings of the last build, again       |
| `dn show builds docking`                        | When it was last built                                 |

- **Finish every edit, then build once.** Start with `affected`. Go wider only
  when it passes, and only when the maintainer asks.
- **Never build again to read the errors:** `dn show errors` has them.
- **Without `--build`, tests run the old build.** A test program that passed and
  was not built since does not run again, and `dn` says so.
- **When it refuses, do not go around it** with MSBuild, `dotnet` or a test
  program. `all`, `--clean`, UI tests, benchmarks, another configuration and
  starting a program are for the prompt: give the maintainer the line to type.

A name is the project's file name without `Oxygen.` or `.App`, in any case. Its
end is enough when only one project has it: `shell` is `editor.shell`.

The exit code is 0 when all is well, 1 when a build or a test failed, and 2 when
nothing was started; the message says why.

## For a person

Start `.venv\Scripts\dn.exe` in a terminal and type. A few letters find any
name, `help build` lists the options, and `!git status` runs a command of your
shell.

```text
> build affected
> test affected --build
> run editor --build
```

`use debug`, `use insiders`, `use normal` or `use zed` changes a choice for
good, in `%LOCALAPPDATA%\DroidNet\dn`.

## How it works

One MSBuild run builds the named projects through a filter over
`projects/Projects.sln`, so a small build and a full one share their output.
MSBuild and the test programs write straight to the terminal. `artifacts/dn`
remembers the last build and test results.

The code is in `src/dn`, one module for each subject. Its unit tests are
`tooling/tests/test_dn_*.py`; run them after a change:

```powershell
uv run --locked --no-sync --no-active python -m unittest discover -s tooling/tests -p "test_dn_*.py"
```

[The prompt](docs/prompt.md) shows every command, what it prints, and why it is
so.
