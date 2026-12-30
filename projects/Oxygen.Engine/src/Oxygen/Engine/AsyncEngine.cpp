//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/EnumIndexedArray.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/StartupPlan.h>
#include <Oxygen/Content/AssetLoader.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Core/Time/PhysicalClock.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/Schema/Generated.Units.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Engine/Internal/TickSequence.h>
#include <Oxygen/Engine/ModuleEvent.h>
#include <Oxygen/Engine/ModuleManager.h>
#include <Oxygen/Engine/Scripting/ScriptCompilationService.h>
#include <Oxygen/Engine/Scripting/ScriptHotReloadService.h>
#include <Oxygen/Engine/TimeManager.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/ThreadPool.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Scene/Scene.h>

namespace oxygen::engine::internal {
struct EngineTagFactory {
  static auto Get() noexcept -> EngineTag { return EngineTag {}; }
};
} // namespace oxygen::engine::internal

using namespace std::chrono_literals;
using std::chrono::duration_cast;
using std::chrono::microseconds;
using std::chrono::nanoseconds;
namespace t = oxygen::time;

namespace oxygen {

using core::PhaseId;
using engine::EngineModule;
using engine::FrameContext;
using engine::InputSystem;
using engine::ModuleAttachedCallback;
using engine::ModuleManager;
using engine::ModuleTimingData;
using engine::TimeManager;
using engine::UnifiedSnapshot;
using engine::internal::EngineTagFactory;

// For convenience in timing configuration access
using TimingConfig = TimingConfig;

namespace {
  using oxygen::commands::CommandContext;
  using oxygen::commands::CommandDefinition;
  using oxygen::commands::CommandFlags;
  using oxygen::commands::CommandResult;
  using oxygen::commands::CommandSource;
  using oxygen::commands::ExecutionStatus;
  using oxygen::console::ArchiveSaveMode;
  using oxygen::console::CVarDefinition;
  using oxygen::console::CVarFlags;
  using oxygen::console::CVarRegistrationOptions;
  using oxygen::console::CVarValueOrigin;

  constexpr std::string_view kCVarEngineTargetFps = "ngin.target_fps";
  constexpr std::string_view kCVarEngineGameSeed = "ngin.game_seed";
  constexpr std::string_view kCVarGraphicsVsync = "gfx.vsync";
  constexpr std::string_view kCVarEngineScriptingHotReloadEnabled
    = "ngin.scripting.hot_reload";
  constexpr std::string_view kCVarEngineScriptingHotReloadPollIntervalMs
    = "ngin.scripting.poll_interval_ms";

  auto MakeConfigFileContext() -> CommandContext
  {
    return CommandContext {
      .source = CommandSource::kConfigFile,
      .shipping_build = false,
    };
  }

  //! Tells all who watch the scene what a phase has changed, before the next
  //! one begins.
  auto TellOfChanges(const FrameContext& context) -> void
  {
    if (const auto scene = context.GetScene(); scene != nullptr) {
      scene->SyncObservers();
    }
  }

  //! Shows a phase to the profilers, and records how long it took when it goes
  //! out of scope.
  class PhaseTimer {
  public:
    using StageTimings
      = EnumIndexedArray<core::PhaseId, std::chrono::microseconds>;

    PhaseTimer(StageTimings& stage_timings, core::PhaseId phase,
      const time::PhysicalClock& clock)
      : stage_timings_(&stage_timings)
      , phase_(phase)
      , clock_(&clock)
      , profile_scope_(fmt::format("Engine.{}", core::detail::PhaseName(phase)))
      , start_(clock.Now())
    {
    }

    ~PhaseTimer()
    {
      // A phase of the tick can have several turns in a frame.
      (*stage_timings_)[phase_]
        += duration_cast<microseconds>(clock_->Since(start_).get());
    }

    OXYGEN_MAKE_NON_COPYABLE(PhaseTimer)
    OXYGEN_MAKE_NON_MOVABLE(PhaseTimer)

  private:
    observer_ptr<StageTimings> stage_timings_;
    core::PhaseId phase_;
    observer_ptr<const time::PhysicalClock> clock_;
    profiling::CpuProfileScope profile_scope_;
    time::PhysicalTime start_;
  };
} // namespace

// The engine cannot run without its services and console; a failure while
// building them leaves nothing to recover, so it terminates.
// NOLINTNEXTLINE(bugprone-exception-escape)
AsyncEngine::AsyncEngine(std::shared_ptr<Platform> platform,
  std::weak_ptr<Graphics> graphics, PathFinder path_finder, EngineConfig config,
  const console::ConsoleStartupPlan& startup_plan) noexcept
  : config_(std::move(config))
  , ticks_(std::make_unique<engine::internal::TickSequence>())
  , platform_(std::move(platform))
  , gfx_weak_(std::move(graphics))
  , path_finder_(std::move(path_finder))
  , console_(observer_ptr { &commands_ }, path_finder_)
  , module_manager_(std::make_unique<ModuleManager>(observer_ptr { this }))
{
  CHECK_F(platform_ != nullptr);
  CHECK_F(!gfx_weak_.expired());
  CHECK_F(
    platform_->HasThreads(), "Platform must be configured with a thread pool");

  // Initialize time manager as a component of this Composition
  {
    TimeManager::Config tm_cfg {
      .timing = config_.timing,
      .default_time_scale = 1.0,
      .start_paused = false,
      .animation_scale = 1.0,
      .network_smoothing_factor = 0.1,
    };
    time_manager_ = &AddComponent<TimeManager>(GetPhysicalClock(), tm_cfg);
  }

  InitializeConsoleRuntime(startup_plan);
  InitializeDetachedServices();
  RegisterServiceConsoleBindings();
  LoadPersistedConsoleHistory();
  ApplyAllConsoleCVars();

  LOG_F(INFO, "AsyncEngine created");
}

// An exception that ends the loop skips `Shutdown`. The modules leave first
// here too, because they still use the services when they do.
AsyncEngine::~AsyncEngine() { module_manager_.reset(); }

auto AsyncEngine::ActivateAsync(co::TaskStarted<> started) -> co::Co<>
{
  return OpenNursery(nursery_, std::move(started));
}

auto AsyncEngine::Run() -> void
{
  if (!module_manager_) {
    throw std::logic_error(
      "FrameLoop ended already. Engine needs to be re-created.");
  }
  // TODO: Register engine own modules

  CHECK_NOTNULL_F(
    nursery_, "Nursery must be opened via ActivateAsync before Run");

  nursery_->Start([this] -> co::Co<> {
    // Ensure AssetLoader is activated (its own nursery opened) before the
    // frame loop starts so other subsystems can rely on it.
    if (asset_loader_) {
      co_await nursery_->Start(
        &oxygen::content::AssetLoader::ActivateAsync, asset_loader_.get());
      asset_loader_->Run();
    }
    co_await nursery_->Start(
      &scripting::ScriptCompilationService::ActivateAsync,
      script_compilation_service_.get());
    script_compilation_service_->Run();

    if (hot_reload_service_) {
      co_await nursery_->Start(
        &scripting::ScriptHotReloadService::ActivateAsync,
        hot_reload_service_.get());
      hot_reload_service_->Run();
    }

    co_await FrameLoop();
    co_await Shutdown();

    // Signal completion once the frame loop has finished executing.
    completed_.Trigger();
    LOG_F(INFO, "Engine completed after {} frames", frame_number_);
  });
}

auto AsyncEngine::Shutdown() -> co::Co<>
{
  // Shutdown lifetime contract:
  // FrameContext only stores a non-owning scene pointer. Clear it before
  // module teardown to prevent any late phase/module code from observing a
  // dangling scene after DemoShell clears ownership.
  {
    frame_context_.SetCurrentPhase(
      PhaseId::kFrameStart, EngineTagFactory::Get());
    frame_context_.SetScene(observer_ptr<scene::Scene> {});
  }

  // Drain outstanding GPU work and process any pending deferred releases
  // registered during normal frame processing before we start shutting down
  // modules. This ensures modules' destructors won't final-release resources
  // while the GPU still has in-flight references.
  if (!gfx_weak_.expired()) {
    if (auto gfx = gfx_weak_.lock()) {
      try {
        LOG_F(INFO,
          "pre-shutdown flush: draining GPU and "
          "processing pending deferred releases");
        gfx->Flush();
      } catch (const std::exception& e) {
        LOG_F(WARNING, "pre-shutdown Graphics::Flush() threw: {}", e.what());
      } catch (...) {
        LOG_F(
          WARNING, "pre-shutdown Graphics::Flush() threw unknown exception");
      }
    }
  }

  // This will shut down all modules synchronously (reverse order).
  // Move first so any re-entrant or late calls to AsyncEngine::GetModule()
  // observe a null module_manager_ during teardown.
  auto module_manager = std::move(module_manager_);
  module_manager.reset();

  // After modules have had an opportunity to perform shutdown work (which may
  // include queue submissions or deferred-release registrations), ensure the
  // Graphics backend is flushed so all GPU work is completed and the
  // DeferredReclaimer has a chance to process its pending actions. Failing to
  // flush here can lead to final-release of device objects that are still in
  // use by the GPU which causes validation errors or crashes.
  // After modules' OnShutdown() has run and destructors may have scheduled
  // additional deferred releases, flush again to ensure the DeferredReclaimer
  // processes those actions before we shutdown the platform.
  if (!gfx_weak_.expired()) {
    if (auto gfx = gfx_weak_.lock()) {
      try {
        LOG_F(INFO,
          "post-shutdown flush: processing deferred "
          "releases registered during module shutdown");
        gfx->Flush();
      } catch (const std::exception& e) {
        LOG_F(WARNING, "post-shutdown Graphics::Flush() threw: {}", e.what());
      } catch (...) {
        LOG_F(
          WARNING, "post-shutdown Graphics::Flush() threw unknown exception");
      }
    }
  }

  script_compilation_service_->Stop();
  script_compilation_service_.reset();

  // Now shutdown the platform event pump so modules are able to perform
  // any required cleanup while platform objects are still alive.
  SavePersistedConsoleCVars();
  SavePersistedConsoleHistory();
  co_await platform_->Shutdown();
}

auto AsyncEngine::Stop() -> void { shutdown_requested_ = true; }

auto AsyncEngine::Pause() -> void
{
  std::scoped_lock lock(run_state_mutex_);
  run_state_requests_.pause = true;
}

auto AsyncEngine::Resume() -> void
{
  std::scoped_lock lock(run_state_mutex_);
  run_state_requests_.pause = false;
  run_state_requests_.step_frames = frame::Count { 0U };
  run_state_requests_.cancel_steps = true;
}

auto AsyncEngine::IsPaused() const -> bool { return paused_.load(); }

auto AsyncEngine::Step(const frame::Count frames) -> void
{
  std::scoped_lock lock(run_state_mutex_);
  run_state_requests_.pause = true;
  run_state_requests_.step_frames += frames;
}

auto AsyncEngine::GetPendingSteps() const -> frame::Count
{
  std::scoped_lock lock(run_state_mutex_);
  // A cancel or session change waiting to apply drops the applied steps.
  const bool dropped = run_state_requests_.cancel_steps
    || run_state_requests_.end_session || run_state_requests_.begin_session;
  const auto applied = dropped ? frame::Count { 0U } : steps_remaining_.load();
  return applied + run_state_requests_.step_frames;
}

auto AsyncEngine::BeginSession() -> bool
{
  std::scoped_lock lock(run_state_mutex_);
  if (session_state_.load() != SessionState::kNone
    || run_state_requests_.begin_session) {
    return false;
  }
  run_state_requests_.begin_session = true;
  return true;
}

auto AsyncEngine::EndSession() -> void
{
  std::scoped_lock lock(run_state_mutex_);
  // Ending before a requested session began withdraws the request.
  run_state_requests_.begin_session = false;
  run_state_requests_.end_session = true;
}

auto AsyncEngine::IsSessionRequested() const -> bool
{
  std::scoped_lock lock(run_state_mutex_);
  return run_state_requests_.begin_session;
}

auto AsyncEngine::SetSeedOfNextGame(const std::uint64_t seed) -> void
{
  ticks_->SetSeedOfNextGame(seed);
}

auto AsyncEngine::SetRunsAhead(const bool runs_ahead) -> void
{
  runs_ahead_ = runs_ahead;
}

auto AsyncEngine::SetTimeScale(const double scale) -> void
{
  time_manager_->GetSimulationClock().SetTimeScale(scale);
}

auto AsyncEngine::GetSessionState() const -> SessionState
{
  return session_state_.load();
}

auto AsyncEngine::ApplyRunStateRequests() -> bool
{
  RunStateRequests requests {};
  {
    std::scoped_lock lock(run_state_mutex_);
    requests = std::exchange(run_state_requests_, {});
  }
  if (time_manager_ == nullptr) {
    return false;
  }
  auto& clock = time_manager_->GetSimulationClock();
  const auto self = observer_ptr<IAsyncEngine> { this };

  // Session transitions come first, so a frame never mixes session states.
  if (requests.end_session && session_active_) {
    module_manager_->EndSession(self);
    session_active_ = false;
    runs_ahead_ = false;
    steps_remaining_.store(frame::Count { 0U });
    clock.Reset();
    LOG_F(INFO, "Play session ended (frame {})", frame_number_);
  }
  if (requests.begin_session && !session_active_) {
    clock.Reset();
    steps_remaining_.store(frame::Count { 0U });
    session_active_ = module_manager_->BeginSession(self);
    LOG_F(INFO, "Play session {} (frame {})",
      session_active_ ? "began" : "refused", frame_number_);
  }

  // The clock's pause flag changes only on a request, so code that pauses the
  // clock directly keeps working.
  if (requests.cancel_steps) {
    steps_remaining_.store(frame::Count { 0U });
  }
  if (requests.pause.has_value()) {
    clock.SetPaused(*requests.pause);
  }
  // Only this thread writes the steps that remain.
  auto steps_remaining = steps_remaining_.load() + requests.step_frames;

  const bool paused = clock.IsPaused();
  const bool step_frame = paused && steps_remaining > frame::Count { 0U };
  if (step_frame) {
    steps_remaining -= frame::Count { 1U };
  }
  steps_remaining_.store(steps_remaining);
  paused_.store(paused);
  if (!session_active_) {
    session_state_.store(SessionState::kNone);
  } else {
    session_state_.store(
      paused ? SessionState::kPaused : SessionState::kRunning);
  }
  return step_frame;
}

// Register a module (takes ownership). Modules are sorted by priority.
auto AsyncEngine::RegisterModule(std::unique_ptr<EngineModule> module) noexcept
  -> bool
{
  if (!module_manager_) {
    return false;
  }
  return module_manager_->RegisterModule(std::move(module));
}

// Optional: unregister by name. Returns true if removed.
auto AsyncEngine::UnregisterModule(std::string_view name) noexcept -> void
{
  if (!module_manager_) {
    return;
  }
  module_manager_->UnregisterModule(name);
}

auto AsyncEngine::SubscribeModuleAttached(
  ModuleAttachedCallback cb, const bool replay_existing) -> ModuleSubscription
{
  if (!module_manager_) {
    return {};
  }
  return module_manager_->SubscribeModuleAttached(
    std::move(cb), replay_existing);
}

auto AsyncEngine::SetScriptSourceChangedHandler(
  ScriptSourceChangedHandler handler) -> void
{
  script_source_changed_handler_ = std::move(handler);
}

auto AsyncEngine::GetEngineConfig() const noexcept -> const EngineConfig&
{
  return config_;
}

auto AsyncEngine::GetAssetLoader() const noexcept
  -> observer_ptr<content::IAssetLoader>
{
  return observer_ptr { asset_loader_.get() };
}

auto AsyncEngine::GetScriptCompilationService() noexcept
  -> scripting::IScriptCompilationService&
{
  return *script_compilation_service_;
}

auto AsyncEngine::GetScriptCompilationService() const noexcept
  -> const scripting::IScriptCompilationService&
{
  return *script_compilation_service_;
}

auto AsyncEngine::GetHotReloadService() noexcept
  -> observer_ptr<scripting::ScriptHotReloadService>
{
  return observer_ptr { hot_reload_service_.get() };
}

auto AsyncEngine::GetModuleByType(const TypeId type_id) const noexcept
  -> std::optional<std::reference_wrapper<engine::EngineModule>>
{
  if (!module_manager_) {
    return std::nullopt;
  }

  for (auto& module : module_manager_->GetModules()) {
    if (module.GetTypeId() == type_id) {
      return std::ref(module);
    }
  }

  return std::nullopt;
}

auto AsyncEngine::SetTargetFps(uint32_t fps) noexcept -> void
{
  fps = (std::min)(fps, EngineConfig::kMaxTargetFps);

  const auto fps_text = std::to_string(fps);
  const auto result = console_.SetCVarFromText(
    {
      .name = kCVarEngineTargetFps,
      .text = fps_text,
    },
    { .source = commands::CommandSource::kAutomation });
  if (result.status != ExecutionStatus::kOk) {
    DLOG_F(WARNING, "Failed to update {} CVar from SetTargetFps({}): {}",
      kCVarEngineTargetFps, fps, result.error);
  }
}

auto AsyncEngine::SetVSyncEnabled(const bool enabled) noexcept -> void
{
  const auto result = console_.SetCVarFromText(
    {
      .name = kCVarGraphicsVsync,
      .text = enabled ? "true" : "false",
    },
    { .source = commands::CommandSource::kAutomation });
  if (result.status != ExecutionStatus::kOk) {
    DLOG_F(WARNING, "Failed to update {} CVar from SetVSyncEnabled({}): {}",
      kCVarGraphicsVsync, enabled, result.error);
  }
}

auto AsyncEngine::GetConsole() noexcept -> console::Console&
{
  return console_;
}

auto AsyncEngine::GetConsole() const noexcept -> const console::Console&
{
  return console_;
}

auto AsyncEngine::GetCommands() noexcept -> commands::CommandRegistry&
{
  return commands_;
}

auto AsyncEngine::HasNextFrame() const -> bool
{
  const auto last_frame
    = frame::SequenceNumber { 0U } + frame::Count { config_.frame_count };
  return config_.frame_count == 0U || frame_number_ < last_frame;
}

auto AsyncEngine::NextFrame() -> void
{
  ++frame_number_;
  const auto frames_before = frame_number_ - frame::kFirstSequenceNumber;
  frame_slot_ = frame::Slot { static_cast<frame::Slot::UnderlyingType>(
    frames_before.get() % frame::kFramesInFlight.get()) };
}

auto AsyncEngine::FrameLoop() -> co::Co<>
{
  LOG_F(INFO, "Starting frame loop for {} frames (target_fps={})",
    config_.frame_count, config_.target_fps);

  frame_number_ = frame::SequenceNumber { 0 };
  frame_slot_ = frame::Slot { 0 };
  // Initialize pacing deadline to now() to start immediately
  next_frame_deadline_ = GetPhysicalClock().Now();

  while (true) {
    if (shutdown_requested_) {
      LOG_F(INFO, "Shutdown requested, stopping frame loop...");
      break;
    }
    // Check for termination requests
    // Engine termination should be driven explicitly by the platform's
    // OnTerminate() signal (e.g. Ctrl-C or higher-level termination). Do
    // NOT automatically stop the engine on LastWindowClosed: top-level
    // application code (main_impl) is responsible for reacting to window
    // lifecycle events and initiating an orderly shutdown via Stop(). This
    // avoids duplicate/overlapping shutdown paths.
    if (platform_->Async().OnTerminate().Triggered()) {
      LOG_F(INFO, "Termination requested, stopping frame loop...");
      break;
    }

    if (!HasNextFrame()) {
      break;
    }
    NextFrame();

    LOG_SCOPE_F(1, "Frame {}", frame_number_.get());
    profiling::MarkFrame();

    // Use persistent frame context (views persist across frames with stable
    // IDs)
    auto context = observer_ptr { &frame_context_ };
    // Collect per-phase timings for the current frame in a working buffer.
    // Publish to FrameContext only once the frame is fully complete.
    PhaseTimer::StageTimings working_stage_timings {};
    for (const auto phase : enum_as_index<core::PhaseId>) {
      working_stage_timings.at(phase) = std::chrono::microseconds(0);
    }

    // Fence polling, epoch advance, deferred destruction retirement
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kFrameStart, GetPhysicalClock());
      co_await PhaseFrameStart(context);
    }

    // B0: Input snapshot
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kInput, GetPhysicalClock());
      co_await PhaseInput(context);
    }
    // Network packet application & reconciliation
    {
      PhaseTimer timer(working_stage_timings,
        core::PhaseId::kNetworkReconciliation, GetPhysicalClock());
      co_await PhaseNetworkReconciliation(context);
    }
    // The ticks that are due: none, one or several
    co_await RunTicks(context, working_stage_timings);
    // Variable gameplay logic
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kGameplay, GetPhysicalClock());
      co_await PhaseGameplay(context);
    }
    // B2: Structural mutations
    {
      PhaseTimer timer(working_stage_timings, core::PhaseId::kSceneMutation,
        GetPhysicalClock());
      co_await PhaseSceneMutation(context);
    }
    // Transform propagation
    {
      PhaseTimer timer(working_stage_timings,
        core::PhaseId::kTransformPropagation, GetPhysicalClock());
      co_await PhaseTransforms(context);
    }
    // Publish view registrations after transforms and before snapshot.
    {
      PhaseTimer timer(working_stage_timings, core::PhaseId::kPublishViews,
        GetPhysicalClock());
      co_await PhasePublishViews(context);
    }

    // Immutable snapshot build (B4)
    const UnifiedSnapshot* snapshot_ptr = nullptr;
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kSnapshot, GetPhysicalClock());
      snapshot_ptr = &co_await PhaseSnapshot(context);
    }
    const auto& snapshot = *snapshot_ptr;

    // Launch and join Category B barriered parallel tasks (B4 upon completion).
    {
      PhaseTimer timer(working_stage_timings, core::PhaseId::kParallelTasks,
        GetPhysicalClock());
      co_await ParallelTasks(context, snapshot);
    }
    // Serial post-parallel integration (Category A resumes after B4)
    {
      PhaseTimer timer(working_stage_timings, core::PhaseId::kPostParallel,
        GetPhysicalClock());
      co_await PhasePostParallel(context);
    }

    // UI update phase: process UI systems, generate rendering artifacts
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kGuiUpdate, GetPhysicalClock());
      co_await PhaseGuiUpdate(context);
    }

    // Frame multi-view rendering
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kPreRender, GetPhysicalClock());
      co_await PhasePreRender(context);
    }
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kRender, GetPhysicalClock());
      co_await PhaseRender(context);
    }
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kCompositing, GetPhysicalClock());
      co_await PhaseCompositing(context);
    }

    // Synchronous sequential presentation
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kPresent, GetPhysicalClock());
      PhasePresent(context);
    }

    // Poll async pipeline readiness and integrate ready resources
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kAsyncPoll, GetPhysicalClock());
      PhaseAsyncPoll(context);
    }

    // Adaptive budget management for next frame
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kBudgetAdapt, GetPhysicalClock());
      PhaseBudgetAdapt(context);
    }

    // Frame end timing and metrics
    {
      PhaseTimer timer(
        working_stage_timings, core::PhaseId::kFrameEnd, GetPhysicalClock());
      co_await PhaseFrameEnd(context);
    }

    // A frame keeps the main thread to itself. Between two of them, all others
    // who are ready have their turn: loading, timers, windows, and the host.
    {
      const profiling::CpuProfileScope turn_scope("Engine.NextTurn");
      co_await platform_->Async().NextTurn();
    }

    // Measure pacing separately
    const profiling::CpuProfileScope pacing_scope("Engine.Pacing");
    const auto pacing_start = GetPhysicalClock().Now();

    // Deadline-based frame pacing for improved accuracy. Without a limit, the
    // next frame begins at once.
    if (config_.target_fps > 0) {
      const auto period_ns = nanoseconds(
        1'000'000'000ULL / static_cast<uint64_t>(config_.target_fps));

      // Establish or advance the next deadline monotonically from the frame
      // start time to target exact start-to-start periods.
      if (next_frame_deadline_.get().time_since_epoch().count() == 0) {
        next_frame_deadline_
          = t::PhysicalTime { frame_start_ts_.get() + period_ns };
      } else {
        next_frame_deadline_
          = t::PhysicalTime { next_frame_deadline_.get() + period_ns };
      }
      const auto now = GetPhysicalClock().Now();
      // A frame that is late by more than a period has used up its wait: the
      // next one begins at once, and the periods count from here again.
      if (now.get() > next_frame_deadline_.get() + period_ns) {
        next_frame_deadline_ = now;
      }

      // Sleep until a little before the deadline to mitigate OS sleep
      // overshoot, then yield/spin-finish for precision.
      const auto safety_margin = config_.timing.pacing_safety_margin;
      if (next_frame_deadline_.get() > now.get()) {
        const auto sleep_until_ts = next_frame_deadline_.get() - safety_margin;
        if (sleep_until_ts > now.get()) {
          co_await platform_->Async().SleepFor(
            duration_cast<microseconds>(sleep_until_ts - now.get()));
        }
        // Finish: cooperative tiny pauses until the deadline.
        for (;;) {
          const auto n2 = GetPhysicalClock().Now();
          if (n2.get() >= next_frame_deadline_.get()) {
            break;
          }
          // cooperative tiny pause (platform abstraction could provide this)
          std::this_thread::yield();
        }
      }

      LOG_F(2,
        "[F{}] Pacing to deadline: target={}us ({}ns), next deadline in {}us",
        frame_number_, duration_cast<microseconds>(period_ns).count(),
        period_ns.count(),
        duration_cast<microseconds>(next_frame_deadline_.get() - now.get())
          .count());
    } else {
      next_frame_deadline_ = t::PhysicalTime {};
    }
    const auto pacing_end = GetPhysicalClock().Now();
    const auto pacing_duration
      = duration_cast<microseconds>(pacing_end.get() - pacing_start.get());

    // Update the metrics for the frame just completed (will be seen by next
    // frame's UI)
    {
      auto final_timing = context->GetFrameTiming();
      final_timing.stage_timings = working_stage_timings;
      final_timing.pacing_duration = pacing_duration;
      context->SetFrameTiming(final_timing, EngineTagFactory::Get());
    }
  }
  co_return;
}

auto AsyncEngine::PhaseFrameStart(observer_ptr<FrameContext> context)
  -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kFrameStart, EngineTagFactory::Get());
  frame_start_ts_ = GetPhysicalClock().Now();
  if (asset_loader_) {
    asset_loader_->ProcessPendingReleases();
  }

  // TODO: setup all the properties of context that need to be set

  // NOTE: Views are now persistent with stable IDs across frames
  // Modules register views once (RegisterView) and update them (UpdateView)
  context->ClearPresentableFlags(EngineTagFactory::Get());
  context->SetFrameSequenceNumber(frame_number_, EngineTagFactory::Get());
  context->SetFrameSlot(frame_slot_, EngineTagFactory::Get());
  context->SetFrameStartTime(frame_start_ts_.get(), EngineTagFactory::Get());
  context->SetThreadPool(&platform_->Threads(), EngineTagFactory::Get());
  context->SetGraphicsBackend(gfx_weak_, EngineTagFactory::Get());

  // Pause, step and session requests apply before time integration, so a
  // frame is entirely paused or entirely running.
  const bool step_frame = ApplyRunStateRequests();

  // Update timing data for this frame via TimeManager
  if (time_manager_ != nullptr) {
    time_manager_->BeginFrame(frame_start_ts_, step_frame);
    // Populate ModuleTimingData for modules
    const auto& td = time_manager_->GetFrameTimingData();
    ModuleTimingData module_timing {};
    module_timing.game_delta_time = td.simulation_delta;
    module_timing.physical_delta_time = td.physical_delta;
    module_timing.fixed_delta_time
      = time_manager_->GetSimulationClock().GetFixedTimestep();
    module_timing.interpolation_alpha
      = static_cast<float>(td.interpolation_alpha);
    module_timing.current_fps = static_cast<float>(td.current_fps);
    const auto& clock = time_manager_->GetSimulationClock();
    module_timing.is_paused = clock.IsPaused() && !step_frame;
    module_timing.time_scale = static_cast<float>(clock.GetTimeScale());
    context->SetModuleTimingData(module_timing, EngineTagFactory::Get());
  }

  // Apply runtime console-driven settings at a deterministic frame boundary.
  ApplyConsoleStateAtFrameStart(context);

  // Initialize graphics layer for this frame.
  auto gfx = gfx_weak_.lock();
  if (!gfx) {
    // TODO: Handle graphics backend invalidation
    throw std::logic_error("Graphics backend no longer valid.");
  }
  gfx->BeginFrame(frame_number_, frame_slot_);

  // Process platform frame start operations (deferred window closes, etc.)
  platform_->OnFrameStart();

  // Execute module frame start work
  script_compilation_service_->OnFrameStart(
    engine::internal::EngineTagFactory::Get());
  co_await module_manager_->ExecutePhase(PhaseId::kFrameStart, context);

  // TODO: Implement epoch advance for resource lifetime management
  // Advance frame epoch counter for generation-based validation

  LOG_F(2, "Frame {} start (epoch advance)", frame_number_);
}

auto AsyncEngine::InitializeConsoleRuntime(
  const console::ConsoleStartupPlan& startup_plan) -> void
{
  RegisterEngineConsoleBindings();
  console_.ApplyStartupPlan(startup_plan);
  LoadPersistedConsoleCVars();
  ApplyEngineOwnedConsoleCVars();
}

auto AsyncEngine::RegisterEngineConsoleBindings() -> void
{
  (void)console_.RegisterCVar(CVarDefinition {
    .name = std::string(kCVarEngineScriptingHotReloadEnabled),
    .help = "Enable/disable engine-owned scripting hot-reload file watcher",
    .default_value = true,
    .flags = CVarFlags::kArchive,
    .min_value = {},
    .max_value = {},
  }, CVarRegistrationOptions {
    .initial = console::StampedCVarValue {
      .value = config_.scripting.enable_hot_reload,
      .origin = CVarValueOrigin::kAppDefault,
    },
  });

  (void)console_.RegisterCVar(CVarDefinition {
    .name = std::string(kCVarEngineScriptingHotReloadPollIntervalMs),
    .help
    = "Engine-owned scripting hot-reload polling interval in milliseconds",
    .unit = std::string(data::units::kMillisecond),
    .default_value = int64_t { 100 },
    .flags = CVarFlags::kArchive,
    .min_value = 1.0,
    .max_value = {},
  }, CVarRegistrationOptions {
    .initial = console::StampedCVarValue {
      .value = int64_t { config_.scripting.hot_reload_poll_interval.count() },
      .origin = CVarValueOrigin::kAppDefault,
    },
  });

  (void)console_.RegisterCVar(CVarDefinition {
    .name = std::string(kCVarEngineTargetFps),
    .help = "Target frames per second (0 = uncapped)",
    .unit = std::string(data::units::kFramePerSecond),
    .default_value = int64_t { 0 },
    .flags = CVarFlags::kArchive,
    .min_value = 0.0,
    .max_value = static_cast<double>(EngineConfig::kMaxTargetFps),
  }, CVarRegistrationOptions {
    .initial = console::StampedCVarValue {
      .value = static_cast<int64_t>(config_.target_fps),
      .origin = CVarValueOrigin::kAppDefault,
    },
  });

  (void)console_.RegisterCVar(CVarDefinition {
    .name = std::string(kCVarEngineGameSeed),
    .help = "The seed for all dice of the next scene that is played. With the "
            "same one, it is the same game again (0 = draw one)",
    .default_value = int64_t { 0 },
    .min_value = 0.0,
    .max_value = {},
  }, CVarRegistrationOptions {
    .initial = console::StampedCVarValue {
      .value = static_cast<int64_t>(config_.game_seed),
      .origin = CVarValueOrigin::kAppDefault,
    },
  });

  const auto add = [this](commands::CommandDefinition definition) -> void {
    static_cast<void>(commands_.Register(std::move(definition)));
  };
  // Who may not save when it ends, may not do it in between either: the files
  // belong to another program.
  const auto can_save
    = [this](const commands::CommandContext&) -> commands::CommandAvailability {
    if (config_.save_console_state) {
      return {};
    }
    return {
      .enabled = false,
      .reason = "this program does not save its settings, for example because "
                "another copy of it is running",
    };
  };
  add(commands::CommandDefinition {
    .name = "ngin.cvars.save",
    .label = "Save Variables",
    .help = "Save archived console variables to the archive path",
    .availability = can_save,
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      return console_.SaveArchiveCVars(ArchiveSaveMode::kExplicit);
    },
  });
  add(commands::CommandDefinition {
    .name = "ngin.cvars.load",
    .label = "Load Variables",
    .help = "Load archived console variables from the archive path",
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      auto result = console_.LoadArchiveCVars(MakeConfigFileContext());
      if (result.status == commands::ExecutionStatus::kOk) {
        ApplyAllConsoleCVars();
      }
      return result;
    },
  });
  add(commands::CommandDefinition {
    .name = "ngin.console.history.save",
    .label = "Save Console History",
    .help = "Save the console history",
    .availability = can_save,
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      return console_.SaveHistory();
    },
  });
  add(commands::CommandDefinition {
    .name = "ngin.console.history.load",
    .label = "Load Console History",
    .help = "Load the console history",
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      return console_.LoadHistory();
    },
  });
}

auto AsyncEngine::RegisterServiceConsoleBindings() -> void
{
  const auto commands = observer_ptr { &commands_ };
  if (auto gfx = gfx_weak_.lock()) {
    gfx->RegisterConsoleBindings(observer_ptr { &console_ });
    gfx->RegisterCommands(commands);
  }
  if (asset_loader_) {
    asset_loader_->RegisterConsoleBindings(observer_ptr { &console_ });
    asset_loader_->RegisterCommands(commands);
  }
  if (script_compilation_service_) {
    script_compilation_service_->RegisterConsoleBindings(
      observer_ptr { &console_ });
    script_compilation_service_->RegisterCommands(commands);
  }
}

auto AsyncEngine::LoadPersistedConsoleCVars() -> void
{
  if (!config_.load_console_state) {
    return;
  }
  const auto result = console_.LoadArchiveCVars(MakeConfigFileContext());
  if (result.status == ExecutionStatus::kOk) {
    LOG_F(INFO, "{}", result.output);
  } else if (result.status != ExecutionStatus::kNotFound) {
    LOG_F(WARNING, "{}", result.error);
  }
}

auto AsyncEngine::SavePersistedConsoleCVars() -> void
{
  if (!config_.save_console_state) {
    return;
  }
  const auto result = console_.SaveArchiveCVars(ArchiveSaveMode::kAutomatic);
  if (result.status == ExecutionStatus::kOk) {
    LOG_F(INFO, "{}", result.output);
  } else {
    LOG_F(WARNING, "{}", result.error);
  }
}

auto AsyncEngine::LoadPersistedConsoleHistory() -> void
{
  if (!config_.load_console_state) {
    return;
  }
  const auto result = console_.LoadHistory();
  if (result.status == ExecutionStatus::kOk) {
    LOG_F(INFO, "{}", result.output);
  } else if (result.status != ExecutionStatus::kNotFound) {
    LOG_F(WARNING, "{}", result.error);
  }
}

auto AsyncEngine::SavePersistedConsoleHistory() const -> void
{
  if (!config_.save_console_state) {
    return;
  }
  const auto result = console_.SaveHistory();
  if (result.status == ExecutionStatus::kOk) {
    LOG_F(INFO, "{}", result.output);
  } else {
    LOG_F(WARNING, "{}", result.error);
  }
}

auto AsyncEngine::ApplyEngineOwnedConsoleCVars() -> void
{
  bool hot_reload_enabled = config_.scripting.enable_hot_reload;
  if (console_.TryGetCVarValue<bool>(
        kCVarEngineScriptingHotReloadEnabled, hot_reload_enabled)) {
    config_.scripting.enable_hot_reload = hot_reload_enabled;
    if (hot_reload_service_) {
      hot_reload_service_->SetEnabled(hot_reload_enabled);
    }
  }

  int64_t hot_reload_poll_interval_ms
    = config_.scripting.hot_reload_poll_interval.count();
  if (console_.TryGetCVarValue<int64_t>(
        kCVarEngineScriptingHotReloadPollIntervalMs,
        hot_reload_poll_interval_ms)) {
    hot_reload_poll_interval_ms
      = std::max<int64_t>(1, hot_reload_poll_interval_ms);
    config_.scripting.hot_reload_poll_interval
      = std::chrono::milliseconds(hot_reload_poll_interval_ms);
    if (hot_reload_service_) {
      hot_reload_service_->SetPollInterval(
        config_.scripting.hot_reload_poll_interval);
    }
  }

  int64_t target_fps = 0;
  if (console_.TryGetCVarValue<int64_t>(kCVarEngineTargetFps, target_fps)) {
    const auto clamped = std::clamp<int64_t>(
      target_fps, 0, static_cast<int64_t>(EngineConfig::kMaxTargetFps));
    const auto new_target_fps = static_cast<uint32_t>(clamped);
    if (config_.target_fps != new_target_fps) {
      config_.target_fps = new_target_fps;
      LOG_F(INFO, "AsyncEngine target_fps set to {}", config_.target_fps);
    }
  }

  int64_t game_seed = 0;
  if (console_.TryGetCVarValue<int64_t>(kCVarEngineGameSeed, game_seed)) {
    config_.game_seed = static_cast<uint64_t>(game_seed);
  }
}

auto AsyncEngine::ApplyAllConsoleCVars() -> void
{
  ApplyEngineOwnedConsoleCVars();
  if (auto gfx = gfx_weak_.lock()) {
    gfx->ApplyConsoleCVars(console_);
  }
  if (asset_loader_) {
    asset_loader_->ApplyConsoleCVars(console_);
  }
  if (script_compilation_service_) {
    script_compilation_service_->ApplyConsoleCVars(console_);
  }
  if (module_manager_) {
    module_manager_->ApplyConsoleCVars(observer_ptr { &console_ });
  }
}

auto AsyncEngine::ApplyConsoleStateAtFrameStart(
  [[maybe_unused]] observer_ptr<FrameContext> context) -> void
{
  const auto applied = console_.ApplyLatchedCVars();
  if (applied > 0U) {
    DLOG_F(2, "Applied {} latched CVars at frame start", applied);
  }
  ApplyAllConsoleCVars();
}

auto AsyncEngine::PhaseInput(observer_ptr<FrameContext> context) -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kInput, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhaseInput", frame_number_);

  // Engine core sets the current phase
  context->SetCurrentPhase(PhaseId::kInput, EngineTagFactory::Get());

  // Execute module input processing first
  co_await module_manager_->ExecutePhase(PhaseId::kInput, context);

  // Publish the input snapshot built by the InputSystem so that it becomes
  // available early in the frame to subsequent phases. The FrameContext
  // contract requires SetInputSnapshot to be called during kInput.
  const auto input_sys_opt = module_manager_->GetModule<InputSystem>();
  if (!input_sys_opt) {
    // A machine without devices, such as a server.
    co_return;
  }
  const auto& input_sys = input_sys_opt.value().get();
  if (auto snap = input_sys.GetCurrentSnapshot()) {
    // Publish type-erased input snapshot directly as blob
    context->SetInputSnapshot(
      std::static_pointer_cast<const void>(std::move(snap)),
      EngineTagFactory::Get());
  }
}

auto AsyncEngine::RunTicks(const observer_ptr<FrameContext> context,
  StageTimings& stage_timings) -> co::Co<>
{
  const auto& timing = time_manager_->GetFrameTimingData();
  auto module_timing = context->GetModuleTimingData();
  module_timing.fixed_delta_time
    = time_manager_->GetSimulationClock().GetFixedTimestep();
  module_timing.fixed_steps_this_frame = timing.fixed_steps_executed;
  module_timing.interpolation_alpha
    = static_cast<float>(timing.interpolation_alpha);
  context->SetModuleTimingData(module_timing, EngineTagFactory::Get());

  for (auto tick = 0U; tick < module_timing.fixed_steps_this_frame; ++tick) {
    co_await RunTick(context, stage_timings);
  }
  if (runs_ahead_) {
    co_await RunTicksAhead(context, stage_timings);
  }
  LOG_F(2, "[F{}][A] {} ticks, alpha={:.3f}", frame_number_,
    module_timing.fixed_steps_this_frame, module_timing.interpolation_alpha);
}

//! Runs ticks for a part of the frame that nobody feels, whatever the time is.
auto AsyncEngine::RunTicksAhead(const observer_ptr<FrameContext> context,
  StageTimings& stage_timings) -> co::Co<>
{
  auto& clock = time_manager_->GetSimulationClock();
  // While a scene is loaded, there is nothing to run.
  if (clock.IsPaused() || context->GetScene() == nullptr) {
    co_return;
  }
  constexpr auto kPartOfFrame = std::chrono::milliseconds { 12 };
  const auto end = std::chrono::steady_clock::now() + kPartOfFrame;
  do {
    // The clock goes on with each tick, as it does when time has passed.
    clock.StepFixed();
    static_cast<void>(clock.ExecuteFixedSteps(1U));
    co_await RunTick(context, stage_timings);
  } while (runs_ahead_ && std::chrono::steady_clock::now() < end);
}

auto AsyncEngine::RunTick(const observer_ptr<FrameContext> context,
  StageTimings& stage_timings) -> co::Co<>
{
  {
    const PhaseTimer timer(
      stage_timings, PhaseId::kRandomSeedManagement, GetPhysicalClock());
    PhaseRandomSeedManagement(context);
  }
  const auto scene = context->GetScene();
  if (scene != nullptr) {
    scene->BeginTick();
  }
  for (const auto phase : { PhaseId::kFixedSimulation,
         PhaseId::kFixedSceneMutation, PhaseId::kPhysicsStep }) {
    const PhaseTimer timer(stage_timings, phase, GetPhysicalClock());
    context->SetCurrentPhase(phase, EngineTagFactory::Get());
    co_await module_manager_->ExecutePhase(phase, context);

    // What the step has moved is told with the places in the world, below.
    if (phase != PhaseId::kPhysicsStep) {
      TellOfChanges(*context);
    }
  }

  const PhaseTimer timer(
    stage_timings, PhaseId::kTransformPropagation, GetPhysicalClock());
  if (scene != nullptr) {
    scene->EndTick();
    scene->Update();
  }
  TellOfChanges(*context);
}

auto AsyncEngine::PhaseGameplay(observer_ptr<FrameContext> context) -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kGameplay, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhaseGameplay", frame_number_);

  // Engine core sets the current phase
  context->SetCurrentPhase(PhaseId::kGameplay, EngineTagFactory::Get());

  // Execute module gameplay logic first
  co_await module_manager_->ExecutePhase(PhaseId::kGameplay, context);
  TellOfChanges(*context);
}

auto AsyncEngine::PhaseNetworkReconciliation(observer_ptr<FrameContext> context)
  -> co::Co<>
{
  context->SetCurrentPhase(
    PhaseId::kNetworkReconciliation, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhaseNetworkReconciliation", frame_number_);

  // Engine core sets the current phase
  context->SetCurrentPhase(
    PhaseId::kNetworkReconciliation, EngineTagFactory::Get());

  // TODO: Implement network packet application & authoritative reconciliation
  // Apply received network packets to authoritative game state
  // Reconcile client predictions with server authority
  co_return;
}

auto AsyncEngine::PhaseRandomSeedManagement(observer_ptr<FrameContext> context)
  -> void
{
  context->SetCurrentPhase(
    PhaseId::kRandomSeedManagement, EngineTagFactory::Get());

  context->SetTick(ticks_->Next(context->GetScene(), config_.game_seed),
    EngineTagFactory::Get());
  LOG_F(2, "[F{}][A] tick {}", frame_number_, context->GetTick().number);
}

auto AsyncEngine::PhaseSceneMutation(observer_ptr<FrameContext> context)
  -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kSceneMutation, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhaseSceneMutation (B2: structural integrity barrier)",
    frame_number_);

  // Engine core sets the current phase
  context->SetCurrentPhase(PhaseId::kSceneMutation, EngineTagFactory::Get());

  // Execute module scene mutations first
  co_await module_manager_->ExecutePhase(PhaseId::kSceneMutation, context);
  TellOfChanges(*context);
}

auto AsyncEngine::PhaseTransforms(observer_ptr<FrameContext> context)
  -> co::Co<>
{
  context->SetCurrentPhase(
    PhaseId::kTransformPropagation, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhaseTransforms", frame_number_);

  // Engine core sets the current phase
  context->SetCurrentPhase(
    PhaseId::kTransformPropagation, EngineTagFactory::Get());

  // Execute module transform propagation first
  co_await module_manager_->ExecutePhase(
    PhaseId::kTransformPropagation, context);

  if (const auto scene = context->GetScene(); scene != nullptr) {
    scene->Update();
    scene->UpdateDrawnPlaces(context->GetInterpolationAlpha());
  }
  TellOfChanges(*context);
}

auto AsyncEngine::PhasePublishViews(observer_ptr<FrameContext> context)
  -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kPublishViews, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhasePublishViews", frame_number_);

  co_await module_manager_->ExecutePhase(PhaseId::kPublishViews, context);
}

auto AsyncEngine::PhaseSnapshot(observer_ptr<FrameContext> context)
  -> co::Co<const UnifiedSnapshot&>
{
  context->SetCurrentPhase(PhaseId::kSnapshot, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhaseSnapshot (build immutable snapshot)", frame_number_);
  // Execute module snapshot handlers synchronously (main thread)
  co_await module_manager_->ExecutePhase(PhaseId::kSnapshot, context);

  // Engine consolidates contributions and publishes snapshots last
  const auto& snapshot = context->PublishSnapshots(EngineTagFactory::Get());
  LOG_F(2, "[F{}][A] Published snapshots v{}", frame_number_,
    snapshot.frameSnapshot.validation.snapshot_version);

  co_return snapshot;
}

// void AsyncEngine::SetRenderGraphBuilder(observer_ptr<FrameContext> context)
// {
//   render_graph_builder_ = std::make_unique<RenderGraphBuilder>();
//   auto tag = EngineTagFactory::Get();

//   // Initialize the builder with the current frame context
//   render_graph_builder_->BeginGraph(context);

//   // Set the builder in the frame context so modules can access it
//   context->SetRenderGraphBuilder(
//     observer_ptr { render_graph_builder_.get() }, tag);
// }

// void AsyncEngine::ClearRenderGraphBuilder(observer_ptr<FrameContext> context)
// {
//   auto tag = EngineTagFactory::Get();
//   context->SetRenderGraphBuilder(
//     observer_ptr<RenderGraphBuilder> {}, tag);
//   render_graph_builder_.reset();
// }

auto AsyncEngine::PhaseGuiUpdate(observer_ptr<FrameContext> context) -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kGuiUpdate, EngineTagFactory::Get());

  LOG_F(2,
    "[F{}][A] PhaseGuiUpdate - UI systems and rendering artifact generation",
    frame_number_);

  // Execute module UI update work - modules generate UI rendering artifacts
  co_await module_manager_->ExecutePhase(PhaseId::kGuiUpdate, context);
}

// Pre-render phase: perform renderer and module preparation work (no
// command recording).
auto AsyncEngine::PhasePreRender(observer_ptr<FrameContext> context) -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kPreRender, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhasePreRender - prepare rendering data", frame_number_);

  co_await module_manager_->ExecutePhase(PhaseId::kPreRender, context);
}

// Render phase: modules record commands and perform per-view rendering.
auto AsyncEngine::PhaseRender(observer_ptr<FrameContext> context) -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kRender, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhaseRender - {} surfaces (record+submit phase)",
    frame_number_, context->GetSurfaces().size());

  co_await module_manager_->ExecutePhase(PhaseId::kRender, context);

  LOG_F(2, "[F{}][A] PhaseRender complete - modules recorded commands",
    frame_number_);
}

auto AsyncEngine::PhaseCompositing(observer_ptr<FrameContext> context)
  -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kCompositing, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhaseCompositing", frame_number_);

  // Execute module compositing work
  co_await module_manager_->ExecutePhase(PhaseId::kCompositing, context);
}

auto AsyncEngine::PhasePresent(observer_ptr<FrameContext> context) -> void
{
  context->SetCurrentPhase(PhaseId::kPresent, EngineTagFactory::Get());

  // If modules marked surfaces as presentable during rendering, use those
  // flags to determine which surfaces to present. This allows modules to
  // mark surfaces as ready asynchronously and the engine to present them.
  const auto presentable_surfaces = context->GetPresentableSurfaces();

  LOG_F(2, "[F{}][A] PhasePresent - {} surfaces", frame_number_,
    presentable_surfaces.size());

  const auto gfx = gfx_weak_.lock();
  if (!gfx) {
    // TODO: Handle graphics backend invalidation
    throw std::logic_error("Graphics backend no longer valid.");
  }

  if (!presentable_surfaces.empty()) {
    gfx->PresentSurfaces(presentable_surfaces);
  }

  LOG_F(2, "[F{}][A] PhasePresent complete - all {} surfaces presented",
    frame_number_, presentable_surfaces.size());
}

auto AsyncEngine::PhaseAsyncPoll(observer_ptr<FrameContext> context) -> void
{
  // Engine core sets the current phase for async work
  context->SetCurrentPhase(PhaseId::kAsyncPoll, EngineTagFactory::Get());

  // Execute module async work (fire and forget style for now)
  auto async_work = module_manager_->ExecutePhase(PhaseId::kAsyncPoll, context);
}

auto AsyncEngine::PhaseBudgetAdapt(observer_ptr<FrameContext> context) const
  -> void
{
  // A frame may take the period of the target frame rate. Without a target,
  // the metrics compare with 16 ms.
  constexpr auto kUncappedBudget = microseconds { 16ms };
  const auto period = config_.target_fps > 0
    ? microseconds { 1s } / config_.target_fps
    : kUncappedBudget;
  context->SetBudgetStats(
    FrameContext::BudgetStats {
      .cpu_budget = period,
      .gpu_budget = period,
    },
    EngineTagFactory::Get());

  // TODO: Implement adaptive budget management
  // Monitor CPU frame time, GPU idle %, and queue depths
  // Degrade/defer tasks when over budget (IK refinement, particle collisions,
  // GI updates) Upgrade tasks when under budget (extra probe updates, higher
  // LOD, prefetch assets) Provide hysteresis to avoid oscillation
  // (time-window averaging)
}

auto AsyncEngine::PhaseFrameEnd(observer_ptr<FrameContext> context) -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kFrameEnd, EngineTagFactory::Get());

  // Execute module frame end work first
  co_await module_manager_->ExecutePhase(PhaseId::kFrameEnd, context);

  // Finalize graphics layer for this frame
  auto gfx = gfx_weak_.lock();
  if (!gfx) {
    // TODO: Handle graphics backend invalidation
    throw std::logic_error("Graphics backend no longer valid.");
  }
  gfx->EndFrame(frame_number_, frame_slot_);
  if (time_manager_ != nullptr) {
    time_manager_->EndFrame();
  }

  const auto frame_end = GetPhysicalClock().Now();
  const auto total
    = duration_cast<microseconds>((frame_end.get() - frame_start_ts_.get()));

  // Update frame timing metrics in context
  FrameContext::FrameTiming timing;
  timing = context->GetFrameTiming(); // preserves stage timings already set
  timing.frame_duration = total;

  // Ensure we never set exactly zero if any time elapsed
  if (timing.frame_duration.count() == 0 && total.count() > 0) {
    timing.frame_duration = microseconds(1);
  }

  context->SetFrameTiming(timing, EngineTagFactory::Get());

  LOG_F(1, "Frame {} end | total={}us", frame_number_, total.count());
  // Let the platform finalize frame-level deferred operations (e.g. native
  // window destruction). Doing this after EndFrame-present ensures the
  // window and any per-frame resources are still valid during the frame and
  // are torn down only at the frame boundary.
  if (platform_) {
    try {
      LOG_F(2, "Calling Platform::OnFrameEnd at frame {}", frame_number_.get());
      platform_->OnFrameEnd();
    } catch (const std::exception& ex) {
      LOG_F(WARNING, "Platform::OnFrameEnd threw: {}", ex.what());
    }
  }
}

auto AsyncEngine::ParallelTasks(observer_ptr<FrameContext> context,
  const UnifiedSnapshot& /*snapshot*/) -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kParallelTasks, EngineTagFactory::Get());

  // parallel_results_.clear();
  // parallel_results_.reserve(parallel_specs_.size());

  // LOG_F(1, "[F{}][B] Dispatching {} parallel tasks + module parallel work",
  //   frame_index_, parallel_specs_.size());

  // // Engine core sets the current phase for parallel work
  // auto tag = EngineTagFactory::Get();
  // context->SetCurrentPhase(PhaseId::kParallelWork, tag);

  // // Create vector of coroutines following the test pattern
  // std::vector<co::Co<>> jobs;
  // jobs.reserve(parallel_specs_.size() + 1); // +1 for module parallel work

  // // Add module parallel work as first job
  // jobs.emplace_back(module_manager_.ExecuteParallelWork(context));

  // // Create each coroutine directly like in the MuxRange tests
  // for (const auto& spec : parallel_specs_) {
  //   // Create coroutine with proper parameter capture using immediate
  //   lambda
  //   // invocation. Parallel tasks operate on immutable snapshot (Category
  //   B):
  //   // - Animation: pose evaluation on immutable skeleton data
  //   // - IK: Inverse Kinematics solving separate from animation
  //   // - BlendShapes: morph target weights calculation
  //   // - Particles: per-system simulation producing private buffers
  //   // - Culling: frustum, portal, BVH, occlusion on immutable spatial
  //   indices
  //   // - LOD: selection & impostor decisions
  //   // - AIBatch: batch evaluation & pathfinding queries (read-only world)
  //   // - LightClustering: tiled/clustered light culling (CPU portion)
  //   // - MaterialBaking: dynamic parameter baking / uniform block packing
  //   // - GPUUploadStaging: population (writes into reserved
  //   sub-allocations)
  //   // - OcclusionQuery: reduction from prior frame
  //   jobs.push_back([this](std::string task_name,
  //                     microseconds task_cost) -> co::Co<> {
  //     LOG_F(1, "[F{}][B][START] {} (cost {}us)", frame_index_, task_name,
  //       task_cost.count());

  //     auto start =  steady_clock::now();
  //     co_await SimulateWork(task_name, task_cost);
  //     auto end =  steady_clock::now();

  //     ParallelResult r { task_name,
  //        duration_cast< microseconds>(end - start)
  //       };
  //     {
  //       std::scoped_lock lk(parallel_results_mutex_);
  //       parallel_results_.push_back(r);
  //     }
  //     LOG_F(1, "[F{}][B][DONE] {} ({}us)", frame_index_, r.name,
  //       r.duration.count());
  //     co_return;
  //   }(spec.name, spec.cost)); // Immediately invoke with the current spec
  //   values
  // }

  // LOG_F(1, "[F{}][B] Awaiting parallel barrier ({} tasks)", frame_index_,
  //   jobs.size());
  // co_await co::AllOf(std::move(jobs));
  // LOG_F(1, "[F{}][B4 complete] Barrier complete", frame_index_);
  co_return;
}

auto AsyncEngine::PhasePostParallel(observer_ptr<FrameContext> context)
  -> co::Co<>
{
  context->SetCurrentPhase(PhaseId::kPostParallel, EngineTagFactory::Get());

  LOG_F(2, "[F{}][A] PhasePostParallel (integrate Category B outputs)",
    frame_number_);

  // Execute module post-parallel integration first
  co_await module_manager_->ExecutePhase(PhaseId::kPostParallel, context);

  // TODO: execute engine's own post-parallel work
}

auto AsyncEngine::InitializeDetachedServices() -> void
{
  LOG_F(1, "Initializing detached services (Category D)");

  if (config_.enable_asset_loader) {
    content::AssetLoaderConfig asset_loader_cfg {
      .thread_pool = observer_ptr<co::ThreadPool> { &platform_->Threads() },
      .io_context
      = observer_ptr<asio::io_context> { &platform_->Async().IoContext() },
      .verify_content_hashes = config_.asset_loader.verify_content_hashes,
      .path_finder = path_finder_,
    };
    asset_loader_ = std::make_unique<content::AssetLoader>(
      EngineTagFactory::Get(), asset_loader_cfg);
    LOG_F(INFO, "AssetLoader initialized");

    if (config_.scripting.enable_hot_reload) {
      hot_reload_service_ = std::make_unique<scripting::ScriptHotReloadService>(
        *this, path_finder_,
        [this](const std::filesystem::path& path) -> void {
          if (script_source_changed_handler_) {
            script_source_changed_handler_(path);
          }
        },
        config_.scripting.hot_reload_poll_interval);
      LOG_F(INFO, "ScriptHotReloadService initialized");
    }
  } else {
    LOG_F(INFO, "AssetLoader disabled by config");
  }

  script_compilation_service_
    = std::make_shared<scripting::ScriptCompilationService>(
      observer_ptr<co::ThreadPool> { &platform_->Threads() },
      path_finder_.ScriptBytecodeCachePath(), config_.scripting.compile_mode);
  LOG_F(INFO, "ScriptCompilationService initialized");

  // TODO: Initialize crash dump detection service
  // Set up crash dump monitoring and symbolication service
  // This service runs detached from frame loop and handles crash reporting
  LOG_F(1, "crash dump detection service initialized");
}

// UpdateFrameTiming is now fully handled in BeginFrame and PhaseFrameStart

// Clock accessors
auto AsyncEngine::GetPhysicalClock() const noexcept
  -> const time::PhysicalClock&
{
  return platform_->GetPhysicalClock();
}

auto AsyncEngine::GetSimulationClock() const noexcept
  -> const time::SimulationClock&
{
  return time_manager_->GetSimulationClock();
}
auto AsyncEngine::GetSimulationClock() noexcept -> time::SimulationClock&
{
  return time_manager_->GetSimulationClock();
}
auto AsyncEngine::GetPresentationClock() const noexcept
  -> const time::PresentationClock&
{
  return time_manager_->GetPresentationClock();
}
auto AsyncEngine::GetPresentationClock() noexcept -> time::PresentationClock&
{
  return time_manager_->GetPresentationClock();
}
auto AsyncEngine::GetNetworkClock() const noexcept -> const time::NetworkClock&
{
  return time_manager_->GetNetworkClock();
}
auto AsyncEngine::GetNetworkClock() noexcept -> time::NetworkClock&
{
  return time_manager_->GetNetworkClock();
}
auto AsyncEngine::GetAuditClock() const noexcept -> const time::AuditClock&
{
  return time_manager_->GetAuditClock();
}
auto AsyncEngine::GetAuditClock() noexcept -> time::AuditClock&
{
  return time_manager_->GetAuditClock();
}

} // namespace oxygen
