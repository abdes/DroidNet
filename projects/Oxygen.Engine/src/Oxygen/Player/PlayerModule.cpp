//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <imgui.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Content/ContentMounts.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/InputContextHydration.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/HostModule.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/Host/HostWindow.h>
#include <Oxygen/ImGui/ImGuiModule.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/TaskCancelledException.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/Platform/Window.h>
#include <Oxygen/Player/LaunchFile.h>
#include <Oxygen/Player/PlayerModule.h>
#include <Oxygen/Player/PlayerProtocol.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneTraversal.h> // IWYU pragma: keep
#include <Oxygen/Scene/Types/Traversal.h>
#include <Oxygen/SceneInstantiation/SceneInstantiation.h>
#include <Oxygen/Scripting/Attachment/SceneScriptAttachment.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/Resolver/ScriptSourceResolver.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsService.h>
#include <Oxygen/Vortex/Diagnostics/GpuWorkSummary.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Types/ExposureTransition.h>

namespace oxygen::player {

namespace {

  constexpr std::string_view kSessionBeginCommand = "ngin.session.begin";
  constexpr std::string_view kStoppedStatus
    = "Stopped. Press Play to run the scene again.";

  //! Whether the scene's height fog renders in the main pass.
  auto IsHeightFogRequested(const scene::Scene& scene) -> bool
  {
    const auto environment = scene.GetEnvironment();
    if (environment == nullptr) {
      return false;
    }
    const auto fog = environment->TryGetSystem<scene::environment::Fog>();
    return fog && fog->IsEnabled() && fog->GetRenderInMainPass();
  }

  //! Whether any enabled local fog volume exists; the renderer gathers the
  //! volumes only for views that request local fog.
  auto HasEnabledLocalFog(const scene::Scene& scene) -> bool
  {
    auto found = false;
    std::ignore = scene.Traverse().Traverse(
      [&found](const scene::ConstVisitedNode& visited,
        const bool dry_run) -> scene::VisitResult {
        if (dry_run || visited.node_impl == nullptr
          || !visited.node_impl
            ->HasComponent<scene::environment::LocalFogVolume>()) {
          return scene::VisitResult::kContinue;
        }
        found = visited.node_impl
                  ->GetComponent<scene::environment::LocalFogVolume>()
                  .IsEnabled();
        return found ? scene::VisitResult::kStop
                     : scene::VisitResult::kContinue;
      });
    return found;
  }

  //! What a session task needs; everything it points to outlives the task.
  struct LoadInputs {
    observer_ptr<content::IAssetLoader> loader;
    observer_ptr<scripting::IScriptCompilationService> compiler;
    observer_ptr<control::EventLog> events;
    PathFinder path_finder;
    //! The content of the launch file; it replaces what is mounted.
    std::vector<content::ContentMount> mounts;
    std::string scene_path;
  };

  auto FindMountedScene(const content::IAssetLoader& loader,
    const std::string_view virtual_path) -> std::optional<data::AssetKey>
  {
    for (const auto& entry : loader.EnumerateMountedScenes()) {
      if (entry.virtual_path == virtual_path) {
        return entry.scene_key;
      }
    }
    return std::nullopt;
  }

  auto PhysicsFailure(const std::string_view scene_path,
    const physics::ScenePhysicsFailure& failure) -> std::string
  {
    return fmt::format("the physics of the scene '{}' cannot be used: {}",
      scene_path, failure.message);
  }

  auto SceneName(const std::string_view virtual_path) -> std::string
  {
    return std::filesystem::path(virtual_path).stem().string();
  }

} // namespace

//! A session's load and instantiation, shared with the task that runs it.
struct SessionLoad {
  //! Triggered to cancel the task at its suspension point.
  co::Event cancel;
  bool finished { false };
  //! The instantiated scene; null when the load failed.
  std::shared_ptr<scene::Scene> scene;
  //! The input contexts the scene starts with.
  std::vector<content::StartingInputContext> input_contexts;
  //! The nodes of the scene, by their index in its file.
  std::vector<scene::SceneNode> nodes;
  //! The physics of the scene; null when it has none.
  std::shared_ptr<const physics::CookedScenePhysics> physics;
  //! Why the load failed.
  std::string failure;
  //! The code of a refused scene or mount; empty for other failures.
  std::string_view failure_code;
  //! The refused source and why, when the failure records more than its
  //! message; null otherwise.
  nlohmann::json refusal;
  std::vector<instantiation::SceneInstantiationIssue> issues;
  //! Script attach problems, reported once the scene is loaded.
  std::vector<scripting::ScriptDiagnostic> diagnostics;
};

//! A Play waiting for its load outcome.
struct PlayOutcome {
  co::Event done;
  commands::CommandResult result;
};

namespace {

  // NOLINTBEGIN(*-avoid-reference-coroutine-parameters)
  auto LoadScene(const LoadInputs& in, const std::shared_ptr<SessionLoad>& load)
    -> co::Co<>
  // NOLINTEND(*-avoid-reference-coroutine-parameters)
  {
    const auto key = FindMountedScene(*in.loader, in.scene_path);
    if (!key.has_value()) {
      load->failure
        = fmt::format("no mounted content has a scene at '{}'", in.scene_path);
      co_return;
    }
    const auto request
      = content::LoadRequest { .scope = in.loader->BeginLoadScope() };
    const auto asset = co_await in.loader->LoadSceneAsync(*key, request);
    if (!asset) {
      load->failure
        = fmt::format("the scene '{}' could not be loaded", in.scene_path);
      co_return;
    }
    // A model is placed in an authored scene, never played on its own.
    if (asset->IsModelScene()) {
      load->failure = fmt::format(
        "the scene '{}' is a model; play a scene that instances it",
        in.scene_path);
      load->failure_code = kModelSceneCode;
      co_return;
    }
    auto physics
      = co_await physics::LoadScenePhysics(in.loader, asset, request);
    if (physics.has_error()) {
      load->failure = PhysicsFailure(in.scene_path, physics.error());
      co_return;
    }

    auto scene = std::make_shared<scene::Scene>(SceneName(in.scene_path));
    // The scene is staged only once built; collect its mutations from the
    // start so observers that register on publication receive them.
    scene->CollectMutationsStart();

    const auto resolver = scripting::ScriptSourceResolver(in.path_finder);
    const auto scripts
      = scripting::SceneScriptAttachment(*in.loader, resolver, in.compiler,
        [events = in.events](const scripting::ScriptDiagnostic& d) -> void {
          events->Publish("diagnostic", DiagnosticData(d));
        });
    auto instance = co_await instantiation::Instantiate(
      instantiation::SceneInstantiationRequest {
        .asset = asset,
        .target = observer_ptr { scene.get() },
        .scripts = observer_ptr { &scripts },
      },
      *in.loader);

    load->input_contexts = std::move(instance.input_contexts);
    load->nodes = std::move(instance.nodes);
    load->physics = physics.move_value();
    load->issues = std::move(instance.issues);
    for (auto& outcome : instance.scripts) {
      for (auto& diagnostic : outcome.diagnostics) {
        load->diagnostics.push_back(std::move(diagnostic));
      }
    }
    if (!scene->ActiveCamera().has_value()) {
      load->failure = "the scene has no camera to view it through";
      co_return;
    }
    load->scene = std::move(scene);
  }

  //! Mounts the launch file's content as one set: all of it, or none.
  // NOLINTBEGIN(*-avoid-reference-coroutine-parameters)
  auto MountContent(const LoadInputs& in,
    const std::shared_ptr<SessionLoad>& load) -> co::Co<bool>
  // NOLINTEND(*-avoid-reference-coroutine-parameters)
  {
    try {
      // The session has no scene yet, so nothing starts new loads until the
      // commit.
      co_await in.loader->WaitForPendingLoadsAsync();
      auto prepared = co_await in.loader->PrepareMountsAsync(in.mounts);
      co_await in.loader->WaitForPendingLoadsAsync();
      auto retirement = in.loader->CommitPreparedMounts(std::move(prepared));
      retirement.Finish();
      co_return true;
    } catch (const co::TaskCancelledException&) {
      throw;
    } catch (const std::exception& ex) {
      load->failure
        = fmt::format("the cooked content could not be mounted: {}", ex.what());
      load->failure_code = MountFailureCode(std::current_exception());
      load->refusal = MountRefusalData(std::current_exception());
    }
    co_return false;
  }

  //! Mounts the content, then loads the scene from it.
  // NOLINTBEGIN(*-avoid-reference-coroutine-parameters)
  auto MountAndLoad(
    const LoadInputs& in, const std::shared_ptr<SessionLoad>& load) -> co::Co<>
  // NOLINTEND(*-avoid-reference-coroutine-parameters)
  {
    if (co_await MountContent(in, load)) {
      co_await LoadScene(in, load);
    }
  }

  auto RunSessionLoad(LoadInputs in, std::shared_ptr<SessionLoad> load)
    -> co::Co<>
  {
    try {
      co_await co::AnyOf(MountAndLoad(in, load), load->cancel);
    } catch (const std::exception& ex) {
      load->scene.reset();
      load->failure = fmt::format("the scene failed to load: {}", ex.what());
    }
    load->finished = true;
  }

} // namespace

PlayerModule::PlayerModule(const host::HostContext& host, PlayerLaunch launch,
  std::filesystem::path launch_path, std::vector<std::string> startup_cvars)
  : HostModule(host)
  , launch_(std::move(launch))
  , launch_path_(std::move(launch_path))
  , events_(host.events.get())
  , startup_cvars_(std::move(startup_cvars))
  , next_scene_(launch_.scene)
{
  CHECK_NOTNULL_F(events_.get());
}

PlayerModule::~PlayerModule() = default;

auto PlayerModule::BuildWindowProperties() const -> platform::window::Properties
{
  auto props = HostModule::BuildWindowProperties();
  props.title = launch_.window.title;
  if (launch_.window.mode == LaunchWindowMode::kBorderless) {
    // The desktop mode: no display mode is selected, so no framebuffer size.
    props.flags.full_screen = true;
  } else {
    props.framebuffer_extent = {
      .width = launch_.window.width,
      .height = launch_.window.height,
    };
  }
  return props;
}

auto PlayerModule::OnHostAttached(const observer_ptr<IAsyncEngine> engine)
  -> bool
{
  const auto loader = engine->GetAssetLoader();
  if (!loader) {
    LOG_F(ERROR, "{}: the engine has no asset loader", GetName());
    return false;
  }
  const auto physics = Host().engine->GetModule<physics::PhysicsModule>();
  if (!physics.has_value()) {
    LOG_F(ERROR, "{}: the engine has no physics module", GetName());
    return false;
  }
  physics_ = observer_ptr { &physics->get() };
  // The first session begins as a Play does, and mounts the content itself. A
  // refusal keeps the process up, showing why, so the launcher can fix the
  // mounts and play again.
  RequestSession();

  main_view_id_ = Publisher().GetOrCreateViewId("MainView");
  main_view_state_ = vortex::CompositionView::ViewStateHandle { 1U };

  if (const auto scripting
    = Host().engine->GetModule<scripting::ScriptingModule>()) {
    scripting_ = observer_ptr { &scripting->get() };
    diagnostic_handler_ = scripting_->AddDiagnosticHandler(
      [events = events_](
        const scripting::ScriptDiagnostic& diagnostic) -> void {
        events->Publish("diagnostic", DiagnosticData(diagnostic));
      });
  }

  status_ = fmt::format("Loading {}", next_scene_);
  return true;
}

auto PlayerModule::OnShutdown() noexcept -> void
{
  try {
    ResolvePlay(commands::CommandResult::Failure(
      commands::ExecutionStatus::kCancelled, "the engine is shutting down"));
    Publish(LifecycleState::kStopping);
  } catch (...) {
    // Shutdown continues without the replies.
    play_waiters_.clear();
  }
  if (load_) {
    load_->cancel.Trigger();
    load_.reset();
  }
  gpu_work_lease_.Release();
  if (scripting_) {
    static_cast<void>(scripting_->RemoveDiagnosticHandler(diagnostic_handler_));
    scripting_ = nullptr;
  }
  physics_ = nullptr;
  scene_.reset();
  last_camera_ = {};
  HostModule::OnShutdown();
}

auto PlayerModule::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> registry) noexcept -> void
{
  HostModule::RegisterCommands(registry);
  try {
    static_cast<void>(registry->Register(commands::CommandDefinition {
      .name = std::string(kSessionBeginCommand),
      .label = "Play",
      .help = "Read the launch file again, remount its content and play "
              "its scene, or the scene at the given virtual path",
      .params = {
        commands::CommandParam {
          .name = "scene",
          .type = commands::ParamType::kString,
          .help = "Scene virtual path; the launch file's scene when empty",
          .default_value = commands::ParamValue { std::string {} },
        },
      },
      // Replies once the scene has loaded or failed. The waiting coroutine
      // holds only the shared outcome, never the module.
      .async_handler
      = [this](commands::CommandArgs args,
          commands::CommandContext) -> co::Co<commands::CommandResult> {
        const auto& scene = args.GetString("scene");
        auto started = HandlePlay(
          scene.empty() ? std::nullopt : std::optional<std::string>(scene));
        if (started.status != commands::ExecutionStatus::kOk) {
          co_return started;
        }
        const auto outcome = std::make_shared<PlayOutcome>();
        play_waiters_.push_back(outcome);
        co_await outcome->done;
        co_return outcome->result;
      },
      .result_schema = nlohmann::json {
        { "type", "object" },
        { "properties",
          {
            { "scene", { { "type", "string" } } },
            { "camera", { { "type", "string" } } },
            { "issues", { { "type", "array" } } },
          }, },
      },
    }));
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: command registration failed: {}", GetName(), ex.what());
  }
}

auto PlayerModule::OnSessionBegin(
  const observer_ptr<IAsyncEngine> engine) noexcept -> bool
{
  try {
    const auto nursery = Host().nursery;
    if (!nursery || nursery->GetExecutor() == nullptr) {
      LOG_F(ERROR, "{}: no task nursery to load the scene in", GetName());
      return false;
    }
    session_requested_ = false;
    session_scene_ = next_scene_;
    was_paused_ = false;
    status_ = fmt::format("Loading {}", session_scene_);
    Publish(LifecycleState::kSessionStarted);
    LOG_F(INFO, "{}: session started on '{}'", GetName(), session_scene_);

    load_ = std::make_shared<SessionLoad>();
    nursery->Start(&RunSessionLoad,
      LoadInputs {
        .loader = engine->GetAssetLoader(),
        .compiler = observer_ptr { &engine->GetScriptCompilationService() },
        .events = events_,
        .path_finder = engine->GetPathFinder(),
        .mounts = launch_.mounts,
        .scene_path = session_scene_,
      },
      load_);
    return true;
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: the session could not begin: {}", GetName(), ex.what());
  } catch (...) {
    LOG_F(ERROR, "{}: the session could not begin", GetName());
  }
  load_.reset();
  return false;
}

auto PlayerModule::OnSessionEnd(
  [[maybe_unused]] const observer_ptr<IAsyncEngine> engine) noexcept -> void
{
  try {
    if (load_) {
      // The task stops at its suspension point; a loader callback that
      // fires later only completes the task's own pending block.
      load_->cancel.Trigger();
      load_.reset();
    }
    NotifyMainViewDiscontinuity(vortex::ViewDiscontinuity::kWorldReplacement);
    scene_.reset();
    last_camera_ = {};
    clear_stage_ = true;
    if (!session_failed_) {
      status_ = std::string(kStoppedStatus);
      // A session ended before its scene loaded never produced an outcome.
      ResolvePlay(commands::CommandResult::Failure(
        commands::ExecutionStatus::kCancelled, "the session ended"));
    }
    session_failed_ = false;
    Publish(LifecycleState::kSessionEnded);
    LOG_F(INFO, "{}: session ended", GetName());
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: session end failed: {}", GetName(), ex.what());
  } catch (...) {
    LOG_F(ERROR, "{}: session end failed", GetName());
  }
}

auto PlayerModule::OnFrameStart(
  const observer_ptr<engine::FrameContext> context) -> void
{
  if (clear_stage_) {
    // The scene stays published through the session end hooks; the player
    // shows no scene after a session.
    Stage().Clear();
    clear_stage_ = false;
    LogSessionLeftovers();
  }
  ReportUnknownStartupCVars();
  FinishWithdrawnSession();
  FinishLoad();
  ReportPauseChanges();
  UpdateGpuWorkLease();
  ReportGpuWork();
  ReportStats(*context);
  HostModule::OnFrameStart(context);
}

auto PlayerModule::LogSessionLeftovers() const -> void
{
  // Every session leaves the same counts behind; a growing count is a leak.
  const auto loader = Host().engine->GetAssetLoader();
  const auto input = Host().input_system;
  LOG_F(INFO,
    "{}: after the session: {} input actions, {} mapping contexts, "
    "{} mounted sources",
    GetName(), input ? input->GetActionCount() : 0U,
    input ? input->GetMappingContextCount() : 0U,
    loader ? loader->EnumerateMountedSources().size() : 0U);
}

auto PlayerModule::ReportUnknownStartupCVars() -> void
{
  // Every module registered its variables before the first frame.
  const auto& console = Host().engine->GetConsole();
  for (const auto& name : startup_cvars_) {
    if (!console.FindCVar(name)) {
      LOG_F(WARNING, "--cvar {}: no console variable has this name", name);
    }
  }
  startup_cvars_.clear();
}

auto PlayerModule::HandlePlay(const std::optional<std::string>& scene)
  -> commands::CommandResult
{
  // A Stop earlier in this frame may have withdrawn the last Play.
  FinishWithdrawnSession();
  if (Host().engine->GetSessionState() != IAsyncEngine::SessionState::kNone
    || session_requested_) {
    return commands::CommandResult::Failure(
      commands::ExecutionStatus::kError, "a play session is already running");
  }
  auto current = PlayerLaunch {};
  try {
    current = ReadLaunchFile(launch_path_);
  } catch (const LaunchFileError& ex) {
    return commands::CommandResult::Failure(
      commands::ExecutionStatus::kError, ex.what());
  }
  // Window, control and source mounts belong to the process.
  launch_.mounts = std::move(current.mounts);
  launch_.scene = std::move(current.scene);
  next_scene_ = scene.value_or(launch_.scene);
  RequestSession();
  if (!session_requested_) {
    return commands::CommandResult::Failure(
      commands::ExecutionStatus::kError, "the engine refused a play session");
  }
  return commands::CommandResult::Success();
}

auto PlayerModule::RequestSession() -> void
{
  status_ = fmt::format("Loading {}", next_scene_);
  session_requested_ = Host().engine->BeginSession();
}

auto PlayerModule::FinishWithdrawnSession() -> void
{
  // A session that begins clears the flag in `OnSessionBegin`.
  if (!session_requested_ || Host().engine->IsSessionRequested()) {
    return;
  }
  session_requested_ = false;
  status_ = std::string(kStoppedStatus);
  ResolvePlay(commands::CommandResult::Failure(
    commands::ExecutionStatus::kCancelled, "the session did not begin"));
}

auto PlayerModule::StartPhysics(SessionLoad& load) const -> void
{
  if (!load.scene || !load.physics) {
    return;
  }
  const auto started
    = physics_->StartScenePhysics(*load.scene, load.nodes, *load.physics);
  if (started.has_error()) {
    load.scene.reset();
    load.failure = PhysicsFailure(session_scene_, started.error());
  }
}

auto PlayerModule::FinishLoad() -> void
{
  if (!load_ || !load_->finished) {
    return;
  }
  const auto load = std::exchange(load_, nullptr);
  StartPhysics(*load);
  if (!load->scene) {
    LOG_F(ERROR, "{}: {}", GetName(), load->failure);
    status_ = load->failure;
    session_failed_ = true;
    auto failed = LifecycleData(LifecycleState::kSceneFailed, session_scene_,
      load->failure, load->issues, load->failure_code);
    if (!load->refusal.is_null()) {
      failed["refusal"] = load->refusal;
    }
    events_->Publish("lifecycle", std::move(failed));
    auto failure = commands::CommandResult::Failure(
      commands::ExecutionStatus::kError, load->failure);
    failure.data = LifecycleData(LifecycleState::kSceneFailed, session_scene_,
      {}, load->issues, load->failure_code);
    if (!load->refusal.is_null()) {
      failure.data["refusal"] = load->refusal;
    }
    ResolvePlay(failure);
    Host().engine->EndSession();
    return;
  }
  scene_ = load->scene;
  Stage().Stage(scene_);
  Stage().SetStagedInputContexts(std::move(load->input_contexts));
  with_height_fog_ = IsHeightFogRequested(*scene_);
  with_local_fog_ = HasEnabledLocalFog(*scene_);
  status_.clear();
  Publish(LifecycleState::kSceneLoaded, {}, load->issues);
  for (const auto& diagnostic : load->diagnostics) {
    events_->Publish("diagnostic", DiagnosticData(diagnostic));
  }
  const auto camera = scene_->ActiveCamera();
  const auto camera_name
    = camera.has_value() ? camera->GetName() : std::string {};
  LOG_F(INFO, "{}: scene '{}' loaded with {} issue(s), viewed through '{}'",
    GetName(), session_scene_, load->issues.size(), camera_name);
  auto loaded = LifecycleData(
    LifecycleState::kSceneLoaded, session_scene_, {}, load->issues);
  loaded["camera"] = camera_name;
  ResolvePlay(commands::CommandResult::Success(
    fmt::format("playing {} through '{}'", session_scene_, camera_name),
    std::move(loaded)));
}

auto PlayerModule::ReportPauseChanges() -> void
{
  const auto& engine = Host().engine;
  if (engine->GetSessionState() == IAsyncEngine::SessionState::kNone) {
    was_paused_ = false;
    return;
  }
  const auto paused = engine->IsPaused();
  if (paused != was_paused_) {
    was_paused_ = paused;
    Publish(paused ? LifecycleState::kPaused : LifecycleState::kResumed);
  }
}

auto PlayerModule::ResolvePlay(const commands::CommandResult& result) -> void
{
  for (const auto& waiter : std::exchange(play_waiters_, {})) {
    waiter->result = result;
    waiter->done.Trigger();
  }
}

auto PlayerModule::Publish(const LifecycleState state,
  const std::string_view message,
  const std::span<const instantiation::SceneInstantiationIssue> issues,
  const std::string_view code) -> void
{
  events_->Publish(
    "lifecycle", LifecycleData(state, session_scene_, message, issues, code));
}

auto PlayerModule::UpdateGpuWorkLease() -> void
{
  // A remote client subscribed to `gpu_work` holds the timeline lease.
  const bool wanted = events_->HasInterest("gpu_work");
  if (!wanted) {
    gpu_work_lease_.Release();
    return;
  }
  if (gpu_work_lease_.IsActive()) {
    return;
  }
  if (const auto renderer = ResolveRenderer()) {
    gpu_work_lease_ = renderer->GetDiagnosticsService().AcquireGpuTimeline();
    gpu_work_revision_ = 0U;
  }
}

auto PlayerModule::ReportStats(const engine::FrameContext& context) -> void
{
  if (!events_->HasInterest(kStatsTopic)) {
    reported_fps_.reset();
    return;
  }
  // The engine's frame rate is sampled and held, so it changes a few times a
  // second at most; whole frames per second are all a status shows.
  const auto fps = static_cast<std::uint32_t>(
    std::lround(context.GetModuleTimingData().current_fps));
  if (reported_fps_ == fps) {
    return;
  }
  reported_fps_ = fps;
  events_->Publish(kStatsTopic, StatsData(fps));
}

auto PlayerModule::ReportGpuWork() -> void
{
  if (!gpu_work_lease_.IsActive()) {
    return;
  }
  const auto renderer = ResolveRenderer();
  if (!renderer) {
    return;
  }
  const auto summary
    = renderer->GetDiagnosticsService().GetLatestGpuWorkSummary();
  if (summary && summary->revision != gpu_work_revision_) {
    gpu_work_revision_ = summary->revision;
    events_->Publish("gpu_work", GpuWorkData(*summary));
  }
}

auto PlayerModule::NotifyMainViewDiscontinuity(
  const vortex::ViewDiscontinuity reason) -> void
{
  if (const auto renderer = ResolveRenderer()) {
    // An unknown view (never published) has no exposure to restart.
    static_cast<void>(
      renderer->NotifyViewDiscontinuity(main_view_state_, reason));
  }
}

auto PlayerModule::BuildViews(
  engine::FrameContext& /*context*/, host::HostViews& views) -> void
{
  if (!scene_ || Stage().TryGetScene().get() != scene_.get()) {
    return;
  }
  const auto camera = scene_->ActiveCamera();
  if (!camera.has_value()) {
    status_ = "The scene has no active camera.";
    return;
  }
  const auto window = Window();
  if (!window || !window->GetWindow()) {
    return;
  }
  const auto extent = window->GetWindow()->Size();
  if (extent.width == 0U || extent.height == 0U) {
    return;
  }
  if (last_camera_.IsAlive()
    && last_camera_.GetHandle() != camera->GetHandle()) {
    NotifyMainViewDiscontinuity(vortex::ViewDiscontinuity::kCameraCut);
  }
  last_camera_ = *camera;
  status_.clear();

  auto view = View {};
  view.viewport = ViewPort {
    .top_left_x = 0.0F,
    .top_left_y = 0.0F,
    .width = static_cast<float>(extent.width),
    .height = static_cast<float>(extent.height),
    .min_depth = 0.0F,
    .max_depth = 1.0F,
  };
  auto main_view
    = vortex::CompositionView::ForScene(main_view_id_, view, *camera);
  main_view.name = "MainView";
  main_view.view_state_handle = main_view_state_;
  main_view.with_atmosphere = true;
  main_view.with_height_fog = with_height_fog_;
  main_view.with_local_fog = with_local_fog_;
  views.views.push_back(std::move(main_view));
  views.main = main_view_id_;
}

auto PlayerModule::RetainInactiveView(const ViewId view_id) const noexcept
  -> bool
{
  // The main view's state and framebuffers outlive sessions.
  return view_id == main_view_id_;
}

auto PlayerModule::OnGuiUpdate(const observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  co_await HostModule::OnGuiUpdate(context);
  const auto imgui = ResolveImGuiModule();
  if (status_.empty() || !imgui || !imgui->IsFrameActive()
    || imgui->GetImGuiContext() == nullptr) {
    co_return;
  }
  ImGui::SetCurrentContext(imgui->GetImGuiContext());
  DrawStatus();
}

auto PlayerModule::DrawStatus() -> void
{
  const auto* viewport = ImGui::GetMainViewport();
  const auto center = ImVec2 {
    viewport->WorkPos.x + (viewport->WorkSize.x * 0.5F),
    viewport->WorkPos.y + (viewport->WorkSize.y * 0.5F),
  };
  ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2 { 0.5F, 0.5F });
  constexpr auto kFlags = static_cast<ImGuiWindowFlags>(
    static_cast<unsigned>(ImGuiWindowFlags_NoDecoration)
    | static_cast<unsigned>(ImGuiWindowFlags_AlwaysAutoResize)
    | static_cast<unsigned>(ImGuiWindowFlags_NoSavedSettings)
    | static_cast<unsigned>(ImGuiWindowFlags_NoFocusOnAppearing)
    | static_cast<unsigned>(ImGuiWindowFlags_NoNav)
    | static_cast<unsigned>(ImGuiWindowFlags_NoInputs));
  if (ImGui::Begin("##PlayerStatus", nullptr, kFlags)) {
    ImGui::TextUnformatted(status_.c_str());
  }
  ImGui::End();
}

} // namespace oxygen::player
