# Oxygen Engine

Oxygen is a C++23 game engine for Windows and Direct3D 12. It cooks authored
content into its own runtime formats, runs scenes with physics, scripting and
input, and renders them with **Vortex**, a deferred, GPU-driven, bindless
renderer. Applications use it as an installed SDK, as a Conan package, or by
embedding a few of its reusable modules.

Three ideas run through all of it:

- **A frame is a sequence of phases.** Each phase says what may change and what
  may run in parallel. Modules join the phases they need, as coroutines.
- **Objects are compositions of components**, and own what they use explicitly.
- **Shaders reach resources through stable indices**, not through bindings set
  before each draw.

## Get it running

You need Windows x64, Visual Studio 2026 with "Desktop development with C++",
CMake 4.2+, Conan 2.32+, Python 3.14 and uv 0.12.17+.

1. From the repository root, prepare Python, the tools and the hooks:

   ```powershell
   ./init.ps1 -NoRestore
   ```

2. Set up Conan once for this machine, as described in
   [contributor setup](BUILD_SYSTEM.md#contributor-setup).

3. From `projects/Oxygen.Engine`, in an x64 developer shell, fetch the
   dependencies and configure a build tree:

   ```powershell
   ./tools/build-tree.ps1 generate profiles/windows-msvc.ini -Generator Ninja
   ```

4. Build an example and its graphics backend:

   ```powershell
   cmake --build --preset oxygen-ninja-debug --target oxygen-examples-vortexbasic oxygen-graphics-direct3d12
   ```

5. Run it:

   ```powershell
   ./out/build-ninja/bin/Debug/Oxygen.Examples.VortexBasic.exe
   ```

If something fails, start with the
[everyday workflows](BUILD_SYSTEM.md#everyday-workflows).

## Where to go next

| You want to                                  | Read                                                                                                                                |
| -------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------- |
| See what the engine can do                   | [The examples](Examples/README.md)                                                                                                  |
| Know its parts and how they fit together     | [Architecture](src/Oxygen/ARCHITECTURE.md)                                                                                          |
| Understand how something works, and why      | [The designs](design/README.md)                                                                                                     |
| Build, package, or change how it builds      | [Build system](BUILD_SYSTEM.md)                                                                                                     |
| Use the installed SDK in an application      | [SDK guide](cmake/SDK_README.md)                                                                                                    |
| Use it through Conan, or embed a few modules | [Package consumption](cmake/README.md#consume-oxygen-through-conan), [reusable modules](cmake/README.md#selecting-reusable-modules) |
| Add a file, a module or a test               | [Project layout](design/PROJECT_LAYOUT.md)                                                                                          |
| Change the code                              | [The rules](AGENTS.md)                                                                                                              |
| Know what comes next                         | [Roadmap](ROADMAP.md)                                                                                                               |

## License

BSD 3-Clause. See [LICENSE](LICENSE).
