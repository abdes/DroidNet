//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <system_error>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scripting/test/Fakes/FakeScriptCompilationService.h>

namespace oxygen::scripting::test {

class FakeAsyncEngine final : public IAsyncEngine {
public:
  FakeAsyncEngine()
    : config_(MakeDefaultEngineConfig())
    , path_finder_config_(MakePathFinderConfig())
    , path_finder_(path_finder_config_, ResolveWorkingDirectory())
  {
  }

  ~FakeAsyncEngine() override = default;

  OXYGEN_MAKE_NON_COPYABLE(FakeAsyncEngine)
  OXYGEN_MAKE_NON_MOVABLE(FakeAsyncEngine)

  [[nodiscard]] auto GetAssetLoader() const noexcept
    -> observer_ptr<content::IAssetLoader> override
  {
    return asset_loader_;
  }

  //! Serves `loader` from GetAssetLoader(); null by default.
  auto SetAssetLoader(const observer_ptr<content::IAssetLoader> loader) -> void
  {
    asset_loader_ = loader;
  }

  auto GetScriptCompilationService() noexcept
    -> scripting::IScriptCompilationService& override
  {
    return compilation_service_;
  }

  [[nodiscard]] auto GetScriptCompilationService() const noexcept
    -> const scripting::IScriptCompilationService& override
  {
    return compilation_service_;
  }

  [[nodiscard]] auto GetPathFinder() const noexcept
    -> const ::oxygen::PathFinder& override
  {
    return path_finder_;
  }

  [[nodiscard]] auto GetGraphics() const noexcept
    -> std::weak_ptr<::oxygen::Graphics> override
  {
    return {};
  }

  [[nodiscard]] auto GetPlatformShared() const noexcept
    -> std::shared_ptr<::oxygen::Platform> override
  {
    return {};
  }

  [[nodiscard]] auto GetEngineConfig() const noexcept
    -> const ::oxygen::EngineConfig& override
  {
    return config_;
  }

  auto MutableConfig() noexcept -> ::oxygen::EngineConfig& { return config_; }

  auto GetConsole() noexcept -> ::oxygen::console::Console& override
  {
    return console_;
  }

  [[nodiscard]] auto GetConsole() const noexcept
    -> const ::oxygen::console::Console& override
  {
    return console_;
  }

  auto GetCommands() noexcept -> ::oxygen::commands::CommandRegistry& override
  {
    return commands_;
  }

  [[nodiscard]] auto IsRunning() const -> bool override { return running_; }

  auto Stop() -> void override { running_ = false; }

  auto Pause() -> void override { paused_ = true; }
  auto Resume() -> void override { paused_ = false; }
  [[nodiscard]] auto IsPaused() const -> bool override { return paused_; }
  auto Step(frame::Count /*frames*/) -> void override { paused_ = true; }
  [[nodiscard]] auto IsSessionRequested() const -> bool override
  {
    return false;
  }
  [[nodiscard]] auto GetPendingSteps() const -> frame::Count override
  {
    return {};
  }
  auto BeginSession() -> bool override
  {
    if (session_ != SessionState::kNone) {
      return false;
    }
    session_ = SessionState::kRunning;
    return true;
  }
  auto EndSession() -> void override { session_ = SessionState::kNone; }
  auto SetSeedOfNextGame(std::uint64_t /*seed*/) -> void override { }
  auto SetRunsAhead(bool /*runs_ahead*/) -> void override { }
  auto SetTimeScale(double /*scale*/) -> void override { }
  [[nodiscard]] auto GetSessionState() const -> SessionState override
  {
    return session_;
  }

  auto SubscribeModuleAttached(::oxygen::engine::ModuleAttachedCallback /*cb*/,
    bool /*replay_existing*/) -> ModuleSubscription override
  {
    return {};
  }

  auto SetScriptSourceChangedHandler(ScriptSourceChangedHandler handler)
    -> void override
  {
    script_source_changed_handler_ = std::move(handler);
  }

  //! Delivers a changed script source as the hot-reload watcher would.
  auto NotifyScriptSourceChanged(const std::filesystem::path& path) -> void
  {
    if (script_source_changed_handler_) {
      script_source_changed_handler_(path);
    }
  }

  [[nodiscard]] auto GetModuleByType(oxygen::TypeId type_id) const noexcept
    -> std::optional<std::reference_wrapper<engine::EngineModule>> override
  {
    const auto it = modules_.find(type_id);
    if (it != modules_.end()) {
      return it->second;
    }
    return std::nullopt;
  }

  template <typename TModule>
  auto AddModule(std::unique_ptr<TModule> module) -> void
  {
    modules_.emplace(TModule::TypeInfo(),
      std::ref(static_cast<engine::EngineModule&>(*module)));
    owned_modules_.push_back(std::move(module));
  }

  auto AddModule(engine::EngineModule& module) -> void
  {
    modules_.emplace(module.GetTypeId(), std::ref(module));
  }

  //! A module that ends is no longer found, as in the engine.
  auto RemoveModule(const engine::EngineModule& module) -> void
  {
    modules_.erase(module.GetTypeId());
  }

  auto ScriptCompilationService() noexcept -> FakeScriptCompilationService&
  {
    return compilation_service_;
  }

private:
  bool paused_ { false };
  SessionState session_ { SessionState::kNone };
  [[nodiscard]] static auto MakeDefaultEngineConfig() -> EngineConfig
  {
    EngineConfig config {};
    config.scripting.enable_hot_reload = false;
    return config;
  }

  [[nodiscard]] static auto ResolveWorkingDirectory() -> std::filesystem::path
  {
    std::error_code error;
    auto cwd = std::filesystem::current_path(error);
    if (error) {
      return ".";
    }
    return cwd;
  }

  [[nodiscard]] static auto MakePathFinderConfig()
    -> std::shared_ptr<const PathFinderConfig>
  {
    const auto cwd = ResolveWorkingDirectory();
    return PathFinderConfig::Create().WithEngineRoot(cwd).BuildShared();
  }

  EngineConfig config_ {};
  std::shared_ptr<const PathFinderConfig> path_finder_config_;
  PathFinder path_finder_;
  commands::CommandRegistry commands_;
  console::Console console_ { observer_ptr { &commands_ }, path_finder_ };
  FakeScriptCompilationService compilation_service_;
  bool running_ { true };
  observer_ptr<content::IAssetLoader> asset_loader_;
  ScriptSourceChangedHandler script_source_changed_handler_;
  std::unordered_map<oxygen::TypeId,
    std::reference_wrapper<engine::EngineModule>>
    modules_;
  std::vector<std::unique_ptr<engine::EngineModule>> owned_modules_;
};

} // namespace oxygen::scripting::test
