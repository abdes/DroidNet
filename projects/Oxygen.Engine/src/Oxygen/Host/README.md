# Oxygen Host

`Oxygen.Host` gives a program its window, its start and its end. The program
says which modules it has and which views it shows; the host brings everything
up, puts the views into the window, and brings everything down again. The player
and the examples stand on it.

## Writing a program

The module of the program derives from `HostModule`, and answers one question in
each frame: what do you want to show?

```cpp
class HarbourModule final : public host::HostModule {
  OXYGEN_TYPED(HarbourModule)

public:
  using HostModule::HostModule;

  auto GetName() const noexcept -> std::string_view override
  {
    return "Harbour";
  }
  auto GetPriority() const noexcept -> engine::ModulePriority override
  {
    return engine::kModulePriorityHighest;
  }
  auto GetSupportedPhases() const noexcept -> engine::ModulePhaseMask override
  {
    return kHostPhases;
  }

protected:
  auto BuildViews(engine::FrameContext&, host::HostViews& views)
    -> void override
  {
    const auto main = Publisher().GetOrCreateViewId("Main");
    views.views.push_back(
      vortex::CompositionView::ForScene(main, View {}, camera_));
    views.main = main;
  }

private:
  scene::SceneNode camera_;
};
```

`RunHost` does the rest, and returns the exit code of the program. Before that,
the program says where its files are, and names its workspace:

```cpp
const auto path_finder = host::MakePathFinder(command_line,
  PathFinderConfig::Create()
    .WithEngineRoot(engine_root)
    .WithWorkspace(PathFinderConfig::DefaultWorkspace("harbour"))
    .Build());

return host::RunHost(path_finder, std::move(config),
  [](AsyncEngine& engine, host::HostContext& host) -> void {
    host::RegisterRequiredModule(
      engine, std::make_unique<HarbourModule>(host));
    host::RegisterRequiredModule(engine,
      std::make_unique<vortex::Renderer>(
        host.gfx_weak, renderer_config, capabilities));
  });
```

The program brings its own renderer, because it knows what it needs from it. A
smaller example that runs is [VortexBasic](../../../Examples/VortexBasic).

A program that shows the engine in windows of its own calls `RunHost` on a
second thread, without a window of the host. `HostConfig::lifetime` tells it
when the engine is there, and lets it end the engine:
[a program inside another one](../../../design/runtime/host.md#a-program-inside-another-one).

## Showing a scene

Build the scene while another one is shown, and put it on the stage. It is
swapped in at the start of a frame:

```cpp
Stage().Stage(scene);
Stage().SetStagedMainCamera(camera);
```

`Stage().GetActiveScene()` gives a handle that knows when its scene has been
replaced. Whoever keeps a scene for later keeps this handle, and not a pointer.

## The command line

`RuntimeCli.h` has the options that all programs share. Take the groups you want
with `MakeRuntimeOptions` and its sisters, and add your own beside them.
`MakePathFinder` takes the workspace from it, and `ApplyRuntimeCli` checks the
other values and writes them into the `HostConfig`.

## Where to go next

- [Host](../../../design/runtime/host.md): what happens at the start, at the end
  and in a frame, the commands, and all options.
- [Debug UI](../../../design/runtime/debug-ui.md): the toolbar, the view modes
  and the console.
- [Workspace](../../../design/runtime/workspace.md): where the files of a
  program are.
- [`Oxygen.Control`](../Control/README.md): how a module runs a command, and
  publishes events.
