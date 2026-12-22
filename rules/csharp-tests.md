# C# tests

[Managed code](managed-code.md) says how to build and run them.
[The WinUI template](../tooling/samples/AppSdkWinUITestProject/README.md) says
how to create a WinUI test project.

## Before you write

- **List the tests and fixtures your change affects** before you change the
  code. Search by the type or record they build, not by compile errors. They are
  part of the work, not a surprise at its end.
- **Write the smallest test that shows the behavior:**

  | Kind        | What it covers                                                       | When                                                                             |
  | ----------- | -------------------------------------------------------------------- | -------------------------------------------------------------------------------- |
  | Unit        | One type or function, in memory: no engine, process, cook or window  | By default                                                                       |
  | Functional  | One scenario through a module's public surface, with its ports faked | When the behavior needs several types together                                   |
  | Integration | The real engine, a real cook, interop or a window                    | Only when no smaller test can reach the behavior. The plan names it and says why |

- Every new public behavior, diagnostic and code path has a test in the same
  change.
- **When many tests break, stop.** The fault is in one place: a builder or a
  fixture they share, or the design. Correct it there. Never patch the tests one
  by one, and never bend the product to suit a fixture. If it takes longer than
  the change itself, tell the maintainer.

## What a test asserts

- **The contract, not the current output.** Take every expected value from the
  design or the API documentation, and name the rule in the test. A test that
  confirms a wrong output is part of the bug: correct it, and the code that
  produces the output. Never convert a value in the consumer to make a test
  pass.
- **Codes, not messages.** Assert diagnostic codes and identifiers, from
  `DiagnosticCodes` or the module's own `*DiagnosticCodes`, never their text. A
  refusal without a code is a fault to report.
- **Literals from their owner.** Format versions, schema identifiers, mount
  names and extensions are read from the type or schema that owns them.
- A missing optional input, such as a texture of an imported model, warns and
  recovers. Test the warning and the recovery.
- Never break product code to prove that a test works.

## Fixtures and fakes

- **One builder for each kind of content**, such as a scene, a material or a
  cooked folder, with tests of its own. Look for it first, extend it when it
  falls short, and never copy setup code between tests.
- Fixtures belong to the module, in its `tests/TestSupport/`. Never link or copy
  those of another module. A test of another module's logic belongs in that
  module.
- **Fake another module through its public ports, with its test kit:** the
  `<Module>.Testing` project in its `testing/` folder. This lists them all:

  ```powershell
  git ls-files '*.Testing.csproj'
  ```

- Without a kit, use Moq for a few fixed answers, a failure or a call check.
  Mock ports only, never models or the code under test. When the same setup
  returns, or the port keeps state, write a fake in the kit of its owner.
- Files are in memory: Testably's `MockFileSystem`, and `TestProject` for an
  editor project.
- **Internals:** a test of an internal class may use it. A test of a public
  contract uses only the public API, to prepare, act and observe. Only a
  module's own tests see its internals: never make a type `public`, or open it
  to another assembly, so that a test compiles.

## Time

- The code takes a `TimeProvider`, and the test gives it a `FakeTimeProvider`,
  from the package `Microsoft.Extensions.TimeProvider.Testing`. Never use
  today's date.
- Wait for the event or the state, never for a delay: no `Task.Delay` and no
  `Thread.Sleep`. Give every wait a limit, so that a failure cannot hang the
  run.
- Do not ship a test that sometimes fails. Find the cause first.

## Style

- Projects are named `<Module>.Unit.Tests`, `.Integration.Tests` or
  `.Benchmarks.Tests`, with `.UI` before `.Tests` when they need WinUI:
  `<Module>.Unit.UI.Tests`. An existing project keeps its name.
- Tests are named `Method_Scenario_ExpectedBehavior`. They depend on no order.
- Use AwesomeAssertions. Use `[DataRow]` or `[DynamicData]` for variations.
- Write them clean for the analyzers: pass `TestContext.CancellationToken` to
  asynchronous calls, use asynchronous file APIs, name the culture and the
  comparison, and split a long test into private methods.

## Windows, engine and GPU

- Never drive the system mouse or keyboard, or depend on the focus. Go through
  the control's API, its view model, routed events and bindings.
- Integration tests share one engine per process, `SharedNativeEngine`, through
  `NativeSceneFixture`. Restart it only to test startup settings or shutdown.
  Put many shapes in one scene, not one run for each field. No stress loops.
- Small glTF and FBX files are fine. Never import a scene as large as Sponza.
- Run one GPU test process at a time, with only the changed tests. When a test
  removed the graphics device, never run it again: study the code, and leave the
  next run to the maintainer.
