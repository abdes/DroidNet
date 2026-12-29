# Build system

Oxygen's build system has to serve three users: a contributor working in the
engine, an application consuming selected modules, and a developer receiving an
installed SDK. A change that helps one must preserve the contracts of the
others.

This document explains the design rules behind those contracts. Read it before
adding a module, dependency, generator, build option or install rule. For setup
commands, see [everyday workflows](#everyday-workflows). For helper signatures
and detailed behavior, use the [CMake helper reference](cmake/README.md).

## 1. Give each decision one owner

| Concern                                      | Authority                                                                                   | Consequence for changes                                                         |
| -------------------------------------------- | ------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------- |
| C++ dependencies and package options         | [conanfile.py](conanfile.py)                                                                | Declare requirements in the recipe, including their build/host roles.           |
| Compiler, runtime and instrumentation inputs | [Conan profiles](profiles)                                                                  | Direct Conan commands and the developer wrapper must resolve equivalent graphs. |
| Target relationships and usage requirements  | Module `CMakeLists.txt` files                                                               | Native CMake targets remain the build model.                                    |
| Common compiler policy                       | [CompilerPolicy.cmake](cmake/CompilerPolicy.cmake)                                          | Apply policy consistently without exporting private flags.                      |
| Shared preset defaults                       | [CMakePresets.json](CMakePresets.json)                                                      | Do not copy policy into generated presets or editor settings.                   |
| Tree identity and native dependency metadata | Conan generation                                                                            | Reject incompatible reuse before replacing metadata or deploying binaries.      |
| Product version and source provenance        | [VERSION](VERSION), [SourceProvenance.cmake](cmake/SourceProvenance.cmake) and Conan export | Keep runtime, CMake and package metadata consistent.                            |
| Python requirements                          | Local `pyproject.toml` files and the [root workspace lock](../../uv.lock)                   | Declare dependencies near their owner; resolve them together.                   |
| SDK layout and exports                       | [Install.cmake](cmake/Install.cmake) and module install rules                               | An install rule determines what ships.                                          |
| Shell activation and machine setup           | Developer's user profile                                                                    | Repository tools must not install or maintain personal shell automation.        |

Prefer native CMake properties, target relationships, Conan options and profiles
over parallel Oxygen abstractions. A helper should remove repeated mechanics,
validate a contract, or supply diagnostics. It should not become another
language for describing targets.

The root CMake file orchestrates these owners. Moving working code into another
helper merely to shorten that file does not improve the design.

## 2. Keep provisioning, configuration and execution distinct

| Stage                    | Supported entry point                                        | Responsibility                                                                                                      |
| ------------------------ | ------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------- |
| Provision and initialize | `build-tree generate <profile>`                              | Run Conan installation, prepare locked Python tooling, configure selected trees and prepare Ninja clangd databases. |
| Reconfigure              | `build-tree configure <preset>`                              | Configure an existing graph and prepare Ninja clangd databases; no Conan installation or cleanup.                   |
| Build                    | `oxybuild` or `cmake --build`                                | Execute the generated graph, including necessary code generation.                                                   |
| Test                     | CTest or an executable through `oxyrun`                      | Run already-built tests with the selected runtime environment.                                                      |
| Install                  | `cmake --install`, VS `INSTALL`, or the install build target | Assemble the declared SDK payload for the selected configuration.                                                   |

**A build repairs what it can repair safely, and does not ask the developer to
type a command that it knows.** Configuration compares the `.venv` of the
checkout with `uv.lock`, and updates it when they differ, for example after a
branch was switched. It changes only this `.venv`: never the lock, and never an
interpreter that happens to be on PATH. It stops when it cannot repair it, and
says the reason in one message: the lock does not fit the manifests, a download
fails, a program holds a file, or another version of Python is needed.

Nothing else is installed by a build. Conan packages come with
`build-tree generate`, and the environment of an exported source build belongs
to Conan. When these are missing, the message names the action that recovers.

`conan install` itself generates dependency metadata; it does not configure the
engine. The developer wrapper composes those steps. Keep that distinction when
writing commands or troubleshooting a partially initialized tree.

Configuration overrides have limits. Developers can locally disable provisioned
tests, benchmarks, examples, documentation and optional tools. A normal preset
configure restores the recipe's defaults. Changing binary identity or enabling
an output whose dependencies were not provisioned requires a new Conan graph.
Conan cache builds must match their recipe options exactly. UI instrumentation
is an ABI choice: an instrumented graph also requires its development examples.
It cannot be disabled through local output narrowing.

Generation preserves existing output by default. `-Clean` is an explicit reset
of the selected trees and SDK family, not a prerequisite for ordinary iteration.
Validate cleanup paths and ownership before deletion; do not clean another
variant's outputs as a side effect of setup.

Operational details: [build-tree and presets](tools/presets/README.md),
[build/run commands](tools/cli/README.md).

## 3. Make the support boundary explicit

The full engine targets Windows x64, MSVC 19.50+ and C++23, with CMake 4.2+ and
Conan 2.32+. Supported generators are Ninja, Ninja Multi-Config and Visual
Studio 18 2026. Existing platform profiles are not proof that the full engine
supports another compiler or OS. Reject unsupported combinations early and
clearly.

Base, Composition, OxCo, Serio, TextWrap, Clap, Config, Console, Core, Platform
and Input have a separate reusable-module contract for Windows, Linux and macOS.
In a reusable selection, Platform provides only its platform-neutral input
vocabulary (`oxygen::platform-input`); the SDL windowing backend belongs to the
full engine. Platform support and validation evidence are different statements:
do not claim a platform was tested because its configuration was accepted. Linux
is validated with GCC 14 (static) and Clang 18 (shared) for the Input closure;
macOS execution has not been exercised.

Keep language requirements on targets using `target_compile_features`. Oxygen's
Conan C++23 setting does not require forcing every dependency to use that same
standard; dependency recipes retain their own compatible language settings.

Single-config generators select a configuration at configure time; default only
an absent or empty `CMAKE_BUILD_TYPE`. Multi-config generators select it at
build time. Never use a false-like explicit value as evidence that the user
supplied no value. Use native configuration handling rather than
generator-specific path guesses. Oxygen selects
`CMAKE_INTERMEDIATE_DIR_STRATEGY=SHORT` for shorter intermediate paths without
renaming public targets or final artifacts.

See the [build contract](cmake/README.md#full-engine-build-contract).

## 4. Treat consumption as an API

Oxygen has one Conan recipe, `oxygen`, with named components. The default builds
the full engine. An application requesting `OxCo,Clap` gets those modules and
their transitive closure, not all engine modules and development targets.
Full-engine Conan packages use shared libraries because the showcase loads its
graphics backend dynamically. The reusable modules also support static packages;
a fully static showcase is not part of that package contract.

Consumers use the same native CMake names through Conan or an installed SDK:

```cmake
find_package(Oxygen CONFIG REQUIRED COMPONENTS OxCo Clap)
target_link_libraries(my_game PRIVATE oxygen::oxco oxygen::clap)
```

Dependency consumers do not build Oxygen tests, benchmarks or optional examples
by default, including when Conan builds their dependency from source. A
contributor checks out the repository and uses its development workflow instead.

Source embedding is deliberately bounded to the reusable modules. Require an
explicit module selection and use the parent's dependency graph. Respect its
configuration, install prefix and explicit output settings; keep default outputs
inside Oxygen's binary subtree. Embedded tests, examples, documentation,
optional tools, benchmarks and installation default off. Oxygen must not rewrite
the parent's editor files or impose compiler-cache configuration on it.

`OXYGEN_PROJECT_SOURCE_DIR` identifies the engine project root even when
embedded; `OXYGEN_SOURCE_DIR` identifies its `src` directory. Do not substitute
the parent's `CMAKE_SOURCE_DIR` for an Oxygen-owned path in reusable code.

See [Conan consumption](cmake/README.md#consume-oxygen-through-conan) and
[source embedding](cmake/README.md#selecting-reusable-modules).

## 5. Separate private build policy from public requirements

Warnings are required across Oxygen-owned libraries, tools, tests and examples:
`/W4` for MSVC and `-Wall -Wextra` for GCC/Clang. They are private build policy.
External applications do not inherit Oxygen's warning switches simply by linking
a module. A ready module can enable `COMPILE_WARNING_AS_ERROR` on its own
targets; there is no engine-wide warnings-as-errors mandate.

Use `PUBLIC` and `INTERFACE` for requirements consumers actually need: public
headers, compile features, necessary definitions and dependency relationships.
Express them through targets, not global flag strings or incidental include
paths. Static libraries may need to transmit link requirements even when their
compile options stay private. Use native runtime, PIC and debug-information
properties; do not overwrite whole compiler/linker cache entries to add one
option.

Oxygen preserves its no-native-RTTI boundary. Application translation units that
derive from Oxygen polymorphic classes must use compatible RTTI-disabled
settings. Unrelated application code may use native RTTI. This is an integration
constraint, not a reason to disable RTTI globally in every consumer.

Symbol visibility follows the same split. Windows exports explicitly through
each module's `OXGN_*_API` macros, and that build enforces the module export
boundary. On ELF and Mach-O, Oxygen keeps default visibility for types and
functions and hides inline functions (`-fvisibility-inlines-hidden`). A
polymorphic class emits its vtable and type information in the library that
defines its key function; hidden class visibility would make consumers that
construct it or use RTTI on it fail to link, and a separate per-class annotation
would be invisible to the Windows build that most development uses. Hidden
inline functions keep the per-module semantics of inline functions that Windows
already has.

ASan is a complete configuration contract: a matching dependency profile,
package identity, compile instrumentation, link options and runtime launch
environment. An Oxygen option alone cannot make ordinary dependencies sanitized.
Keep ASan in its separate Debug trees. Coverage instrumentation is intentionally
absent.

See [compiler policy](cmake/README.md#compiler-policy-and-instrumentation).

## 6. Keep module and IDE helpers honest

Module declarations establish names and metadata; module files still declare
ordinary CMake libraries, executables, sources and header file sets. Canonical
target names are unique lowercase dashed names, such as
`oxygen-graphics-direct3d12-shaderbake`. Link aliases use `oxygen::...`.

A dotted build shortcut may be declared explicitly in the owning module, as with
`Oxygen.Graphics.Direct3D12.ShaderBake`. A CMake `ALIAS` alone is not a
build-tool entry point. Do not introduce a global alias system to avoid one
local declaration.

Source inventory warnings reveal files omitted from a target; they do not add
files automatically. Keep explicit source ownership and meaningful exclusions.
For header-only libraries, expose public headers through file sets and list them
on the native interface target so IDEs can display them. Visual Studio project
generation and header visibility need verification in the generated project, not
an assumption based on a target existing in CMake.

VS Code editing uses Ninja trees; Visual Studio trees belong to Visual Studio.
clangd must follow the selected build configuration. Ninja Multi-Config's
combined compilation database is split into per-configuration databases without
rewriting compiler commands. `build-tree` prepares these after configuration; VS
Code uses its CMake Tools post-configure task. Restart clangd after changing the
selected tree/configuration. An editor that cannot ask CMake Tools for the
selection follows the most recent Ninja build instead: each build publishes the
database of its tree and configuration in `out/clangd`, before it compiles and
also when only one target is built. A failure there is a warning, never a failed
build. Keep the source `.clangd` stable and use the native editor integration
rather than another extension or a copied source-root database.

See
[module and IDE helpers](cmake/README.md#module-declarations-diagnostics-and-ide-headers).
[Compile databases for clangd](tools/oxytools/docs/clangd-databases.md)
describes the databases, and the [VS Code workflow](.vscode/README.md) that
editor.

## 7. Model identity before reusing a tree or package

The recipe checks tree identity before changing generated metadata or
deployment. Compiler/architecture, runtime linkage, static/shared mode and
instrumentation must agree. Debug, Release and RelWithDebInfo can share a
compatible multi-config tree. Module selection and other configure-time options
must also agree across its configurations; CMake does not have a different
target graph for each one.

Developer `build-tree generate` enables UI instrumentation by default;
`-UiTests:$false` selects an uninstrumented graph. Conan dependency consumers
default to it being disabled. Keep ImGui's binary variant, Oxygen's compiled
headers and exported target definitions consistent across all configurations.

Profiles own dependency identity, including ASan's package-ID configuration. The
wrapper reads Conan's resolved profile, so inherited profiles behave like direct
installs. It must not recreate profile semantics with text matching or inject a
second identity scheme.

The recipe explicitly uses `CMakeConfigDeps`. It does not globally replace
generators inside dependency recipes. This API is experimental in the minimum
supported Conan version, so qualify upgrades against preset and consumer tests.
Native CMake exports preserve usage requirements; Conan component metadata is
derived from configured targets rather than another handwritten engine graph.

Conan build requirements run on the build machine; host requirements are linked
or loaded by the target program. DXC has both roles, owned directly by Oxygen.
It uses the prebuilt distribution even for Debug engine builds. Do not rely on
an unrelated dependency to supply the shader compiler or its runtime DLLs.

A version string alone does not identify a reproducible Conan build. For an
investigation or upgrade qualification, record recipe revisions, resolved graph,
package IDs, binary revisions and effective profiles/tool versions as
appropriate. This is evidence to capture, not a claim that all dependency inputs
are globally locked or that GitHub CI enforces reproducibility.

## 8. Preserve one Python environment per checkout

The root uv workspace and lock combine requirements declared near their owning
tools. All local C++ trees share the checkout's `.venv`; Ninja/VS and
Debug/Release do not need different Python dependencies. `.python-version`
selects the developer interpreter series independently of each package's
compatibility declaration.

Provision the complete developer selection during setup. Do not repeatedly prune
that shared environment to different subsets for different C++ configurations.
Launchers and editor tasks select the owning checkout's interpreter instead of
trusting a foreign active environment. Gersemi is declared by Oxygen.Engine and
is available both as a command and a Python module in this environment.

Independent Conan source builds cannot use editable installations from a
developer checkout. Source export projects hashed build-tool requirements from
the same lock, including build backends. Those source builds provision private
environments from exported inputs. This isolation follows source ownership, not
local build configuration. Module-only cache builds do not need the full-engine
generators.

Automatic directory-based activation belongs in personal shell profiles.
Changing directories must not become a hidden installation step.

See the [repository Python workflow](../../tooling/PYTHON.md).

## 9. Make generation dependencies complete and no-op work cheap

Every generated artifact needs an owner, declared inputs, output location and
consumer ordering. An include directory does not establish a build dependency.
Track changes to generator code, added/removed source files, schemas and
relevant tooling metadata as well as the primary input. Write only when content
changes; a timestamp refresh should not force downstream C++ compilation.

Different generators have different contracts:

| Generator             | Established contract                                                                                                                                                                                                                                                                                                                            |
| --------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Embedded JSON schemas | Headers are available after configure for editors, updated during builds, and recoverable if deleted. All compiling consumers depend on generation.                                                                                                                                                                                             |
| Bindless ABI          | Generation is input-driven; checked-in source outputs remain configuration-independent. Build-tree stamps protect them from native clean operations. The normal generation target includes the mandatory C++ compile check.                                                                                                                     |
| ShaderBake            | Run its update check when the shader target is built. ShaderBake owns include tracking and incremental compilation; CMake must not prevent it from seeing changed includes.                                                                                                                                                                     |
| Script API names      | Generated files are checked in beside their headers. A manifest has the hash of every file they were made from, and comparing it takes only Python. LLVM is needed when one of these files has changed, and the build stops and names it when LLVM is not there. See [ScriptApiCodeGen](src/Oxygen/Scripting/Tools/ScriptApiCodeGen/README.md). |

Do not move checked-in generated files into a build tree without assessing
editor, consumer and source-export implications. Conversely, do not publish
configuration-dependent output into a shared source file.

ShaderBake's intermediate state is per configuration. Shared final archive
publication is serialized across competing trees. Validate no-change behavior,
input changes, direct consumer builds and supported generator differences. A
successful Ninja build is not evidence that Visual Studio tracks deleted outputs
or changed source inventories correctly.

Examples are executable specifications: validate every advertised input against
the current schema and semantic rules. Missing inputs or an unrecognized layout
must not become a successful skipped validation. See the
[Bindless examples](src/Oxygen/Core/Tools/BindlessCodeGen/examples/README.md).

## 10. Ship a usable SDK

Conan dependency deployment prepares the developer tree; CMake install rules
assemble the SDK. They must agree on the destination and selected configuration:

| Family          | SDK destination              |
| --------------- | ---------------------------- |
| Ordinary        | `out/install/<Config>`       |
| ASan            | `out/install/Asan`           |
| Tracy           | `out/install-tracy/<Config>` |
| Tracy with ASan | `out/install-tracy/Asan`     |

Ninja and VS intentionally share the destination for the same
family/configuration. Install the standard tree, then copy or archive the
complete SDK to relocate it. The wrapper has no custom deployment-prefix
workflow; this does not disable native CMake or Conan command-line capabilities.

Ship what install rules declare. The full SDK includes engine libraries, all
four core cooker tools (ImportTool, Inspector, PakTool and PakDump), ShaderBake,
schemas, and RenderScene with DemoShell and the examples tagged `showcase`: the
examples project reduced to them (`share/oxygen/Showcase`) and RenderScene's
cooked content, pak and tools (`share/oxygen/RenderScene`). Tests, benchmarks
and other examples are development outputs, not SDK payload. Disabling optional
tools does not remove mandatory SDK tools.

Consumers need Oxygen's public dependency headers, declared libraries, runtime
files and usable CMake metadata at the same SDK level. Include required resource
directories and redistribution licenses. Do not copy entire upstream packages or
rely on producer checkout/cache paths. Detect conflicting flattened destinations
before one package overwrites another. Never stage build-context executables as
host runtime dependencies just because native profiles happen to match.

The installed showcase and content cooking/packing commands must run from the
received tree without the recipient reconstructing the producer's PATH. Validate
relocation with a real external application and an actual showcase launch. The
showcase currently keeps settings and content outputs near itself, so it
requires a writable location; read-only SDK execution is not yet promised.

See the [SDK guide](cmake/SDK_README.md) and
[examples project](Examples/Showcase/README.md) and
[RenderScene tools](Examples/RenderScene/README.md#cook-package-and-play-the-examples).

## 11. Report provenance without inventing release policy

Oxygen.Engine is one versioned component, not independently versioned native
modules. `VERSION` supplies the product version for CMake, Conan and runtime
APIs. Each numeric part must fit the existing `uint8_t` API: 0 through 255.

The component revision is distinct from repository HEAD. Unrelated sibling
commits should not churn Oxygen binaries. Local modifications are reported as
dirty; missing or unverifiable provenance is `unknown`. A dirty baseline commit
does not reconstruct the edited snapshot. Conan export therefore captures source
metadata with the source snapshot, and cache builds consume that metadata
without borrowing the surrounding application's Git history.

Version generation is build-tree-local and content-stable. Verify the value in
the final executable as well as the generated header. MSVC static Core
propagates `/INCREMENTAL:NO` because qualification reproduced stale version data
in final executables despite a rebuilt object/archive. Keep that fix scoped to
its owner.

**Current boundary:** Git component provenance covers the engine directory. The
shared root Python manifests, lock and interpreter request now also affect
tooling, but are not included in that Git path scope. Their locked/exported
requirement data and Conan revisions provide separate evidence. Align both CMake
and Conan provenance scopes if extending the component revision to cover those
shared inputs; do not describe the current commit field as a complete
build-input identity.

CMake `Release` means an optimized configuration. It does not mean an official
publication, a clean-source gate or an established release process.

See
[version and provenance](cmake/README.md#product-version-and-source-provenance).

## 12. Keep optional tools optional, and prove their effect

Compiler caching is acceleration, not a build prerequisite. Respect explicit
caller launchers; otherwise select installed ccache when the generator supports
native launchers. Warn and compile normally when unavailable or unsupported.
CMake's native launcher mechanism does not integrate with Visual Studio; that
does not mean ccache cannot support MSVC through other integrations.

For MSVC with ccache, compatible debug information matters. Oxygen defaults to
`/Z7` only in the applicable target/launcher context, preserving explicit
choices. Prove cache effectiveness through actual recompilation and hits/misses.
A no-op build that never invoked the compiler is not a cache-hit measurement.
Cache resets are explicit qualification actions, never automatic configure
behavior.

Doxygen and Graphviz remain installed tools. Documentation requires both
relevant options and an explicit documentation build target; it is not part of
the default build. Keep warnings visible, preserve unchanged configuration-file
timestamps, and report current modules' warnings without accumulating stale
reports. The documentation theme intentionally follows upstream `main`; a fresh
theme download is an explicit exception to reproducible documentation inputs.

## 13. Validate the contract that changed

Oxygen test creation requires both `BUILD_TESTING` and `OXYGEN_BUILD_TESTS`.
Disabling Oxygen tests must preserve a parent's tests and remove stale Oxygen
registrations. Directory-level CTest inventory generation therefore remains
active even when Oxygen has no tests.

Register each GoogleTest executable once in CTest. Select individual cases with
GoogleTest arguments rather than duplicate per-case discovery. Build first;
CTest does not provision tools or build test binaries. Runtime launchers provide
the configuration's DLL/sanitizer paths without changing the developer's shell.
Benchmarks stay outside correctness CTest runs. Real-GPU test executables share
the `oxygen_gpu` lock within one CTest invocation; it does not coordinate other
CTest processes or unrelated applications.

Choose the smallest meaningful proof for a change:

| Change                  | Evidence to collect                                                                   |
| ----------------------- | ------------------------------------------------------------------------------------- |
| Configure/preset policy | Fresh and repeated configure, explicit overrides, rejected incompatible inputs.       |
| Compiler or ABI policy  | Actual compile/link commands and a bounded consumer executable.                       |
| Generation              | Changed input, no-op repeat, supported deletion recovery, and real consumer ordering. |
| Package/export metadata | Consume exported sources or an installed tree without producer-specific paths.        |
| SDK/runtime layout      | Relocated application/tool execution and showcase behavior where relevant.            |
| IDE representation      | Generated project/database inspection and visual confirmation when needed.            |

Distinguish configured, compiled, test-passed and visually verified. Do not
broaden a focused check into a full engine rebuild or full CTest run without a
reason. GitHub CI is intentionally disabled during the current development
stage; local validation remains part of making a change. Do not add automation
merely to claim coverage that has no useful, maintained execution environment.

Before merging a build-system change, check that it preserves the relevant
consumer workflow, declares its inputs and outputs, uses the correct dependency
context, and has evidence at the level it claims. A new public option,
dependency, output location or supported workflow is a design decision, not
incidental cleanup.

## Everyday workflows

The commands and machine setup for working in the engine.

### Build requirements

The full engine requires CMake 4.2+, Conan 2.32+, and Windows x64 with MSVC
19.50+ (Visual Studio 2026) and C++23. See the
[build contract](cmake/README.md#full-engine-build-contract) for supported
generators, configuration behavior, and focused validation commands.

Reusable module selection and embedding are described in the
[CMake helper notes](cmake/README.md#selecting-reusable-modules). For
configuration-aware clangd setup, see the [VS Code workflow](.vscode/README.md).

### Choose a workflow

| Goal                          | Entry point                                                                                                                                                                            |
| ----------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Develop Oxygen                | `tools/build-tree.ps1 generate <profile>`, then `configure <preset>` as needed; build with `oxybuild` or `cmake --build`.                                                              |
| Use an installed SDK          | Install the chosen configuration, then use `find_package(Oxygen CONFIG REQUIRED COMPONENTS ...)`. See the [SDK guide](cmake/SDK_README.md).                                            |
| Consume through Conan         | Require `oxygen/0.1.0`; select reusable modules when needed. See [package consumption](cmake/README.md#consume-oxygen-through-conan).                                                  |
| Embed reusable source modules | Explicitly select from Base, Composition, OxCo, Serio, TextWrap and Clap; supply their dependencies in the parent. See [source embedding](cmake/README.md#selecting-reusable-modules). |

Full-engine packages use shared libraries; the six reusable modules also support
static libraries on Windows, Linux and macOS. Full-engine source embedding is
not part of the supported module contract.

GitHub CI is intentionally disabled during this development stage. Build, test,
formatting and SDK checks remain local, explicit workflows.

Developer generation enables ImGui UI instrumentation by default, including
Release. Use `build-tree generate <profile> -UiTests:$false` for an
uninstrumented graph. The mode must agree across configurations; changing it is
dependency provisioning, not a configure-only override.

### Install latest VC Redistributable Package

**Optimized version crashes on Mutex machinery in the STL.**

<https://developercommunity.visualstudio.com/t/Visual-Studio-17100-Update-leads-to-Pr/10669759?sort=newest>
I’m resolving it as By Design, as explained in our release notes:

Fixed mutex’s constructor to be constexpr. Note: Programs that aren’t following
the documented restrictions on binary compatibility may encounter null
dereferences in mutex machinery. You must follow this rule: When you mix
binaries built by different supported versions of the toolset, the
Redistributable version must be at least as new as the latest toolset used by
any app component.

You can define \_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR as an escape hatch. That
is, if you’re seeing crashes due to null dereferences in mutex locking
machinery, you’re deploying a program built with new STL headers, but without a
sufficiently new msvcp140.dll, which is unsupported. You need to be
(re)distributing a new STL DLL too. (If a VS 2022 17.10 VCRedist has been
independently installed on the machine - then everything will happen to work.)

Solve the problem based on Karel Van de Rostyne’s comment:

**The solution for this problem is:** Download the latest Microsoft Visual C++
Redistributables and install them on the machine that gives the problem.

On this Microsoft site you find the downloads.
<https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-170>

### Shader Compilation Setup

Oxygen declares `dxc/1.9.2607` directly in Conan for both its host API/runtime
and its build-machine compiler executable. Run the normal Conan dependency
installation or `tools/build-tree.ps1 generate <profile>`; there is no separate
DXC download. CMake resolves only the directories supplied by that Conan graph.

ShaderBake links `dxc::dxcompiler`. Its build target stages `dxcompiler.dll` and
`dxil.dll` beside the executable; the native SDK installs both DLLs and their
license notices through dependency deployment. Shader-probe commands use the
build-context `dxc` executable. The shared runtime launcher supplies other build
and sanitizer runtime paths for the selected configuration without changing the
user's shell environment.

If DXC is missing, regenerate dependencies for the selected tree/configuration,
then reconfigure and build ShaderBake. Do not copy a compiler from another build
or add a machine-wide DXC PATH entry. For an installed SDK, retain its complete
`bin` directory. See the
[ShaderBake guide](src/Oxygen/Graphics/Direct3D12/Tools/ShaderBake/README.md)
for cache and compilation commands.

### Python tools

Install Python 3.14 and uv 0.12.17+. From the DroidNet repository root, run
`uv sync --locked` to prepare this checkout's `.venv`. The normal
`tools/build-tree.ps1 generate <profile>` workflow also provisions it through
Conan. All C++ configurations and generators share this environment.

Configure, builds and developer tools consume the provisioned environment
without installing packages. See
[repository Python tooling](../../tooling/PYTHON.md) for dependency ownership,
updates and Conan source exports. Automatic activation is a personal
shell-profile preference; Oxygen does not configure your shell.

### Pre-commit

From the DroidNet repository root, run `./init.cmd` to install the repository
hooks. See [pre-commit tooling](../../tooling/doc/pre-commit.md) for their
scope.

### Visual Studio

Windows builds must use 64-bit build hosts and x64-hosted MSVC tools only.
Initialize `vcvars64.bat` or `-arch=x64 -host_arch=x64`, and verify that
`cl.exe` resolves under `Hostx64\x64`. Never use `Hostx86` or 32-bit MSBuild;
MSBuild must come from `MSBuild\Current\Bin\amd64`. Keep the same VS
installation for shared build trees. See the
[repository Windows tool policy](../../tooling/doc/build.md#windows-tool-policy).
The engine wrappers reject cached `Hostx86` compilers instead of silently
reusing them from an x64 shell.

Make sure the "Desktop development with C++" workload is checked. After
installation, check for vcvarsall.bat in:

```pwsh
C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\
```

### Conan

#### Contributor setup

Install Conan 2.32+ separately from the repository Python environment. Configure
access to Oxygen's recipes using your checkout of
[the recipe fork](https://github.com/abdes/conan-center-index). A local recipe
index can be registered with
`conan remote add mycenter <recipe-checkout-path> --type=local-recipes-index`;
use `conan remote list` to inspect existing remotes. This is machine setup, not
something a normal engine build repeats.

The supplied contributor profiles use the `sanitizer` setting declared in
[conan-settings_user.yml](conan-settings_user.yml). Put that declaration in
`settings_user.yml` under the directory reported by `conan config home`,
preserving any custom settings you already maintain. Ordinary Conan package
consumers do not need Oxygen's contributor settings file.

#### ASan and dependency identity

Use [windows-msvc-asan.ini](profiles/windows-msvc-asan.ini) for ASan and
[windows-msvc.ini](profiles/windows-msvc.ini) for ordinary builds. The profiles
already set Oxygen's option, instrumentation flags and dependency identity:

- ASan selects Debug, `oxygen/*:with_asan=True`, and `-fsanitize=address` for
  C/C++.
- `user.oxygen:sanitizer` participates in dependency package IDs through
  `tools.info.package_id:confs`; header-only recipes can still share their
  packages.
- Conan rejects an ASan option paired with an ordinary dependency profile or a
  non-Debug configuration. CMake checks consistency with the generated
  toolchain.

Keep the ordinary and ASan build trees alongside each other. Switch presets or
use `-Sanitized` with the build/run helpers; do not toggle instrumentation
inside an existing tree or edit the recipe to enable it. See the
[preset guide](tools/presets/README.md) for tree identities and SDK
destinations.

#### Example install commands

Use `tools/build-tree.ps1` from an initialized compiler shell. `generate` runs
Conan installation and CMake configuration; `configure` reconfigures an existing
preset without Conan, deployment or cleanup. Both prepare clangd after a
successful Ninja configuration. VS Code retains its existing post-configure
hook.

Generation preserves existing output by default. `-Clean` explicitly resets the
selected build trees and their family's SDK configuration directories. Profile
paths are relative to Oxygen.Engine; Conan profile names are also accepted.

```powershell
# ASan (recommended)
.\tools\build-tree.ps1 generate profiles/windows-msvc-asan.ini

# Non-ASan, preserving existing build products
.\tools\build-tree.ps1 generate profiles/windows-msvc.ini

# Generate Tracy-enabled builds alongside standard builds
.\tools\build-tree.ps1 generate profiles/windows-msvc.ini -WithTracy

# Reconfigure as often as needed, without installing dependencies or cleaning
.\tools\build-tree.ps1 configure oxygen-ninja-default

# Optional local narrowing; a normal preset configure restores recipe defaults
.\tools\build-tree.ps1 configure oxygen-ninja-default -Define 'OXYGEN_BUILD_TESTS=OFF'

# Show usage
.\tools\build-tree.ps1 -Help
```

**CLI tools (oxybuild / oxyrun / oxytidy):**

Conan generates native presets per tree. The recipe adds Oxygen presets for
installed configurations to `CMakeUserPresets.json`, inheriting both the native
presets and the shared root defaults. CMake and VS Code use the same names:
configure `oxygen-ninja-default` or `oxygen-tracy-ninja-default`, then build
with `oxygen-ninja-debug` or `oxygen-tracy-ninja-release`, for example. Run
`cmake --list-presets=all` to see initialized trees. See the
[preset guide](tools/presets/README.md) for migration, schema compatibility, and
VS Code selection. The old platform wrapper names are no longer used.

- Use `tools\cli\oxybuild.ps1` and `tools\cli\oxyrun.ps1` to build and run
  targets with convenient, preset-based workflows. Direct `cmake --build`
  remains supported.
- Use `tools\cli\oxytidy.ps1` to run scoped parallel `clang-tidy` with the
  repo's `.clang-tidy`, `.clangd`, and CMake compile database.
- These build/run helpers **do not** run Conan automatically. Initialize build
  roots with `tools\build-tree.ps1 generate <profile>`.
- Build-root conventions:
  - Automatic selection uses initialized CMake presets: Release first, ordinary
    builds before ASan/Tracy, then Ninja before VS. Use `oxybuild -ListBuilds`.
  - `-BuildTree`, `-Config`, and `-Preset` constrain the selection.
- Sanitized builds details:
  - Use `-Sanitized` to require an ASan Debug build/run.
  - **Sanitized builds are always Debug.** An incompatible explicit
    configuration is rejected.
  - With `-Sanitized`, the available ASan Debug tree is selected using the same
    generator preference.

Examples:

```powershell
# Initialize build roots (ASan)
.\tools\build-tree.ps1 generate profiles/windows-msvc-asan.ini

# Build and run using sanitized presets (defaults to Debug and uses asan presets)
.\tools\cli\oxybuild.ps1 MyApp -Sanitized
.\tools\cli\oxyrun.ps1 MyApp -Sanitized -- --help
```

**Advanced / manual (direct Conan):**

```shell
cd DroidNet/projects/Oxygen.Engine

# ASan
conan install . --profile:host=profiles/windows-msvc-asan.ini --profile:build=profiles/windows-msvc-asan.ini --build=missing -s build_type=Debug --deployer-folder=out/install --deployer-package="oxygen/*"

# Non-ASan
conan install . --profile:host=profiles/windows-msvc.ini --profile:build=profiles/windows-msvc.ini --build=missing -s build_type=Debug --deployer-folder=out/install --deployer-package="oxygen/*"
```

### Useful commands

```powershell
$repoRoot=$(git rev-parse --show-toplevel); git diff --name-only --cached | Where-Object { $_ -match '\.(h|cpp)$' } | ForEach-Object { $abs=Join-Path $repoRoot $_; clang-format -i $abs; Write-Output "Formatted: $abs" }
```

```powershell
$repoRoot=$(git rev-parse --show-toplevel); git diff --name-only --cached | Where-Object { $_ -match '(CMakeLists\.txt|\.cmake)$' } | ForEach-Object { $abs=Join-Path $repoRoot $_; gersemi -i $abs; Write-Output "Formatted: $abs" }
```

### CMake helper docs

1. See [cmake/README.md](cmake/README.md) for reusable CMake helper usage,
   including build-time JSON schema embedding.

### Developer notes: running the BindlessCodeGen CLI

The bindless codegen tool is provided as a small library and a CLI entrypoint.
To avoid a Python runtime warning when running the CLI directly, prefer invoking
it as a module from a clean interpreter process:

```powershell
# From Oxygen.Engine after provisioning the repository environment:
& ../../.venv/Scripts/python.exe -m bindless_codegen.cli --input <path-to-BindingSlots.yaml> --out-cpp out.h --out-hlsl out.hlsl
```

Notes:

- The package uses lazy imports for submodules (no import-time side-effects), so
  `python -m bindless_codegen.cli` is the recommended invocation for
  development. Installing a console_scripts entrypoint (via setup/pyproject) is
  also a convenient option for CI and developer workflows.
- If you see a RuntimeWarning from runpy about modules found in sys.modules, it
  means the interpreter already had the package imported; running the CLI in a
  fresh process will avoid that.
