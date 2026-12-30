//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <cstdlib>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PlatformConfig.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/BackendModule.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/Loader/GraphicsBackendLoader.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/EventLoop.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace oxygen::engine::test {

struct EngineLoopContext {
  std::shared_ptr<Platform> platform;
  std::atomic_bool running { false };
};

} // namespace oxygen::engine::test

template <>
struct oxygen::co::EventLoopTraits<oxygen::engine::test::EngineLoopContext> {
  static auto Run(engine::test::EngineLoopContext& ctx) -> void
  {
    while (ctx.running.load()) {
      ctx.platform->Async().PollOne();
    }
  }
  static auto Stop(engine::test::EngineLoopContext& ctx) -> void
  {
    ctx.running.store(false);
  }
  static auto IsRunning(const engine::test::EngineLoopContext& ctx) -> bool
  {
    return ctx.running.load();
  }
  static auto EventLoopId(engine::test::EngineLoopContext& ctx) -> EventLoopID
  {
    return EventLoopID(&ctx);
  }
};

namespace oxygen::engine::test {

//! Runs the engine through real frames on the headless graphics backend, with
//! the input system and the modules that are added.
class HeadlessEngine {
public:
  HeadlessEngine()
  {
    loop_.platform
      = std::make_shared<Platform>(PlatformConfig { .headless = true });
    GraphicsConfig config {};
    config.headless = true;
    gfx_ = GraphicsBackendLoader::GetInstanceRelaxed().LoadBackend(
      graphics::BackendType::kHeadless, config, {});
    CHECK_F(!gfx_.expired(), "the headless graphics backend must load");
  }

  ~HeadlessEngine()
  {
    engine_.reset();
    if (const auto gfx = gfx_.lock()) {
      gfx->Stop();
    }
    GraphicsBackendLoader::GetInstanceRelaxed().UnloadBackend();
    loop_.platform->Stop();
  }

  OXYGEN_MAKE_NON_COPYABLE(HeadlessEngine)
  OXYGEN_MAKE_NON_MOVABLE(HeadlessEngine)

  //! Adds a module that the next `Run` registers after the input system.
  auto AddModule(std::unique_ptr<EngineModule> module) -> void
  {
    pending_.push_back(std::move(module));
  }

  //! Runs the engine until it has done `config.frame_count` frames. No console
  //! state of an earlier run is loaded, and none is left behind.
  auto Run(EngineConfig config,
    PathFinder path_finder = oxygen::testing::MakeTestPathFinder()) -> int
  {
    config.load_console_state = false;
    config.save_console_state = false;
    engine_ = std::make_shared<AsyncEngine>(
      loop_.platform, gfx_, std::move(path_finder), config);
    return co::Run(loop_, Main());
  }

  [[nodiscard]] auto Engine() const -> AsyncEngine& { return *engine_; }

  [[nodiscard]] auto GetPlatform() const -> Platform&
  {
    return *loop_.platform;
  }

  //! Destroys the engine, as a host does after `Run` has thrown.
  auto DestroyEngine() -> void { engine_.reset(); }

private:
  auto Main() -> co::Co<int>
  {
    OXCO_WITH_NURSERY(n)
    {
      loop_.running.store(true);
      co_await n.Start(&Platform::ActivateAsync, std::ref(*loop_.platform));
      loop_.platform->Run();
      const auto gfx = gfx_.lock();
      co_await n.Start(&Graphics::ActivateAsync, std::ref(*gfx));
      gfx->Run();
      co_await n.Start(&AsyncEngine::ActivateAsync, std::ref(*engine_));
      engine_->Run();

      Register(
        std::make_unique<InputSystem>(loop_.platform->Input().ForRead()));
      for (auto& module : pending_) {
        Register(std::move(module));
      }
      pending_.clear();

      co_await engine_->Completed();
      co_return co::kCancel;
    };
    co_return EXIT_SUCCESS;
  }

  auto Register(std::unique_ptr<EngineModule> module) -> void
  {
    const auto is_registered = engine_->RegisterModule(std::move(module));
    CHECK_F(is_registered, "a module of the test must be registered");
  }

  EngineLoopContext loop_;
  std::weak_ptr<Graphics> gfx_;
  std::shared_ptr<AsyncEngine> engine_;
  std::vector<std::unique_ptr<EngineModule>> pending_;
};

} // namespace oxygen::engine::test
