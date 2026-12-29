# VS Code with clangd

Open `Oxygen.Engine` as the VS Code workspace folder. Use CMake Tools and
vscode-clangd 0.6.0 or newer (command substitutions are required). Provision the
repository `.venv` with `build-tree generate` or root `uv sync --locked`; the
task uses that interpreter directly rather than the VS Code process's PATH. No
custom extension or extension installation is performed by this workspace.

The integration was inspected against CMake Tools 1.24.42, including its native
`cmake.postConfigureTask` setting and build-directory/build-type commands.

1. Select a Ninja configure preset and a build preset in CMake Tools.
2. Configure. The native `cmake.postConfigureTask` runs **Oxygen: prepare clangd
   databases**. Wait for that task to finish successfully.
3. Run **clangd: Restart language server**.
4. When switching build configuration or configure preset, restart clangd again.
   A new build tree must be configured/prepared first. Switching Debug/Release
   within an already prepared multi-config tree does not require
   reconfiguration.

The clangd startup argument resolves CMake Tools' selected build directory and
build type to a database of that tree.
[Compile databases for clangd](../tools/oxytools/docs/clangd-databases.md)
explains how those are made, and how to make them after a direct
`cmake --preset ...`, which does not run the post-configure task. A missing or
invalid database is a task error: configure the selected Ninja tree, or rerun
the task. Configuring another tree does not select it for the current editor
window.

Microsoft C/C++ IntelliSense is disabled in this workspace to avoid duplicate
language services; the extension can still supply debugging features.

Opening the repository root is a different VS Code workspace and does not
inherit this folder's settings/tasks. A parent embedding Oxygen owns its own
editor configuration; Oxygen's CMake never edits it.
