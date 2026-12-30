//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Engine/ModuleManager.h>
#include <Oxygen/Engine/api_export.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/OxCo/LiveObject.h>
#include <Oxygen/OxCo/Nursery.h>

namespace oxygen::content {
class IAssetLoader;
class AssetLoader;
}

namespace oxygen::engine {
class EngineModule;
class TimeManager;
namespace internal {
  class TickSequence;
} // namespace internal
} // namespace oxygen::engine
namespace oxygen::scripting {
class IScriptCompilationService;
class ScriptCompilationService;
class ScriptHotReloadService;
} // namespace oxygen::scripting

namespace oxygen {
namespace time {
  class SimulationClock;
  class PresentationClock;
  class NetworkClock;
  class AuditClock;
  class PhysicalClock;
} // namespace time

class Platform;
class Graphics;

//! Async engine simulator orchestrating frame phases.
class AsyncEngine final : public co::LiveObject,
                          public Composition,
                          public IAsyncEngine {
  OXYGEN_TYPED(AsyncEngine)
public:
  OXGN_NGIN_API AsyncEngine(std::shared_ptr<Platform> platform,
    std::weak_ptr<Graphics> graphics, PathFinder path_finder,
    EngineConfig config = {},
    const console::ConsoleStartupPlan& startup_plan = {}) noexcept;

  OXGN_NGIN_API ~AsyncEngine() override;

  OXYGEN_MAKE_NON_COPYABLE(AsyncEngine)
  OXYGEN_MAKE_NON_MOVABLE(AsyncEngine)

  OXGN_NGIN_NDAPI auto ActivateAsync(co::TaskStarted<> started)
    -> co::Co<> override;

  //! Starts internal coroutine frame loop (returns immediately).
  OXGN_NGIN_API auto Run() -> void override;

  [[nodiscard]] auto IsRunning() const -> bool override
  {
    return nursery_ != nullptr;
  }

  OXGN_NGIN_API auto Stop() -> void override;

  OXGN_NGIN_API auto Pause() -> void override;
  OXGN_NGIN_API auto Resume() -> void override;
  OXGN_NGIN_NDAPI auto IsPaused() const -> bool override;
  OXGN_NGIN_API auto Step(frame::Count frames) -> void override;
  OXGN_NGIN_NDAPI auto GetPendingSteps() const -> frame::Count override;
  OXGN_NGIN_NDAPI auto BeginSession() -> bool override;
  OXGN_NGIN_API auto EndSession() -> void override;
  OXGN_NGIN_NDAPI auto IsSessionRequested() const -> bool override;
  OXGN_NGIN_NDAPI auto GetSessionState() const -> SessionState override;
  OXGN_NGIN_API auto SetSeedOfNextGame(std::uint64_t seed) -> void override;
  OXGN_NGIN_API auto SetRunsAhead(bool runs_ahead) -> void override;
  OXGN_NGIN_API auto SetTimeScale(double scale) -> void override;

  //! Completion event that becomes triggered after the simulator finishes
  //! running the requested number of frames. Can be awaited or polled.
  //! Example:
  //!   if(sim.Completed()) { /* already finished */ }
  //!   co_await sim.Completed(); // suspend until finished (if not yet)
  [[nodiscard]] auto Completed() noexcept -> auto& { return completed_; }
  [[nodiscard]] auto Completed() const noexcept
  {
    return completed_.Triggered();
  }

  [[nodiscard]] auto GetGraphics() noexcept -> std::weak_ptr<Graphics>
  {
    return gfx_weak_;
  }

  [[nodiscard]] auto GetGraphics() const noexcept
    -> std::weak_ptr<Graphics> override
  {
    return gfx_weak_;
  }

  [[nodiscard]] auto GetPlatform() noexcept -> Platform&
  {
    return *platform_; // Guaranteed non-null
  }

  [[nodiscard]] auto GetPlatform() const noexcept -> const Platform&
  {
    return *platform_; // Guaranteed non-null
  }

  [[nodiscard]] auto GetPlatformShared() const noexcept
    -> std::shared_ptr<::oxygen::Platform> override
  {
    return platform_;
  }

  // Register a module (takes ownership). Modules are sorted by priority.
  OXGN_NGIN_API auto RegisterModule(
    std::unique_ptr<engine::EngineModule> module) noexcept -> bool;

  // Optional: unregister by name. Returns true if removed.
  OXGN_NGIN_API auto UnregisterModule(std::string_view name) noexcept -> void;

  // Lookup a module by name (delegates to ModuleManager)
  OXGN_NGIN_NDAPI auto GetModule(std::string_view name) const noexcept
    -> std::optional<std::reference_wrapper<engine::EngineModule>>
  {
    if (!module_manager_) {
      return std::nullopt;
    }
    return module_manager_->GetModule(name);
  }

  // Typed lookup by module class T
  template <IsTyped T>
  [[nodiscard]] auto GetModule() const noexcept
    -> std::optional<std::reference_wrapper<T>>
  {
    if (!module_manager_) {
      return std::nullopt;
    }
    return module_manager_->GetModule<T>();
  }

  // Expose subscription API to consumers via AsyncEngine as a thin forwarder
  // so modules and external services can subscribe for future attachments.
  // This returns ModuleManager::Subscription which is an RAII move-only handle.
  using ModuleSubscription = ::oxygen::engine::ModuleManager::Subscription;

  OXGN_NGIN_API auto SubscribeModuleAttached(
    ::oxygen::engine::ModuleAttachedCallback cb, bool replay_existing)
    -> ModuleSubscription override;

  OXGN_NGIN_API auto SetScriptSourceChangedHandler(
    ScriptSourceChangedHandler handler) -> void override;

  //! Get current engine configuration
  OXGN_NGIN_NDAPI auto GetEngineConfig() const noexcept
    -> const EngineConfig& override;

  [[nodiscard]] auto GetPathFinder() const noexcept
    -> const PathFinder& override
  {
    return path_finder_;
  }

  //! Access the optional AssetLoader service created during initialization.
  OXGN_NGIN_NDAPI auto GetAssetLoader() const noexcept
    -> observer_ptr<content::IAssetLoader> override;
  OXGN_NGIN_NDAPI auto GetScriptCompilationService() noexcept
    -> scripting::IScriptCompilationService& override;
  OXGN_NGIN_NDAPI auto GetScriptCompilationService() const noexcept
    -> const scripting::IScriptCompilationService& override;
  OXGN_NGIN_NDAPI auto GetHotReloadService() noexcept
    -> observer_ptr<scripting::ScriptHotReloadService>;

  //! Request a frame rate through the `ngin.target_fps` console variable; the
  //! engine applies it at the next frame start. 0 is no limit, and more than
  //! 240 counts as 240. Thread-safety is the responsibility of the caller.
  OXGN_NGIN_API auto SetTargetFps(uint32_t fps) noexcept -> void;

  //! Request graphics vsync on or off through the `gfx.vsync` console
  //! variable; the engine thread applies it at the next frame start.
  OXGN_NGIN_API auto SetVSyncEnabled(bool enabled) noexcept -> void;

  // Clock accessors
  OXGN_NGIN_NDAPI auto GetPhysicalClock() const noexcept
    -> const time::PhysicalClock&;

  OXGN_NGIN_NDAPI auto GetSimulationClock() const noexcept
    -> const time::SimulationClock&;
  OXGN_NGIN_NDAPI auto GetSimulationClock() noexcept -> time::SimulationClock&;
  OXGN_NGIN_NDAPI auto GetPresentationClock() const noexcept
    -> const time::PresentationClock&;
  OXGN_NGIN_NDAPI auto GetPresentationClock() noexcept
    -> time::PresentationClock&;
  OXGN_NGIN_NDAPI auto GetNetworkClock() const noexcept
    -> const time::NetworkClock&;
  OXGN_NGIN_NDAPI auto GetNetworkClock() noexcept -> time::NetworkClock&;
  OXGN_NGIN_NDAPI auto GetAuditClock() const noexcept
    -> const time::AuditClock&;
  OXGN_NGIN_NDAPI auto GetAuditClock() noexcept -> time::AuditClock&;
  OXGN_NGIN_NDAPI auto GetConsole() noexcept -> console::Console& override;
  OXGN_NGIN_NDAPI auto GetConsole() const noexcept
    -> const console::Console& override;
  OXGN_NGIN_NDAPI auto GetCommands() noexcept
    -> commands::CommandRegistry& override;

  OXGN_NGIN_NDAPI auto GetModuleByType(TypeId type_id) const noexcept
    -> std::optional<std::reference_wrapper<engine::EngineModule>> override;

private:
  auto Shutdown() -> co::Co<>;

  // Ordered phases (Category A) - now with module integration
  auto PhaseFrameStart(observer_ptr<engine::FrameContext> context) -> co::Co<>;
  auto PhaseInput(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // async (simulated work)
  auto PhaseNetworkReconciliation(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // network packet application & reconciliation
  //! A tick begins: it gets its number and its seed.
  auto PhaseRandomSeedManagement(observer_ptr<engine::FrameContext> context)
    -> void;
  //! Adds the time of each phase to that of the ticks before it.
  using StageTimings
    = decltype(engine::FrameContext::FrameTiming::stage_timings);
  //! Runs the ticks that are due in this frame.
  auto RunTicks(observer_ptr<engine::FrameContext> context,
    StageTimings& stage_timings) -> co::Co<>;
  //! Runs one tick. There is no other way to run one.
  /*!
   It begins and ends with a finished world: the place of each node, its place
   in the world and its body agree, and all who watch the scene know of it.
  */
  auto RunTicksAhead(observer_ptr<engine::FrameContext> context,
    StageTimings& stage_timings) -> co::Co<>;
  auto RunTick(observer_ptr<engine::FrameContext> context,
    StageTimings& stage_timings) -> co::Co<>;
  auto PhaseGameplay(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // async (simulated work)
  auto PhaseSceneMutation(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // async (simulated work) - B2 barrier
  auto PhaseTransforms(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // async (simulated work)
  auto PhasePublishViews(observer_ptr<engine::FrameContext> context)
    -> co::Co<>;

  // Synchronous snapshot: modules run OnSnapshot first; engine publishes last
  auto PhaseSnapshot(observer_ptr<engine::FrameContext> context)
    -> co::Co<const engine::UnifiedSnapshot&>;

  auto ParallelTasks(observer_ptr<engine::FrameContext> context,
    const engine::UnifiedSnapshot& snapshot) -> co::Co<>;
  auto PhasePostParallel(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // async (simulated work)

  auto PhaseGuiUpdate(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // async UI processing

  auto PhasePreRender(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // async (simulated work)

  auto PhaseRender(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // async (simulated work)

  auto PhaseCompositing(observer_ptr<engine::FrameContext> context)
    -> co::Co<>; // async (simulated work)

  auto PhasePresent(observer_ptr<engine::FrameContext> context)
    -> void; // synchronous presentation

  // Poll futures from async jobs (Assets, PSOs, BLAS, LightMaps)
  auto PhaseAsyncPoll(observer_ptr<engine::FrameContext> context) -> void;

  auto PhaseBudgetAdapt(observer_ptr<engine::FrameContext> context) const
    -> void;

  auto PhaseFrameEnd(observer_ptr<engine::FrameContext> context) -> co::Co<>;

  // Detached services (Category D)
  auto InitializeDetachedServices() -> void;
  auto InitializeConsoleRuntime(const console::ConsoleStartupPlan& startup_plan)
    -> void;
  auto RegisterEngineConsoleBindings() -> void;
  auto RegisterServiceConsoleBindings() -> void;
  auto LoadPersistedConsoleCVars() -> void;
  auto SavePersistedConsoleCVars() -> void;
  auto LoadPersistedConsoleHistory() -> void;
  auto SavePersistedConsoleHistory() const -> void;
  auto ApplyEngineOwnedConsoleCVars() -> void;
  auto ApplyAllConsoleCVars() -> void;
  auto ApplyConsoleStateAtFrameStart(observer_ptr<engine::FrameContext> context)
    -> void;

  //! Applies pause, step and session requests; true when this frame is a
  //! frame step.
  auto ApplyRunStateRequests() -> bool;

  // auto SimulateWork(std::chrono::microseconds cost) const
  //   -> co::Co<>; // yields via thread pool
  // auto SimulateWork(std::string name, std::chrono::microseconds cost) const
  //   -> co::Co<>; // named task (thread pool)
  // auto SimulateWorkOrdered(std::chrono::microseconds cost) const
  //   -> co::Co<>; // runs inline (Category A)

  //! Internal coroutine performing the per-frame sequence and yielding.
  auto FrameLoop() -> co::Co<>;

  //! Whether there is another frame to run; false once the requested number of
  //! frames has run.
  [[nodiscard]] auto HasNextFrame() const -> bool;
  //! Advances the frame number and slot to the next frame.
  auto NextFrame() -> void;

  // Professional timing system integration
  auto UpdateFrameTiming(observer_ptr<engine::FrameContext> context) -> void;

  // void SetRenderGraphBuilder(observer_ptr<engine::FrameContext> context);
  // void ClearRenderGraphBuilder(observer_ptr<engine::FrameContext> context);

  // std::unique_ptr<RenderGraphBuilder> render_graph_builder_;
  // std::vector<SyntheticTaskSpec> parallel_specs_ {};
  // std::vector<ParallelResult> parallel_results_ {};
  // std::mutex parallel_results_mutex_;
  // std::vector<AsyncJobState> async_jobs_ {};

  std::atomic_bool shutdown_requested_ { false };
  EngineConfig config_; // Engine configuration
  co::Nursery* nursery_ { nullptr };
  frame::SequenceNumber frame_number_ { 0 };
  frame::Slot frame_slot_ { 0 };

  std::unique_ptr<engine::internal::TickSequence> ticks_;
  //! Whether ticks do not wait for the time.
  bool runs_ahead_ { false };

  engine::FrameSnapshot snapshot_ {};
  // Persistent across frames for stable view IDs
  engine::FrameContext frame_context_;

  std::shared_ptr<Platform> platform_;
  std::weak_ptr<Graphics> gfx_weak_;
  commands::CommandRegistry commands_;
  PathFinder path_finder_;
  console::Console console_;

  // Module management system
  std::unique_ptr<engine::ModuleManager> module_manager_;

  std::unique_ptr<content::AssetLoader> asset_loader_;
  std::unique_ptr<scripting::ScriptHotReloadService> hot_reload_service_;
  ScriptSourceChangedHandler script_source_changed_handler_;
  std::shared_ptr<scripting::ScriptCompilationService>
    script_compilation_service_;

  // Time system integration
  time::PhysicalTime frame_start_ts_;
  time::PhysicalTime next_frame_deadline_;
  engine::TimeManager* time_manager_ { nullptr }; // Owned by Composition

  // Signals completion when FrameLoop exits.
  co::Event completed_;

  // Pause, step and session requests, written from any thread and taken at
  // frame start.
  struct RunStateRequests {
    std::optional<bool> pause;
    frame::Count step_frames { 0U };
    bool cancel_steps { false };
    bool begin_session { false };
    bool end_session { false };
  };
  mutable std::mutex run_state_mutex_;
  RunStateRequests run_state_requests_;

  // Applied run state. The atomics are read from any thread.
  std::atomic_bool paused_ { false };
  std::atomic<SessionState> session_state_ { SessionState::kNone };
  bool session_active_ { false };
  std::atomic<frame::Count> steps_remaining_ { frame::Count { 0U } };
};

} // namespace oxygen
