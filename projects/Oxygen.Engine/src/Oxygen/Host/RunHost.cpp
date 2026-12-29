//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/StartupPlan.h>
#include <Oxygen/Control/CommandDispatchModule.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/ControlServer.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/Internal/PersistenceLock.h>
#include <Oxygen/Host/RunHost.h>
#include <Oxygen/ImGui/ImGuiModule.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/Loader/GraphicsBackendLoader.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/EventLoop.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/Platform/Platform.h>

template <> struct oxygen::co::EventLoopTraits<oxygen::host::HostContext> {
  static auto Run(oxygen::host::HostContext& host) -> void
  {
    while (host.running.load(std::memory_order_relaxed)) {
      host.platform->Async().PollOne();
      if (!host.headless) {
        host.platform->Events().PollOne();
      }
    }
  }
  static auto Stop(oxygen::host::HostContext& host) -> void
  {
    host.running.store(false, std::memory_order_relaxed);
  }
  static auto IsRunning(const oxygen::host::HostContext& host) -> bool
  {
    return host.running.load(std::memory_order_relaxed);
  }
  static auto EventLoopId(oxygen::host::HostContext& host) -> EventLoopID
  {
    return EventLoopID(&host);
  }
};

namespace oxygen::host {

namespace {

  auto RegisterHostModules(HostContext& host) -> void
  {
    auto input
      = std::make_unique<engine::InputSystem>(host.platform->Input().ForRead());
    host.input_system = observer_ptr { input.get() };
    RegisterRequiredModule(*host.engine, std::move(input));
    if (!host.headless) {
      RegisterRequiredModule(
        *host.engine, std::make_unique<imgui::ImGuiModule>());
    }
  }

  //! Warns about startup variables that nobody has registered: a typing
  //! mistake on the command line would otherwise go unnoticed.
  auto ReportUnknownVariables(const console::Console& console,
    const console::ConsoleStartupPlan& startup_cvars) -> void
  {
    for (const auto& entry : startup_cvars.Entries()) {
      if (!console.FindCVar(entry.name)) {
        LOG_F(WARNING, "'{}' was set at startup, but is not a console variable",
          entry.name);
      }
    }
  }

  //! Registers everything that the program consists of.
  auto RegisterModulesOf(HostContext& host, const HostConfig& config,
    const RegisterModules& register_modules) -> void
  {
    RegisterRequiredModule(*host.engine,
      std::make_unique<control::CommandDispatchModule>(
        observer_ptr { host.commands.get() }));
    RegisterHostModules(host);
    if (register_modules) {
      register_modules(*host.engine, host);
    }
    ReportUnknownVariables(host.engine->GetConsole(), config.startup_cvars);
  }

  //! Runs the program until its engine stops. `started` becomes true when all
  //! of it is there.
  auto AsyncMain(HostContext& host, const RegisterModules& register_modules,
    const HostConfig& config, bool& started) -> co::Co<int>
  {
    const auto& lifetime = config.lifetime;
    OXCO_WITH_NURSERY(n)
    {
      host.running.store(true, std::memory_order_relaxed);
      host.nursery = observer_ptr { &n };

      co_await n.Start(&Platform::ActivateAsync, std::ref(*host.platform));
      host.platform->Run();

      const auto gfx = host.gfx_weak.lock();
      CHECK_NOTNULL_F(gfx);
      co_await n.Start(&Graphics::ActivateAsync, std::ref(*gfx));
      gfx->Run();

      co_await n.Start(&AsyncEngine::ActivateAsync, std::ref(*host.engine));
      host.engine->Run();

      // Commands run in the host's nursery, so jobs outlive module teardown.
      host.commands = std::make_unique<control::CommandDispatcher>(
        observer_ptr<IAsyncEngine> { host.engine.get() },
        observer_ptr { host.events.get() });
      co_await n.Start(
        &control::CommandDispatcher::ActivateAsync, std::ref(*host.commands));
      if (!lifetime.stop.stop_requested()) {
        RegisterModulesOf(host, config, register_modules);
      }

      if (config.control && !lifetime.stop.stop_requested()) {
        host.control_server = std::make_unique<control::ControlServer>(
          observer_ptr<IAsyncEngine> { host.engine.get() },
          observer_ptr { host.commands.get() },
          observer_ptr { host.events.get() },
          host.platform->Async().IoContext(), *config.control);
        co_await n.Start(&control::ControlServer::ActivateAsync,
          std::ref(*host.control_server));
        host.control_server->Run();
      }

      n.Start([&host, &config] -> co::Co<> {
        co_await host.platform->Windows().LastWindowClosed();
        LOG_F(INFO, "{}: last window closed -> ngin.quit",
          config.engine.application.name);
        // Closing the window is an interaction like any other: a command.
        host.commands->PostLine("ngin.quit",
          commands::CommandContext { .source = commands::CommandSource::kUi });
      });

      if (!lifetime.stop.stop_requested()) {
        started = true;
        LOG_F(INFO, "{}: started", config.engine.application.name);
        if (lifetime.on_started) {
          lifetime.on_started();
        }
      }
      // Stops at once when it was asked for already.
      const auto stop = std::stop_callback(lifetime.stop,
        [engine = host.engine.get()] -> void { engine->Stop(); });

      co_await host.engine->Completed();
      if (host.control_server) {
        // Clients receive the events of the shutdown before the connections
        // close.
        co_await host.control_server->FlushAsync();
      }
      host.nursery = nullptr;
      co_return co::kCancel;
    };
    co_return EXIT_SUCCESS;
  }

  //! Resolves the settings the host derives from other settings.
  auto Resolve(HostConfig& config) -> void
  {
    const bool headless = config.platform.headless;
    config.engine.graphics.headless = headless;
    config.engine.graphics.enable_imgui = !headless;
    if (const auto cores = std::thread::hardware_concurrency(); cores > 0U) {
      config.platform.thread_pool_size
        = (std::min)(config.platform.thread_pool_size, cores);
    }
  }

  //! Saves GPU captures in the workspace, unless they have a place already.
  auto EnsureCaptureFile(
    FrameCaptureConfig& capture, const Workspace& workspace) -> void
  {
    if (capture.provider != FrameCaptureProvider::kNone
      && capture.capture_file_template.empty()) {
      capture.capture_file_template
        = workspace.NewPath(WorkspaceFolder::kCaptures, {}).string();
    }
  }

  //! Claims the folder of the saved state. A program that does not get it runs
  //! with what is saved there, and saves nothing.
  auto ClaimSavedState(const std::filesystem::path& folder, HostConfig& config)
    -> std::unique_ptr<PersistenceLock>
  {
    auto lock = std::make_unique<PersistenceLock>(folder);
    if (lock->IsOwner()) {
      return lock;
    }
    config.engine.save_console_state = false;
    const auto& application = config.engine.application.name;
    if (lock->Problem() == std::errc::device_or_resource_busy) {
      LOG_F(WARNING,
        "{}: another instance owns the saved state in '{}'; this instance "
        "uses it but will not save its settings, console variables or "
        "history",
        application, folder.string());
    } else {
      LOG_F(WARNING,
        "{}: cannot write in '{}' ({}); settings, console variables and "
        "history of this run will not be saved",
        application, folder.string(), lock->Problem().message());
    }
    return lock;
  }

  //! Stops and releases everything `RunHost` created, in reverse order.
  auto TearDown(HostContext& host, const GraphicsBackendLoader& loader,
    const bool backend_loaded) -> void
  {
    if (host.engine) {
      host.engine->Stop();
    }
    if (host.platform) {
      host.platform->Stop();
    }
    // Created last, released first: the control server's sockets and timers
    // belong to the platform's I/O context, and the dispatcher runs the
    // engine's commands.
    host.control_server.reset();
    host.commands.reset();
    host.engine.reset();
    if (auto gfx = host.gfx_weak.lock()) {
      gfx->Stop();
    }
    // Nobody may hold the Graphics instance past this point.
    if (backend_loaded) {
      loader.UnloadBackend();
    }
    host.platform.reset();
  }

} // namespace

auto RegisterRequiredModule(
  AsyncEngine& engine, std::unique_ptr<engine::EngineModule> module) -> void
{
  CHECK_NOTNULL_F(module.get());
  const std::string name(module->GetName());
  if (!engine.RegisterModule(std::move(module))) {
    throw std::runtime_error("Module registration failed: " + name);
  }
}

auto RunHost(PathFinder path_finder, HostConfig config,
  const RegisterModules& register_modules) -> int
{
  const auto workspace = path_finder.Workspace();
  CHECK_F(!workspace.Root().empty(), "a program must name its workspace");
  const auto& application = config.engine.application.name;
  HostContext host {};
  auto persistence_lock = std::unique_ptr<PersistenceLock> {};
  // The host is a library: the loader's first call does not come from the
  // executable, so it uses the relaxed singleton.
  const auto& loader = GraphicsBackendLoader::GetInstanceRelaxed();
  const auto& lifetime = config.lifetime;
  bool backend_loaded = false;
  bool started = false;
  int exit_code = EXIT_FAILURE;
  auto failure = std::string {};
  try {
    Resolve(config);
    EnsureCaptureFile(config.engine.graphics.frame_capture, workspace);
    LOG_F(INFO, "{}: workspace '{}'", application, workspace.Root().string());

    host.headless = config.platform.headless;
    host.window = config.window;
    if (config.control) {
      host.instance_name = config.control->name;
    }

    // The first instance of an application owns its saved state; a later one
    // starts from it but does not save, rather than overwrite the owner's
    // changes on exit.
    if (config.engine.save_console_state) {
      persistence_lock
        = ClaimSavedState(path_finder.CVarsArchivePath().parent_path(), config);
      host.owns_persistence = persistence_lock->IsOwner();
    }

    host.platform = std::make_shared<Platform>(config.platform);
    host.gfx_weak = loader.LoadBackend(
      config.backend, config.engine.graphics, path_finder.Config());
    backend_loaded = !host.gfx_weak.expired();
    if (!backend_loaded) {
      throw std::runtime_error("Failed to load the graphics backend");
    }
    host.gfx_weak.lock()->CreateCommandQueues(host.queue_strategy);

    host.engine = std::make_shared<AsyncEngine>(host.platform, host.gfx_weak,
      std::move(path_finder), config.engine, config.startup_cvars);

    exit_code
      = co::Run(host, AsyncMain(host, register_modules, config, started));
  } catch (const std::exception& ex) {
    failure = ex.what();
    LOG_F(ERROR, "{}: {}", application, failure);
    exit_code = EXIT_FAILURE;
  }

  if (started && lifetime.on_stopping) {
    lifetime.on_stopping();
  }
  TearDown(host, loader, backend_loaded);
  LOG_F(INFO, "{}: exit code {}", application, exit_code);
  if (exit_code != EXIT_SUCCESS && lifetime.on_failed) {
    lifetime.on_failed(failure);
  }
  return exit_code;
}

} // namespace oxygen::host
