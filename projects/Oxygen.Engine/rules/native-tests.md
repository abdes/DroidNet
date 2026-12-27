# Native tests

## Before you write

- List the tests and fixtures your change affects before you change the code.
- Write the smallest test that shows the behavior: one type in memory by
  default, the real GPU, a real cook or another process only when nothing
  smaller can reach it.
- When many tests break, stop: the fault is in a builder or a fixture they
  share, or in the design. Correct it there, never test by test.

## Writing

- Include `<Oxygen/Testing/GTest.h>`, never the headers of GoogleTest. It has
  the wrappers that `clang-tidy` accepts, such as `NOLINT_TEST_F`.
- **Before every access to an optional or a `Result`, write
  `ASSERT_HAS_VALUE(x)`.** Never `ASSERT_TRUE(x.has_value())`, never `.value()`.
- Call an assertion helper through `GCHECK_F`, or `TRACE_GCHECK_F` with a short
  tag when the place of the failure would not be clear.
- Assert codes and values from the contract, never the text of a message.
- Build cooked content with the shared builders of `Cooker/testing`. Extend
  them; do not write bytes by hand in a test.
- A test of a class in `Internal/` may use it. A test of a public contract uses
  only the public API.
- Control the clock, and wait for the event, never for a delay. Give every wait
  a limit, so that a failure cannot hang the run.
- Never break product code to prove that a test works.

## Building and running

The maintainer [builds](building.md#who-runs-what). Ask for the target that owns
the tests, not the whole engine. Then run them yourself:

```powershell
ctest --preset oxygen-ninja-debug -R '^Oxygen\.Base\.Config\.Tests$' --timeout 120
./tools/cli/oxyrun.ps1 Oxygen.Base.Config.Tests -Preset oxygen-ninja-debug -NoBuild -- --gtest_filter=Suite.Case
```

- The first runs a whole executable, the second a single case.
- **GPU tests and expensive suites run on Release only,** with
  `oxygen-ninja-release`, one process at a time. When a test removed the
  graphics device, never run it again: study the code, and leave the next run to
  the maintainer.
- A capture that nobody analyzed proves nothing about the image.
- Performance is measured on Release, with fixed inputs.
