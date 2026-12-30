//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Content/InputContextHydration.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Host/GpuWorkOverlay.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/HostModule.h>
#include <Oxygen/Host/HostWindow.h>
#include <Oxygen/Host/Internal/ISnapshotSource.h>
#include <Oxygen/Host/Internal/InputCommands.h>
#include <Oxygen/Host/Internal/MainViewOptions.h>
#include <Oxygen/Host/Internal/SnapshotCommand.h>
#include <Oxygen/Host/Internal/ViewSnapshots.h>
#include <Oxygen/Host/Internal/ViewportToolbar.h>
#include <Oxygen/ImGui/ImGuiModule.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Window.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/Renderer.h>

namespace oxygen::host {

namespace {

  auto MakeWindow(const HostContext& host) -> std::shared_ptr<HostWindow>
  {
    if (host.headless) {
      return nullptr;
    }
    return std::make_shared<HostWindow>(observer_ptr { host.platform.get() },
      observer_ptr { host.engine.get() }, host.gfx_weak,
      host.window.resolution);
  }

  constexpr std::string_view kWindowedMode = "windowed";
  constexpr std::string_view kBorderlessMode = "borderless";

  //! The smallest and the largest side of the framebuffer, in physical pixels.
  constexpr std::uint32_t kMinWindowExtent = 64U;
  constexpr std::uint32_t kMaxWindowExtent = 16384U;

  //! Registers `host.window.size` and `host.window.mode`. `window` must outlive
  //! the registrations.
  auto RegisterWindowCommands(commands::CommandRegistry& registry,
    const observer_ptr<HostWindow> window) -> void
  {
    using commands::CommandArgs;
    using commands::CommandAvailability;
    using commands::CommandContext;
    using commands::CommandParam;
    using commands::CommandResult;
    using commands::ExecutionStatus;
    using commands::ParamType;

    const auto extent_param
      = [](std::string name, std::string help) -> CommandParam {
      return CommandParam {
        .name = std::move(name),
        .type = ParamType::kInt,
        .help = std::move(help),
        .required = true,
        .min_value = static_cast<double>(kMinWindowExtent),
        .max_value = static_cast<double>(kMaxWindowExtent),
      };
    };
    static_cast<void>(registry.Register(commands::CommandDefinition {
      .name = "host.window.size",
      .label = "Window Size",
      .help = "Resize the window's framebuffer, in physical pixels; a maximized "
              "window is restored first",
      .params = {
        extent_param("width", "Framebuffer width, in physical pixels"),
        extent_param("height", "Framebuffer height, in physical pixels"),
      },
      .availability = [window](const CommandContext&) -> CommandAvailability {
        const auto shown = window->GetWindow();
        if (!shown) {
          return { .enabled = false, .reason = "the window is closed" };
        }
        if (shown->FullScreen()) {
          return { .enabled = false, .reason = "the window is full screen" };
        }
        if (shown->Minimized()) {
          return { .enabled = false, .reason = "the window is minimized" };
        }
        return {};
      },
      .handler
      = [window](const CommandArgs& args, const CommandContext&) -> CommandResult {
        const auto shown = window->GetWindow();
        if (!shown) {
          return CommandResult::Failure(
            ExecutionStatus::kDisabled, "the window is closed");
        }
        if (shown->Maximized()) {
          shown->Restore();
        }
        const platform::window::ExtentT extent {
          .width = static_cast<std::uint32_t>(args.GetInt("width")),
          .height = static_cast<std::uint32_t>(args.GetInt("height")),
        };
        shown->ResizeFramebuffer(extent);
        return CommandResult::Success({},
          nlohmann::json {
            { "width", extent.width },
            { "height", extent.height },
          });
      },
    }));
    static_cast<void>(registry.Register(commands::CommandDefinition {
      .name = "host.window.mode",
      .label = "Window Mode",
      .help = "Show the window in a frame, or borderless over its display at the "
              "desktop resolution",
      .params = {
        CommandParam {
          .name = "mode",
          .type = ParamType::kEnum,
          .help = "windowed or borderless",
          .required = true,
          .allowed_values = {
            std::string(kWindowedMode),
            std::string(kBorderlessMode),
          },
        },
      },
      .availability = [window](const CommandContext&) -> CommandAvailability {
        if (!window->GetWindow()) {
          return { .enabled = false, .reason = "the window is closed" };
        }
        return {};
      },
      .handler
      = [window](const CommandArgs& args, const CommandContext&) -> CommandResult {
        const auto shown = window->GetWindow();
        if (!shown) {
          return CommandResult::Failure(
            ExecutionStatus::kDisabled, "the window is closed");
        }
        const auto& mode = args.GetString("mode");
        if (mode == kBorderlessMode) {
          shown->EnterBorderlessFullScreen();
        } else {
          shown->ExitFullScreen();
        }
        return CommandResult::Success({}, nlohmann::json { { "mode", mode } });
      },
    }));
  }

} // namespace

HostModule::HostModule(const HostContext& host)
  : host_(host)
  , window_(MakeWindow(host))
  , publisher_(observer_ptr { host.engine.get() }, host.gfx_weak,
      observer_ptr { window_.get() })
  , snapshots_(std::make_unique<ViewSnapshots>(
      observer_ptr { &publisher_ }, host.gfx_weak))
  , snapshot_command_(std::make_unique<SnapshotCommand>(
      host.engine->GetPathFinder().Workspace(), host.platform,
      observer_ptr<ISnapshotSource> { snapshots_.get() }))
  , main_view_options_(std::make_unique<MainViewOptions>())
  , toolbar_(std::make_unique<ViewportToolbar>())
{
  publisher_.SetMainViewReadyHandler(
    [this](const ViewId view_id, const scene::SceneNode& camera,
      const ViewPort& viewport) -> void {
      OnMainViewReady(view_id, camera, viewport);
    });
  publisher_.SetRetainInactiveViewPredicate(
    [this](
      const ViewId view_id) -> bool { return RetainInactiveView(view_id); });
}

HostModule::~HostModule() = default;

auto HostModule::GpuWork() noexcept -> GpuWorkOverlay&
{
  return toolbar_->GpuWork();
}

auto HostModule::UiTopInset() const noexcept -> float
{
  return toolbar_->TopInset();
}

auto HostModule::BuildWindowProperties() const -> platform::window::Properties
{
  constexpr std::uint32_t kDefaultWidth = 1280U;
  constexpr std::uint32_t kDefaultHeight = 720U;
  platform::window::Properties props("Oxygen");
  props.extent = { .width = kDefaultWidth, .height = kDefaultHeight };
  props.flags = {
    .hidden = false,
    .always_on_top = false,
    .full_screen = host_.window.fullscreen,
    .maximized = false,
    .minimized = false,
    .resizable = true,
    .borderless = false,
  };
  return props;
}

auto HostModule::OnAttached(const observer_ptr<IAsyncEngine> engine) noexcept
  -> bool
{
  try {
    auto properties = BuildWindowProperties();
    if (!host_.instance_name.empty()) {
      properties.title += " [" + host_.instance_name + "]";
    }
    if (window_ && !window_->Create(properties)) {
      LOG_F(ERROR, "{}: could not create the host window", GetName());
      return false;
    }
    return OnHostAttached(engine);
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: attach failed: {}", GetName(), ex.what());
  } catch (...) {
    LOG_F(ERROR, "{}: attach failed with an unknown exception", GetName());
  }
  return false;
}

auto HostModule::OnShutdown() noexcept -> void
{
  try {
    toolbar_->ReleaseGpuTimeline();
    console_host_.UnregisterCommands();
    snapshots_->Shutdown();
    publisher_.Shutdown();
    stage_.Clear();
    views_ = {};
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: shutdown failed: {}", GetName(), ex.what());
  } catch (...) {
    LOG_F(ERROR, "{}: shutdown failed with an unknown exception", GetName());
  }
}

auto HostModule::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> registry) noexcept -> void
{
  try {
    console_host_.RegisterCommands(*registry);
    if (window_) {
      RegisterWindowCommands(*registry, observer_ptr { window_.get() });
    }
    snapshot_command_->Register(*registry);
    RegisterInputCommands(
      *registry, host_.platform,
      [host_window = std::weak_ptr(window_)] -> observer_ptr<platform::Window> {
        const auto shown = host_window.lock();
        return shown ? shown->GetWindow() : nullptr;
      },
      observer_ptr { host_.commands.get() });
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: command registration failed: {}", GetName(), ex.what());
  } catch (...) {
    LOG_F(ERROR, "{}: command registration failed with an unknown exception",
      GetName());
  }
}

auto HostModule::PostLine(
  std::string line, const commands::CommandSource source) const -> void
{
  if (host_.commands) {
    host_.commands->PostLine(
      std::move(line), commands::CommandContext { .source = source });
  }
}

auto HostModule::RegisterConsoleBindings(
  const observer_ptr<console::Console> console) noexcept -> void
{
  try {
    MainViewOptions::RegisterConsoleBindings(*console);
    ViewportToolbar::RegisterConsoleBindings(*console);
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: console registration failed: {}", GetName(), ex.what());
  } catch (...) {
    LOG_F(ERROR, "{}: console registration failed with an unknown exception",
      GetName());
  }
}

auto HostModule::ApplyConsoleCVars(
  const observer_ptr<const console::Console> console) noexcept -> void
{
  try {
    *main_view_options_ = MainViewOptions::FromConsole(*console);
  } catch (const std::exception& ex) {
    LOG_F(
      ERROR, "{}: reading console variables failed: {}", GetName(), ex.what());
  } catch (...) {
    LOG_F(ERROR,
      "{}: reading console variables failed with an unknown exception",
      GetName());
  }
}

auto HostModule::OnFrameStart(const observer_ptr<engine::FrameContext> context)
  -> void
{
  DCHECK_NOTNULL_F(context);
  snapshots_->Collect();
  publisher_.BeginFrame(*context);
  if (stage_.PublishStaged()) {
    StartSceneInput();
    OnScenePublished(*context);
  }
  context->SetScene(stage_.TryGetScene());
}

auto HostModule::StartSceneInput() -> void
{
  const auto contexts = stage_.TakePublishedInputContexts();
  const auto input = host_.input_system;
  if (!input) {
    return;
  }
  input->ClearAllMappingContexts();
  input->ClearAllActions();
  InstallInput(*input);
  for (const auto& context : contexts) {
    // Hydration logs why a context does not start; the others still do.
    std::ignore = content::StartInputContext(
      context, *host_.engine->GetAssetLoader(), *input);
  }
}

auto HostModule::OnSceneMutation(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  views_ = {};
  if (!window_ || window_->GetWindow()) {
    BuildViews(*context, views_);
    main_view_options_->ApplyToMain(views_.views, views_.main);
  }
  snapshots_->AddViews(views_, context->GetFrameSequenceNumber());
  co_return;
}

auto HostModule::OnGuiUpdate(const observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  const auto imgui_module = ResolveImGuiModule();
  if (!imgui_module || !imgui_module->IsFrameActive()) {
    co_return;
  }
  auto* imgui_context = imgui_module->GetImGuiContext();
  if (imgui_context == nullptr) {
    co_return;
  }
  ImGui::SetCurrentContext(imgui_context);
  const auto run
    = [this](std::string line, const commands::CommandSource source) -> void {
    PostLine(std::move(line), source);
  };
  toolbar_->Draw(*host_.engine, *context, ResolveRenderer(), views_.main,
    console_host_.State(), run, GetReplayControls());
  console_host_.Draw(host_.engine->GetConsole(), imgui_context, run);
  co_return;
}

auto HostModule::OnPublishViews(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  publisher_.Publish(*context, views_);
  co_return;
}

auto HostModule::OnCompositing(const observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  publisher_.Compose(
    [this, context](vortex::Renderer::RuntimeCompositionInput& input) -> void {
      AppendCompositionLayers(*context, input);
    });
  co_return;
}

auto HostModule::HasRenderableWindow() const noexcept -> bool
{
  return host_.headless
    || (window_ && window_->GetWindow() && !window_->IsShuttingDown());
}

auto HostModule::ResolveRenderer() const noexcept
  -> observer_ptr<vortex::Renderer>
{
  if (const auto renderer = host_.engine->GetModule<vortex::Renderer>()) {
    return observer_ptr { &renderer->get() };
  }
  return nullptr;
}

auto HostModule::ResolveImGuiModule() const noexcept
  -> observer_ptr<imgui::ImGuiModule>
{
  if (const auto module = host_.engine->GetModule<imgui::ImGuiModule>()) {
    return observer_ptr { &module->get() };
  }
  return nullptr;
}

} // namespace oxygen::host
