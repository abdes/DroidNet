//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <semaphore>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Control/ControlServer.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/EditorInterface/Api.h>
#include <Oxygen/EditorInterface/EditorEngineConfig.h>
#include <Oxygen/EditorInterface/EngineContext.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/BackendModule.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/RunHost.h>

namespace oxygen::engine::interop {

namespace {

  //! Lends the running engine to other threads, and has it back before the
  //! engine is released.
  class EngineLender final {
  public:
    EngineLender() = default;
    ~EngineLender() = default;

    OXYGEN_MAKE_NON_COPYABLE(EngineLender)
    OXYGEN_MAKE_NON_MOVABLE(EngineLender)

    auto Open(AsyncEngine& engine) -> void
    {
      auto lent = std::shared_ptr<AsyncEngine>(
        &engine, [this](AsyncEngine*) -> void { returned_.release(); });
      const std::scoped_lock lock(mutex_);
      engine_ = std::move(lent);
    }

    //! Lends the engine to nobody any more, and waits until all who have it
    //! have given it back.
    auto Close() -> void
    {
      {
        auto own = std::shared_ptr<AsyncEngine> {};
        const std::scoped_lock lock(mutex_);
        own.swap(engine_);
      }
      returned_.acquire();
    }

    [[nodiscard]] auto Borrow() const -> std::shared_ptr<AsyncEngine>
    {
      const std::scoped_lock lock(mutex_);
      return engine_;
    }

  private:
    mutable std::mutex mutex_;
    std::shared_ptr<AsyncEngine> engine_;
    std::binary_semaphore returned_ { 0 };
  };

} // namespace

struct EngineContext::State {
  EditorEngineConfig config;
  std::stop_source stop;
  EngineLender lender;
};

namespace {

  auto MakeModuleSetup(AsyncEngine& engine, const host::HostContext& context,
    const RendererConfig& renderer) -> ModuleSetup
  {
    auto setup = ModuleSetup {
      .graphics = context.gfx_weak,
      .renderer = renderer,
      .add = [&engine](std::unique_ptr<EngineModule> module) -> void {
        host::RegisterRequiredModule(engine, std::move(module));
      },
    };
    if (setup.renderer.upload_queue_key.empty()) {
      setup.renderer.upload_queue_key
        = context.queue_strategy.KeyFor(graphics::QueueRole::kTransfer).get();
    }
    return setup;
  }

  //! An engine without a window that draws with the graphics card, and takes
  //! commands when it is asked to.
  auto MakeHostConfig(const EditorEngineConfig& config) -> host::HostConfig
  {
    auto result = host::HostConfig {};
    result.engine = config.engine;
    result.platform = config.platform;
    result.platform.headless = true;
    result.backend = graphics::BackendType::kDirect3D12;
    if (config.remote_control) {
      result.control = control::ControlServerConfig {
        .application = config.engine.application.name,
      };
    }
    return result;
  }

} // namespace

EngineContext::EngineContext(EditorEngineConfig config)
  : state_(std::make_unique<State>())
{
  state_->config = std::move(config);
}

EngineContext::~EngineContext() = default;

auto EngineContext::AccessEngine() const -> std::shared_ptr<AsyncEngine>
{
  return state_->lender.Borrow();
}

auto CreateEngine(EditorEngineConfig config) -> std::unique_ptr<EngineContext>
{
  return std::make_unique<EngineContext>(std::move(config));
}

auto RunEngine(const std::shared_ptr<EngineContext>& ctx,
  const RegisterModules& register_modules,
  const std::function<void()>& on_started) -> void
{
  auto& state = ctx->GetState();
  AsyncEngine* running_engine = nullptr;
  auto failure = std::string {};

  auto config = MakeHostConfig(state.config);
  config.lifetime = {
    .stop = state.stop.get_token(),
    .on_started = [&] -> void {
      state.lender.Open(*running_engine);
      if (on_started) {
        on_started();
      }
    },
    .on_stopping = [&] -> void { state.lender.Close(); },
    .on_failed
    = [&](const std::string_view reason) -> void { failure = reason; },
  };

  auto path_finder = PathFinder {
    std::make_shared<const PathFinderConfig>(state.config.paths),
    std::filesystem::current_path(),
  };
  const auto exit_code
    = host::RunHost(std::move(path_finder), std::move(config),
      [&](AsyncEngine& engine, const host::HostContext& context) -> void {
        running_engine = &engine;
        if (register_modules) {
          register_modules(
            MakeModuleSetup(engine, context, state.config.renderer));
        }
      });
  if (exit_code != EXIT_SUCCESS) {
    throw std::runtime_error(failure);
  }
}

auto StopEngine(const std::shared_ptr<EngineContext>& ctx) -> void
{
  if (ctx) {
    ctx->GetState().stop.request_stop();
  }
}

auto SetTargetFps(const std::shared_ptr<EngineContext>& ctx, const uint32_t fps)
  -> void
{
  if (const auto engine = ctx ? ctx->AccessEngine() : nullptr) {
    engine->SetTargetFps(fps);
  }
}

auto SetVSyncEnabled(
  const std::shared_ptr<EngineContext>& ctx, const bool enabled) -> void
{
  if (const auto engine = ctx ? ctx->AccessEngine() : nullptr) {
    engine->SetVSyncEnabled(enabled);
  }
}

auto GetEngineConfig(const std::shared_ptr<EngineContext>& ctx) -> EngineConfig
{
  if (!ctx) {
    return EngineConfig {};
  }
  const auto engine = ctx->AccessEngine();
  return engine ? engine->GetEngineConfig() : ctx->GetState().config.engine;
}

} // namespace oxygen::engine::interop
