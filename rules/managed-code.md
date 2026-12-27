# Building and testing managed code

For every C#, WinUI and C++/CLI project. The engine builds in
[its own way](../projects/Oxygen.Engine/rules/building.md).

## What not to do

- **Do not start these unless the maintainer asks:** an engine build, or
  anything that configures, cleans or repairs its build trees; `oxytidy` or
  clang-tidy; a build with C# analyzers; a whole test suite; a benchmark or a
  stress test.
- **Do not build or run tests when the maintainer said they do it.** Edit, and
  fix what they report.
- **Do not use `dotnet build`,** even where an old README says so. It fails on
  every project that depends on the C++/CLI bridge. Use the script below.
- **Do not write or edit a solution by hand.** They are generated.
- **Do not build projects one by one.** One build of one solution does it all.
- **Do not edit while a build runs,** or start a build while another uses the
  same configuration.
- **Do not stop build processes by name:** one of them may be the maintainer's.
  Stop only what you started, by its id.

## Build

Finish all your edits first. Then, from the repository root, in PowerShell:

1. Generate the solution of the project you changed, with its tests and what it
   references:

   ```powershell
   ./tooling/GenerateSolution.ps1 -Scope projects/Oxygen.Editor.Scenes -NoLaunch
   ```

   It does not contain the tests of the projects it references. When you changed
   tests in several projects, use `projects/Projects.sln`, which exists already.
   Generate that one again only when a project was added or removed.

2. Build it, once:

   ```powershell
   ./tooling/Build.ps1 -Solution projects/Oxygen.Editor.Scenes/Oxygen.Editor.Scenes.sln
   ```

   The script uses the Visual Studio that the maintainer used last. Do not
   choose another one. Add `-Configuration Release` when you need it. Read the
   lines that contain `error`, not the whole output.

## Test

Run the tests your change touches, by name:

```powershell
uv run --locked --no-sync --no-active traverse Invoke-Tests --start projects/Oxygen.Editor.Scenes/tests --configuration Debug -- --filter FullyQualifiedName~SceneDocumentKindTests
```

- **It does not build.** Check that the test assembly is newer than your last
  edit, or you are testing the old code.
- A run that did not start, or found no test, is a failure.
- **WinUI tests** (`Unit.UI`, `Integration.UI`) open windows and show nothing
  through `traverse`. Run their `.exe` with `--filter` and `--report-trx`, once.
  If they fail or crash, stop, and tell the maintainer what you know and the
  command to run.
- **Native interop tests** use another runner: write
  `"/TestCaseFilter:FullyQualifiedName~X"` after `--` in place of `--filter`.
- When a test fails, whatever the cause, read its body and the code it covers,
  correct the fault, and run that test again.
- Say which tests failed, and which you did not run.

## Facts

- `global.json` selects the .NET SDK and the MSTest version;
  `Directory.packages.props` holds the version of every package.
- All output is under `artifacts/`. This command finds the output of a project:

  ```powershell
  uv run --locked --no-sync --no-active get-artifacts -p Oxygen.Editor.Scenes -c Debug -j
  ```

- An ordinary build does not run the C# analyzers. Never disable them, or remove
  a source generator, to silence a warning.

[Build, analyze and package](../tooling/doc/build.md) explains how the build
works, the analyzer run and packaging.
