# Compile databases for clangd

- **Purpose:** What an editor's clangd reads, who prepares it, and how it
  follows the builds.
- **Reviewed:** 2026-12-29

`oxytools.clangd_databases` gives clangd, and so every editor that uses it, the
compiler commands of one configuration. CMake exports the commands of all
configurations of a Ninja Multi-Config tree in one file, from which clangd would
pick any.

Nobody has to run it: `build-tree.ps1` does after each Ninja configuration,
every Ninja build does, and VS Code does after CMake Tools configured. After a
direct `cmake --preset ...`, build, or run it from `projects/Oxygen.Engine`:

```powershell
../../.venv/Scripts/python.exe -m oxytools.clangd_databases --build-dir out/build-ninja
```

## What clangd reads

| Folder                                    | Database                      | For                                            |
| ----------------------------------------- | ----------------------------- | ---------------------------------------------- |
| `out/<build tree>/clangd/<configuration>` | One configuration of one tree | An editor that knows the selection, as VS Code |
| `out/clangd`                              | That of the most recent build | An editor that cannot ask CMake for it, as Zed |

`out/clangd` follows the builds: each one publishes the database of its own tree
and configuration there, before it compiles. So the editor shows what was built
last, also when only one target was built or the build failed. clangd notices it
at the next edit of an open file, without a restart. Before the first build, the
folder holds the first configuration that was prepared.

Each Git worktree has its own `out`, and so its own selection. The database in
`out/clangd` is a copy, not a link, because `git worktree remove` cannot delete
a junction.

## How it works

- It splits CMake's database by the configuration in the path of each object
  file, in both the `FULL` and the `SHORT` layout of
  `CMAKE_INTERMEDIATE_DIR_STRATEGY`. Oxygen presets select `SHORT` to keep those
  paths short. A layout it does not know is an error, never a guess. Ordinary
  Ninja uses `CMAKE_BUILD_TYPE`.
- It keeps the compiler commands as they are. The adjustments that clangd needs
  are in the shared [`.clangd`](../../../.clangd), which nothing rewrites.
- It leaves a file whose content did not change, and replaces the others at
  once, so clangd never reads half a database.
- The build runs it from the sources of this checkout, installed or not, so it
  uses only the standard library.
- A failure to publish in `out/clangd` is a warning: what an editor shows never
  fails a build. A failure to prepare the databases is an error.

Visual Studio trees belong to Visual Studio: they have no such database, and
building one changes nothing here.

## Where to go next

- [VS Code workflow](../../../.vscode/README.md): setting up VS Code with
  clangd.
- [Build system](../../../BUILD_SYSTEM.md#6-keep-module-and-ide-helpers-honest):
  the rules behind this.
