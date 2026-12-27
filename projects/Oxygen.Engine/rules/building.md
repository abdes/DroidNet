# Building the engine

## Who runs what

- **The maintainer runs every engine build.** Unless asked, do not start one,
  configure, clean or repair a build tree. Give the complete command, for
  example:

  ```powershell
  cmake --build --preset oxygen-ninja-release --target Oxygen.Base.AllTests --parallel 24
  ```

- **The maintainer runs `oxytidy`.** Unless asked, do not run it or clang-tidy.
  When the feature is finished, not after each slice, give the complete command
  with the last build command, unprompted. List every `.cpp` and `.h` file you
  changed or added: a header is not analyzed through the files that include it.
  Keep all of these options:

  ```powershell
  ./tools/cli/oxytidy.ps1 src/Oxygen/Base/Sha256.cpp src/Oxygen/Base/Sha256.h src/Oxygen/Base/test/Sha256_test.cpp --configuration Debug --fix --format --include-tests --build-dir .\out\build-ninja\ --jobs 24
  ```

- Both commands run from `projects/Oxygen.Engine`.
- Fix what the maintainer reports back. Do not build or run `oxytidy` to confirm
  it.

Name a preset that starts with `oxygen-`, never one that starts with `conan-`.
Do not edit `CMakeUserPresets.json` or the Conan toolchains: they are generated.
[Build system](../BUILD_SYSTEM.md) explains the build, its trees and Conan.
