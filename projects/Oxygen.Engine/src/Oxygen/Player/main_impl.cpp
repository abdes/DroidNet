//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Windows.h> // IWYU pragma: keep

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <source_location>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <libloaderapi.h>
#include <minwindef.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Clap/Cli.h>
#include <Oxygen/Clap/Command.h>
#include <Oxygen/Clap/Fluent/CommandBuilder.h>
#include <Oxygen/Clap/Fluent/DSL.h>
#include <Oxygen/Clap/Fluent/OptionValueBuilder.h>
#include <Oxygen/Clap/Option.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Control/ControlServer.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/RunHost.h>
#include <Oxygen/Host/RuntimeCli.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/Player/LaunchFile.h>
#include <Oxygen/Player/PlayerConfig.h>
#include <Oxygen/Player/PlayerModule.h>
#include <Oxygen/Player/Protocol/EventPublisher.h>
#include <Oxygen/Replay/ReplayModule.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>

namespace host = oxygen::host;
namespace player = oxygen::player;
namespace replay = oxygen::replay;
namespace vortex = oxygen::vortex;

using oxygen::AsyncEngine;
using oxygen::observer_ptr;
using oxygen::PathFinder;
using oxygen::PathFinderConfig;
using oxygen::RendererConfig;
using oxygen::RendererImplementation;
using oxygen::Result;
using oxygen::clap::CmdLineArgumentsError;
using oxygen::clap::Command;
using oxygen::clap::CommandBuilder;
using oxygen::clap::Option;
using oxygen::clap::Options;
using oxygen::graphics::QueueRole;

namespace {

auto MakeEngineOptions(bool& verify_hashes) -> std::shared_ptr<Options>
{
  auto options = std::make_shared<Options>("Engine options");
  options->Add(Option::WithKey("verify-hashes")
      .About("Verify cooked content hashes when mounting")
      .Long("verify-hashes")
      .WithValue<bool>()
      .DefaultValue(false)
      .ImplicitValue(true)
      .UserFriendlyName("enabled")
      .StoreTo(&verify_hashes)
      .Build());
  return options;
}

auto ExecutablePath() -> std::filesystem::path
{
  auto buffer = std::wstring(MAX_PATH, L'\0');
  for (;;) {
    const auto length = GetModuleFileNameW(
      nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0U) {
      throw std::runtime_error("cannot locate the player executable");
    }
    if (length < buffer.size()) {
      buffer.resize(length);
      return buffer;
    }
    buffer.resize(buffer.size() * 2U);
  }
}

//! Where the files of the engine are. An installed SDK has them in
//! `share/oxygen`, beside the `bin` of the player. In a build tree they are
//! below the sources of the engine.
auto EnginePaths() -> PathFinderConfig::Builder
{
  auto sdk_root = ExecutablePath().parent_path().parent_path();
  constexpr auto kSdkShaders
    = std::string_view { "share/oxygen/shaders/shaders.bin" };
  if (std::filesystem::is_regular_file(sdk_root / kSdkShaders)) {
    return PathFinderConfig::Create()
      .WithEngineRoot(std::move(sdk_root))
      .WithShaderLibraryPath(kSdkShaders)
      .WithEngineContentPakPath("share/oxygen/engine.pak");
  }
  return PathFinderConfig::Create().WithEngineRoot(
    std::filesystem::path(std::source_location::current().file_name())
      .parent_path() // Player
      .parent_path() // Oxygen
      .parent_path() // src
      .parent_path());
}

auto MakePathFinder(const player::PlayerConfig& player_config,
  const host::RuntimeCliState& runtime) -> PathFinder
{
  return host::MakePathFinder(runtime,
    EnginePaths()
      .WithSourceMounts(player_config.source_mounts)
      .WithWorkspace(PathFinderConfig::DefaultWorkspace("player"))
      .Build());
}

//! The window of the launch file. The command line wins over it, and a
//! full-screen window that is given no size keeps the mode of its display.
auto ApplyWindow(const player::PlayerConfig::Window& window,
  const bool is_fullscreen_given, host::RuntimeCliState& runtime,
  host::HostConfig& config) -> void
{
  if (!is_fullscreen_given) {
    runtime.fullscreen
      = window.mode == player::PlayerConfig::Window::Mode::kBorderless;
  }
  if (!runtime.fullscreen) {
    config.window.resolution
      = { .width = window.width, .height = window.height };
  }
}

auto MakeHostConfig(const player::PlayerConfig& player_config,
  const bool verify_hashes) -> host::HostConfig
{
  auto config = host::HostConfig {};
  config.engine.renderer.implementation = RendererImplementation::kVortex;
  config.engine.application = { .name = "Oxygen Player", .version = 1U };
  config.engine.enable_asset_loader = true;
  config.engine.asset_loader.verify_content_hashes = verify_hashes;
  config.engine.scripting.enable_hot_reload
    = !player_config.source_mounts.empty();
  if (player_config.control) {
    config.control = oxygen::control::ControlServerConfig {
      .port = player_config.control->port,
      .application = config.engine.application.name,
      .exit_when_owner_leaves = player_config.control->exit_when_owner_leaves,
    };
  }
  return config;
}

auto RegisterModules(AsyncEngine& engine, host::HostContext& context,
  player::LaunchFile launch_file, const player::PlayerConfig& player_config)
  -> void
{
  host::RegisterRequiredModule(engine,
    std::make_unique<oxygen::scripting::ScriptingModule>(
      oxygen::engine::kScriptingModulePriority));
  host::RegisterRequiredModule(engine,
    std::make_unique<oxygen::physics::PhysicsModule>(
      oxygen::engine::kPhysicsModulePriority));
  auto module = std::make_unique<player::PlayerModule>(context,
    std::move(launch_file), player_config.window.title,
    std::make_shared<player::EventPublisher>(
      observer_ptr { context.events.get() }));
  if (player_config.recording) {
    const auto player = observer_ptr { module.get() };
    host::RegisterRequiredModule(engine,
      std::make_unique<replay::ReplayModule>(replay::ReplayModule::Config {
        .workspace = engine.GetPathFinder().Workspace(),
        .present_scene
        = [player] -> replay::SceneStart { return player->PresentStart(); },
        .goes_on = [player] -> bool { return player->GoesOn(); },
        .go_on = [player](const replay::SceneStart& scene) -> void {
          player->GoOnIn(scene);
        },
        .play = [player](const replay::SceneStart& scene)
          -> Result<void, std::string> { return player->PlayFrom(scene); },
      }));
  }
  host::RegisterRequiredModule(engine, std::move(module));

  constexpr auto kCapabilities
    = vortex::RendererCapabilityFamily::kScenePreparation
    | vortex::RendererCapabilityFamily::kGpuUploadAndAssetBinding
    | vortex::RendererCapabilityFamily::kLightingData
    | vortex::RendererCapabilityFamily::kShadowing
    | vortex::RendererCapabilityFamily::kEnvironmentLighting
    | vortex::RendererCapabilityFamily::kFinalOutputComposition
    | vortex::RendererCapabilityFamily::kDiagnosticsAndProfiling
    | vortex::RendererCapabilityFamily::kDeferredShading;
  const auto renderer_config = RendererConfig {
    .upload_queue_key
    = context.queue_strategy.KeyFor(QueueRole::kTransfer).get(),
  };
  host::RegisterRequiredModule(engine,
    std::make_unique<vortex::Renderer>(
      context.gfx_weak, renderer_config, kCapabilities));
}

auto Run(host::RuntimeCliState& runtime, const bool is_fullscreen_given,
  const bool verify_hashes, const player::LaunchFile& launch_file) -> int
{
  const auto player_config = launch_file.ReadConfig();
  if (!player_config) {
    LOG_F(ERROR, "{}", player_config.error());
    return EXIT_FAILURE;
  }
  const auto path_finder = MakePathFinder(*player_config, runtime);
  auto config = MakeHostConfig(*player_config, verify_hashes);
  ApplyWindow(player_config->window, is_fullscreen_given, runtime, config);
  host::ApplyRuntimeCli(runtime, path_finder, config);
  return host::RunHost(path_finder, std::move(config),
    [&](AsyncEngine& engine, host::HostContext& context) -> void {
      RegisterModules(engine, context, launch_file, *player_config);
    });
}

} // namespace

extern "C" auto MainImpl(std::span<const char*> args) -> int
{
  auto runtime = host::RuntimeCliState {};
  auto verify_hashes = false;
  auto launch_path = std::string {};
  auto exit_code = EXIT_FAILURE;
  try {
    auto player_options = std::make_shared<Options>("Player options");
    player_options->Add(Option::WithKey("launch")
        .About("Launch file (oxygen.player-launch.schema.json)")
        .Short("l")
        .Long("launch")
        .WithValue<std::string>()
        .UserFriendlyName("file")
        .StoreTo(&launch_path)
        .Build());

    const Command::Ptr default_command
      = CommandBuilder(Command::DEFAULT)
          .WithOptions(player_options)
          .WithOptions(host::MakeRuntimeOptions(runtime,
            host::RuntimeOptionSet {
              .frames = true,
              .fps = true,
              .headless = false,
              .fullscreen = true,
              .vsync = true,
              .resolution = true,
            }))
          .WithOptions(MakeEngineOptions(verify_hashes))
          .WithOptions(host::MakeGraphicsToolingOptions(runtime))
          .WithOptions(host::MakeGraphicsAdapterOptions(runtime))
          .WithOptions(host::MakeCaptureOptions(runtime))
          .WithOptions(host::MakeAdvancedCaptureOptions(runtime), true);
    const auto cli = host::BuildCli("Oxygen.Player",
      "Plays the game content of a launch file", default_command);
    const auto context = cli->Parse(args);
    if (host::HandleMetaCommand(context, default_command)) {
      exit_code = EXIT_SUCCESS;
    } else if (launch_path.empty()) {
      LOG_F(ERROR, "CLI error: --launch <file> is required");
    } else {
      exit_code = Run(runtime, host::WasPassed(context, "fullscreen"),
        verify_hashes, player::LaunchFile(launch_path));
    }
  } catch (const host::RuntimeCliError& e) {
    LOG_F(ERROR, "CLI error: {}", e.what());
  } catch (const CmdLineArgumentsError& e) {
    LOG_F(ERROR, "CLI parse error: {}", e.what());
  } catch (const std::exception& e) {
    LOG_F(ERROR, "Unhandled exception: {}", e.what());
  }
  loguru::flush();
  loguru::shutdown();
  return exit_code;
}
