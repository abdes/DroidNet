# Oxygen Editor

The Oxygen Editor is the desktop application in which people make games with
[Oxygen Engine](../Oxygen.Engine/README.md). They create a project, bring in
models, images and scripts, build scenes, watch them live in the real engine,
cook them, and play them.

It is a WinUI 3 application written in C#. The engine runs inside it, so the
viewport shows what the game will show. The editor owns what people author; the
engine owns how it runs.

## Get it running

You need Windows x64, Visual Studio 2026 with .NET desktop and C++ development,
and the .NET SDK that [global.json](../../global.json) selects.

1. From the repository root, prepare the tools and the hooks:

   ```powershell
   ./init.ps1 -NoRestore
   ```

2. Prepare [the engine](../Oxygen.Engine/README.md#get-it-running), then build
   and install it from `projects/Oxygen.Engine`. The editor uses the engine
   installed in `out/install/<Configuration>` there, and never builds it:

   ```powershell
   cmake --build --preset oxygen-ninja-debug --target install-sdk
   ```

3. From the repository root, build the editor:

   ```powershell
   .\tooling\Build.ps1 -Solution projects\Oxygen.Editor\src\Oxygen.Editor.App.csproj -Configuration Debug
   ```

   Or generate the solution and work in Visual Studio, with `Oxygen.Editor.App`
   as the startup project:

   ```powershell
   ./projects/Oxygen.Editor/open.cmd
   ```

## Where to go next

| You want to                              | Read                                                                                    |
| ---------------------------------------- | --------------------------------------------------------------------------------------- |
| Know what the editor is meant to do      | [Product requirements](../../design/editor/PRD.md)                                      |
| Know its parts and how they fit together | [Architecture](../../design/editor/ARCHITECTURE.md)                                     |
| Understand how a feature works, and why  | [The designs](../../design/editor/README.md)                                            |
| Know where new code goes                 | [Project layout](../../design/editor/PROJECT-LAYOUT.md)                                 |
| Change the code                          | [The rules](AGENTS.md)                                                                  |
| Build, test or package                   | [Build workflows](../../tooling/doc/build.md), [the integration tests](tests/README.md) |
| Know what comes next                     | [Roadmap](ROADMAP.md)                                                                   |

## How the code is organized

This folder holds the application: its entry point, the workspace window and the
integration tests. Everything else is in the projects beside it.

| Projects                                                                                               | What they are                                      |
| ------------------------------------------------------------------------------------------------------ | -------------------------------------------------- |
| `Oxygen.Editor.Composition`, `Shell`, `Routing`                                                        | How the application is put together, and its frame |
| `Oxygen.Editor.World`, `Scenes`, `SceneEditor`, `SceneExplorer`, `SceneInspector`, `Viewports`         | Scenes, and the panels that edit them              |
| `Oxygen.Editor.Assets`, `ContentExplorer`, `ContentPipeline`, `Cooking`, `CookedInspector`, `Pickers`  | Assets: finding, choosing and cooking them         |
| `Oxygen.Editor.Materials`, `MaterialEditor`, `Models`, `ModelEditor`, `Textures`, `Input`, `Scripting` | The asset families and their editors               |
| `Oxygen.Editor.Runtime`, `Interop`, `LivePreview`                                                      | The engine inside the editor                       |
| `Oxygen.Editor.Projects`, `ProjectExplorer`, `Documents`, `Data`, `Schemas`                            | Projects, documents, settings and property schemas |
| `Oxygen.Editor.Controls`, `Output`, `Problems`                                                         | Shared controls and panels                         |
| `Oxygen.Managed.Core`, `Oxygen.Managed.Assets`                                                         | Identities and asset models the others share       |

## Where the editor keeps files

Packaged and unpackaged builds use the same durable storage policy:

- Settings remain under `%LOCALAPPDATA%\DroidNet\Oxygen Editor`.
- The state database remains at `.state\state.db` under that directory.
- New profiles default to `Oxygen Projects` under that directory. The last-used
  project location takes precedence; Documents remains a quick-save alternative.
- Projects can be stored on any accessible drive or folder. Defaults and picker
  starting locations are suggestions, not restrictions.

The MSIX manifest disables file-write virtualization, including for
user-selected project locations inside AppData. These files remain visible to
unpackaged builds, external tools and native engine services, and persist after
uninstall. Registry virtualization is not changed. This opt-out requires Windows
10 version 1903 or later; older MSIX environments do not provide the same
file-write guarantee. No existing projects, settings or databases are moved or
overwritten.

Project and import browsing use Aura's shared
`Microsoft.Windows.Storage.Pickers` service. Dialog ownership comes from the
actual window id rather than the foreground HWND. Project-location,
asset-source, model-destination, texture-destination and local-mount pickers
have distinct remembered locations. Asset-source browsing groups supported types
into all supported assets, 3D models and textures.

More on [picker ownership and specifications](../Aura/docs/design.md#dialogs)
and on [DynamicTree startup optimizations](../Controls/DynamicTree/README.md).

## License

MIT. See [LICENSE](../../LICENSE).
