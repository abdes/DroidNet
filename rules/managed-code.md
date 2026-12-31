# Building and testing managed code

For every C#, WinUI and C++/CLI project. The engine builds in
[its own way](../projects/Oxygen.Engine/rules/building.md).

## What not to do

- **Do not start these unless the maintainer asks:** an engine build, or
  anything that configures, cleans or repairs its build trees; `oxytidy` or
  clang-tidy; a build with C# analyzers; a whole test suite; a benchmark or a
  stress test.
- **Do not use `dotnet build`,** even where an old README says so. Use `dn`,
  below.
- **Do not write or edit a solution by hand.** They are generated.
- **Do not edit while a build runs,** or start a build while another uses the
  same configuration.
- **Do not stop build processes by name:** one of them may be the maintainer's.
  Stop only what you started, by its id.

## Build and test

[dn](../tooling/dn/README.md) does both. Read its README before the first
command.

- A run that did not start, or found no test, is a failure.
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
