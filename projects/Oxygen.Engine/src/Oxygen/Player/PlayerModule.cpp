//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <imgui.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/HostModule.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/Host/HostWindow.h>
#include <Oxygen/ImGui/ImGuiModule.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/Platform/Window.h>
#include <Oxygen/Player/GameRoute.h>
#include <Oxygen/Player/IPlayerListener.h>
#include <Oxygen/Player/LaunchFile.h>
#include <Oxygen/Player/LoadingBar.h>
#include <Oxygen/Player/PlaySession.h>
#include <Oxygen/Player/PlayerModule.h>
#include <Oxygen/Player/Protocol/PlayCommand.h>
#include <Oxygen/Replay/ReplayModule.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsService.h>
#include <Oxygen/Vortex/Diagnostics/GpuWorkSummary.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Types/ExposureTransition.h>

namespace oxygen::player {

namespace {

  //! Whether the scene has fog now. A script can change it at any time.
  auto HasHeightFog(const scene::Scene& scene) -> bool
  {
    const auto environment = scene.GetEnvironment();
    if (environment == nullptr) {
      return false;
    }
    const auto fog = environment->TryGetSystem<scene::environment::Fog>();
    return fog && fog->IsEnabled() && fog->GetRenderInMainPass();
  }

  //! Shows `text` in the middle of the window, on as many lines as it needs.
  auto DrawStatus(const std::string& text) -> void
  {
    constexpr auto kWidestLine = 0.8F; // of the window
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
      ImGui::PushTextWrapPos(viewport->WorkSize.x * kWidestLine);
      ImGui::TextUnformatted(text.c_str());
      ImGui::PopTextWrapPos();
    }
    ImGui::End();
  }

} // namespace

PlayerModule::PlayerModule(const host::HostContext& host,
  LaunchFile launch_file, std::string window_title,
  std::shared_ptr<IPlayerListener> listener)
  : HostModule(host)
  , launch_file_(std::move(launch_file))
  , window_title_(std::move(window_title))
  , listener_(std::move(listener))
{
  CHECK_NOTNULL_F(listener_.get());
}

PlayerModule::~PlayerModule() = default;

//=== Playing ===------------------------------------------------------------//

auto PlayerModule::Play(const std::string& scene)
  -> Result<std::shared_ptr<PlaySession>, std::string>
{
  auto stop = GameRoute::Stop {};
  stop.scene = scene;
  return PlayStop(std::move(stop));
}

//! Without a scene, it is the first one of the launch file.
auto PlayerModule::PlayStop(GameRoute::Stop stop)
  -> Result<std::shared_ptr<PlaySession>, std::string>
{
  // A "stop" earlier in this frame may have withdrawn the last session.
  EndWithdrawnSession();
  const auto is_waiting
    = session_ && session_->GetState() == PlaySession::State::kWaiting;
  if (is_waiting
    || Host().engine->GetSessionState() != IAsyncEngine::SessionState::kNone) {
    return Err(std::string("a play session is already running"));
  }
  auto content = launch_file_.ReadContent();
  if (!content) {
    launch_problem_ = content.error();
    LOG_F(ERROR, "{}: {}", GetName(), launch_problem_);
    return Err(launch_problem_);
  }
  if (stop.scene.empty()) {
    stop.scene = content->scene;
  }
  if (!stop.place) {
    stop.place = PlaceOf(*content, stop.scene);
  }
  if (!Host().engine->BeginSession()) {
    return Err(std::string("the engine refused a play session"));
  }
  launch_problem_.clear();
  content->scene = stop.scene;
  LeaveRoute();
  Arrive(std::move(stop));
  session_ = std::make_shared<PlaySession>(std::move(content).value());
  return Ok(session_);
}

auto PlayerModule::PresentStart() const -> replay::SceneStart
{
  return ToSceneStart(route_.Present());
}

auto PlayerModule::PlayFrom(const replay::SceneStart& start)
  -> Result<void, std::string>
{
  if (auto session = PlayStop(FromSceneStart(start)); !session) {
    return Err(std::move(session).error());
  }
  return Result<void, std::string>::Ok();
}

auto PlayerModule::PlayNext(GameRoute::Stop stop) -> commands::CommandResult
{
  auto answer = stop.scene.empty() ? std::string { "the game begins anew" }
                                   : fmt::format("'{}' comes next", stop.scene);
  after_session_ = std::move(stop);
  goes_on_ = false;
  Host().engine->EndSession();
  return commands::CommandResult::Success(std::move(answer));
}

auto PlayerModule::BeginNextSession() -> void
{
  if (Host().engine->GetSessionState() != IAsyncEngine::SessionState::kNone) {
    return;
  }
  if (auto next = std::exchange(after_session_, std::nullopt)) {
    // What goes wrong is in the log and in the window.
    static_cast<void>(PlayStop(*std::move(next)));
  } else if (goes_on_) {
    goes_on_ = false;
    SwapToNext();
  }
}

//=== Levels ===-------------------------------------------------------------//

auto PlayerModule::IsWatched() const -> bool
{
  return replay_ != nullptr
    && replay_->GetMode() == replay::ReplayModule::Mode::kWatching;
}

/*!
 The launch file is read again, so a level that has come since then is found.
*/
auto PlayerModule::Win(nlohmann::json brought) -> commands::CommandResult
{
  if (route_.Next()) {
    return commands::CommandResult::Success("the game goes on already");
  }
  const auto content = launch_file_.ReadContent();
  if (!content || !route_.Win(content->next_levels, std::move(brought))) {
    return commands::CommandResult::Success("this was the last level");
  }
  LOG_F(INFO, "{}: '{}' is won, and '{}' comes next", GetName(),
    route_.Present().scene, route_.Next()->scene);
  return commands::CommandResult::Success(
    fmt::format("'{}' comes next", route_.Next()->scene));
}

auto PlayerModule::GoToNextLevel() -> commands::CommandResult
{
  auto result = Win(nlohmann::json::object());
  return route_.Next() ? std::move(result) : PlayNext({});
}

auto PlayerModule::GoOnIn(const replay::SceneStart& start) -> void
{
  route_.GoTo(FromSceneStart(start));
  replay_goes_on_ = true;
}

//! Shorter than that, a loading screen would look like a fault.
auto PlayerModule::Arrive(GameRoute::Stop stop) -> void
{
  constexpr auto kShortest = std::chrono::milliseconds { 2500 };
  route_.Arrive(std::move(stop));
  replay_goes_on_ = false;
  loading_screen_.reset();
  if (!route_.Present().loads.empty()) {
    loading_screen_ = LoadingScreen {
      .stays_until = std::chrono::steady_clock::now() + kShortest,
      .counts_before = {},
    };
  }
}

//! Nobody plays any more, so nothing comes next, and nothing is shown.
auto PlayerModule::LeaveRoute() -> void
{
  route_.CallOff();
  loading_screen_.reset();
  goes_on_ = false;
  is_swapping_ = false;
  if (coming_) {
    std::exchange(coming_, nullptr)->End();
  }
}

auto PlayerModule::SessionServices() -> PlaySession::Services
{
  const auto engine = Host().engine;
  return {
    .loader = engine->GetAssetLoader(),
    .compiler = observer_ptr { &engine->GetScriptCompilationService() },
    .physics = physics_,
    .path_finder = engine->GetPathFinder(),
    .on_late_diagnostic
    = [listener = listener_](const scripting::ScriptDiagnostic& diagnostic)
      -> void { listener->OnScriptDiagnostic(diagnostic); },
  };
}

/*!
 There is one rule for all of them, loading screens too: the next scene is
 loaded behind the one that is shown, and then takes its place. Who watches a
 game goes on when the player did so then.
*/
auto PlayerModule::UpdateRoute() -> void
{
  if (!route_.Next() || goes_on_ || (IsWatched() && !replay_goes_on_)
    || !session_ || session_->GetState() != PlaySession::State::kPlaying) {
    return;
  }
  if (!coming_) {
    // What is mounted stays: the scene that is shown lives from it.
    coming_ = std::make_shared<PlaySession>(GameContent {
      .mounts = {}, .scene = route_.Next()->scene, .next_levels = {} });
    if (loading_screen_) {
      loading_screen_->counts_before
        = Host().engine->GetAssetLoader()->GetLoadCounts();
    }
    coming_->Prepare(*Host().nursery, SessionServices());
    return;
  }
  const auto is_prepared = coming_->IsPrepared();
  if (loading_screen_) {
    UpdateLoadingScreen(is_prepared);
    const auto is_skipped = replay_ != nullptr && replay_->IsPreparing();
    if (!is_skipped
      && std::chrono::steady_clock::now() < loading_screen_->stays_until) {
      return;
    }
  }
  if (is_prepared) {
    goes_on_ = true;
    is_swapping_ = true;
    Host().engine->EndSession();
  }
}

/*!
 The files are most of the work. The rest is to build the scene, and to compile
 its scripts.
*/
auto PlayerModule::UpdateLoadingScreen(const bool is_prepared) -> void
{
  constexpr auto kPartOfFiles = 0.9F;
  const auto now = Host().engine->GetAssetLoader()->GetLoadCounts();
  const auto& before = loading_screen_->counts_before;
  const auto begun = static_cast<float>(now.begun - before.begun);
  const auto ended
    = static_cast<float>(now.ended - std::min(before.ended, now.ended));
  auto progress = 0.0F;
  if (is_prepared) {
    progress = 1.0F;
  } else if (begun > 0.0F) {
    progress = kPartOfFiles * std::min(1.0F, ended / begun);
  }
  loading_screen_->progress = std::max(loading_screen_->progress, progress);
}

//! The session of the last scene has ended, and the next one is ready.
auto PlayerModule::SwapToNext() -> void
{
  session_ = std::exchange(coming_, nullptr);
  Arrive(*route_.Next());
  if (!Host().engine->BeginSession()) {
    LOG_F(ERROR, "{}: the engine refused to go on in '{}'", GetName(),
      session_->ScenePath());
  }
}

auto PlayerModule::RegisterLevelCommands(commands::CommandRegistry& registry)
  -> void
{
  using commands::CommandArgs;
  using commands::CommandAvailability;
  using commands::CommandContext;
  using commands::CommandResult;
  const auto while_played
    = [this](const CommandContext&) -> CommandAvailability {
    return { .enabled
      = Host().engine->GetSessionState() != IAsyncEngine::SessionState::kNone,
      .reason = "nothing is played" };
  };
  static_cast<void>(registry.Register({
    .name = "ngin.session.restart",
    .label = "Restart",
    .help = "Play the scene anew, from its beginning",
    .availability = while_played,
    .handler = [this](const CommandArgs&, const CommandContext&)
      -> CommandResult { return PlayNext(route_.Present()); },
  }));
  static_cast<void>(registry.Register({
    .name = "ngin.level.won",
    .label = "Win the Level",
    .help = "The level is won, and the game goes on to the next one",
    .params = { {
      .name = "brought",
      .type = commands::ParamType::kString,
      .help = "What the next level gets from this one, as a JSON object",
      .default_value = commands::ParamValue { std::string { "{}" } },
    } },
    .availability = while_played,
    .handler
    = [this](const CommandArgs& args, const CommandContext&) -> CommandResult {
      auto brought
        = nlohmann::json::parse(args.GetString("brought"), nullptr, false);
      if (!brought.is_object()) {
        return CommandResult::Failure(
          commands::ExecutionStatus::kInvalidArguments,
          "what the next level gets must be a JSON object");
      }
      return Win(std::move(brought));
    },
  }));
  static_cast<void>(registry.Register({
    .name = "ngin.level.next",
    .label = "Next Level",
    .help = "Play the next level of the launch file; after the last one, the "
            "first one again, as a new game",
    .availability = while_played,
    .handler = [this](const CommandArgs&, const CommandContext&)
      -> CommandResult { return GoToNextLevel(); },
  }));
  static_cast<void>(registry.Register({
    .name = "ngin.level.brought",
    .label = "What the Level Has Got",
    .help = "What the present level has got from the one before",
    .handler
    = [this](const CommandArgs&, const CommandContext&) -> CommandResult {
      const auto& brought = route_.Present().brought;
      return CommandResult::Success(brought.dump(), brought);
    },
  }));
}

auto PlayerModule::OnSessionBegin(
  [[maybe_unused]] const observer_ptr<IAsyncEngine> engine) noexcept -> bool
{
  if (!session_ || session_->GetState() != PlaySession::State::kWaiting) {
    LOG_F(ERROR, "{}: nobody has asked it to play", GetName());
    return false;
  }
  try {
    const auto nursery = Host().nursery;
    CHECK_NOTNULL_F(nursery.get(), "the host has a nursery while it runs");
    session_->Begin(*nursery, SessionServices());
    reported_pause_ = false;
    listener_->OnSessionStarted(*session_);
    LOG_F(
      INFO, "{}: session started on '{}'", GetName(), session_->ScenePath());
    return true;
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: the session could not begin: {}", GetName(), ex.what());
  } catch (...) {
    LOG_F(ERROR, "{}: the session could not begin", GetName());
  }
  session_->End();
  LeaveRoute();
  return false;
}

auto PlayerModule::OnSessionEnd(
  [[maybe_unused]] const observer_ptr<IAsyncEngine> engine) noexcept -> void
{
  try {
    session_->End();
    if (!goes_on_) {
      LeaveRoute();
    }
    last_camera_ = {};
    NotifyDiscontinuity(vortex::ViewDiscontinuity::kWorldReplacement);
    listener_->OnSessionEnded(*session_);
    LOG_F(INFO, "{}: session ended", GetName());
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: session end failed: {}", GetName(), ex.what());
  } catch (...) {
    LOG_F(ERROR, "{}: session end failed", GetName());
  }
}

auto PlayerModule::EndWithdrawnSession() -> void
{
  if (session_ && session_->GetState() == PlaySession::State::kWaiting
    && !Host().engine->IsSessionRequested()) {
    session_->End();
    LeaveRoute();
  }
}

auto PlayerModule::UpdateSession() -> void
{
  if (!session_ || !session_->Update()) {
    return;
  }
  is_swapping_ = false;
  listener_->OnSessionDecided(*session_);
  if (const auto& failure = session_->Failure()) {
    LOG_F(ERROR, "{}: {}", GetName(), failure->message);
    Host().engine->EndSession();
    return;
  }
  Stage().Stage(session_->Scene());
  Stage().SetStagedInputContexts(session_->TakeInputContexts());
  for (const auto& diagnostic : session_->ScriptDiagnostics()) {
    listener_->OnScriptDiagnostic(diagnostic);
  }
  LOG_F(INFO, "{}: scene '{}' plays with {} issue(s)", GetName(),
    session_->ScenePath(), session_->Issues().size());
}

auto PlayerModule::ClearStage() -> void
{
  if (is_swapping_) {
    return;
  }
  // The scene stays published until all modules have ended the session.
  if (!Stage().TryGetScene() || (session_ && session_->Scene())) {
    return;
  }
  Stage().Clear();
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

//=== A module of the engine ===---------------------------------------------//

auto PlayerModule::SecondsOfTick() const -> float
{
  return std::chrono::duration<float> {
    Host().engine->GetSimulationClock().GetFixedTimestep().get(),
  }
    .count();
}

auto PlayerModule::GetReplayControls() const
  -> std::optional<imgui::ReplayControlsState>
{
  if (replay_ == nullptr) {
    return std::nullopt;
  }
  const auto step = SecondsOfTick();
  return imgui::ReplayControlsState {
    .is_watching = IsWatched(),
    .can_watch = replay_->CanWatch(),
    .is_preparing = replay_->IsPreparing(),
    .seconds = static_cast<float>(replay_->GetTicks()) * step,
    .total_seconds
    = static_cast<float>(replay_->GetWatched().ticks.size()) * step,
  };
}

auto PlayerModule::BuildWindowProperties() const -> platform::window::Properties
{
  auto properties = HostModule::BuildWindowProperties();
  properties.title = window_title_;
  return properties;
}

auto PlayerModule::OnHostAttached(const observer_ptr<IAsyncEngine> engine)
  -> bool
{
  if (!engine->GetAssetLoader()) {
    LOG_F(ERROR, "{}: the engine has no asset loader", GetName());
    return false;
  }
  const auto physics = Host().engine->GetModule<physics::PhysicsModule>();
  if (!physics) {
    LOG_F(ERROR, "{}: the engine has no physics module", GetName());
    return false;
  }
  physics_ = observer_ptr { &physics->get() };
  if (const auto scripting
    = Host().engine->GetModule<scripting::ScriptingModule>()) {
    scripting_ = observer_ptr { &scripting->get() };
    diagnostic_handler_ = scripting_->AddDiagnosticHandler(
      [this](const scripting::ScriptDiagnostic& diagnostic) -> void {
        listener_->OnScriptDiagnostic(diagnostic);
      });
  }
  if (const auto replay = Host().engine->GetModule<replay::ReplayModule>()) {
    replay_ = observer_ptr { &replay->get() };
  }
  main_view_id_ = Publisher().GetOrCreateViewId("MainView");

  // The start is a "play" too. When it is refused, the player stays and says
  // why, so the launch file can be corrected and played again.
  static_cast<void>(Play());
  return true;
}

auto PlayerModule::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> registry) noexcept -> void
{
  HostModule::RegisterCommands(registry);
  try {
    RegisterPlayCommand(*registry,
      [this](const std::string& scene)
        -> Result<std::shared_ptr<PlaySession>, std::string> {
        return Play(scene);
      });
    RegisterLevelCommands(*registry);
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: command registration failed: {}", GetName(), ex.what());
  }
}

auto PlayerModule::OnFrameStart(
  const observer_ptr<engine::FrameContext> context) -> void
{
  ClearStage();
  EndWithdrawnSession();
  BeginNextSession();
  UpdateSession();
  UpdateRoute();
  ReportPause();
  listener_->OnFrameRate(context->GetModuleTimingData().current_fps);
  ReportGpuWork();
  HostModule::OnFrameStart(context);
}

auto PlayerModule::OnShutdown() noexcept -> void
{
  if (session_) {
    session_->End();
  }
  LeaveRoute();
  try {
    listener_->OnStopping();
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: could not say that it stops: {}", GetName(), ex.what());
  }
  gpu_work_lease_.Release();
  if (scripting_) {
    static_cast<void>(scripting_->RemoveDiagnosticHandler(diagnostic_handler_));
    scripting_ = nullptr;
  }
  physics_ = nullptr;
  replay_ = nullptr;
  last_camera_ = {};
  HostModule::OnShutdown();
}

auto PlayerModule::ReportPause() -> void
{
  if (!session_
    || Host().engine->GetSessionState() == IAsyncEngine::SessionState::kNone) {
    return;
  }
  const auto is_paused = Host().engine->IsPaused();
  if (is_paused == reported_pause_) {
    return;
  }
  reported_pause_ = is_paused;
  if (is_paused) {
    listener_->OnSessionPaused(*session_);
  } else {
    listener_->OnSessionResumed(*session_);
  }
}

auto PlayerModule::ReportGpuWork() -> void
{
  const auto renderer = ResolveRenderer();
  if (!renderer || !listener_->WantsGpuWork()) {
    gpu_work_lease_.Release();
    return;
  }
  auto& diagnostics = renderer->GetDiagnosticsService();
  if (!gpu_work_lease_.IsActive()) {
    gpu_work_lease_ = diagnostics.AcquireGpuTimeline();
    reported_gpu_work_ = 0U;
  }
  const auto summary = diagnostics.GetLatestGpuWorkSummary();
  if (summary && summary->revision != reported_gpu_work_) {
    reported_gpu_work_ = summary->revision;
    listener_->OnGpuWork(*summary);
  }
}

//=== The window ===---------------------------------------------------------//

auto PlayerModule::BuildViews(
  engine::FrameContext& /*context*/, host::HostViews& views) -> void
{
  const auto scene = Stage().TryGetScene();
  if (!scene || !session_ || session_->Scene().get() != scene.get()) {
    return;
  }
  const auto camera = scene->ActiveCamera();
  const auto window = Window();
  if (!camera || !window || !window->GetWindow()) {
    return;
  }
  const auto extent = window->GetWindow()->Size();
  if (extent.width == 0U || extent.height == 0U) {
    return;
  }
  if (last_camera_.IsAlive()
    && last_camera_.GetHandle() != camera->GetHandle()) {
    NotifyDiscontinuity(vortex::ViewDiscontinuity::kCameraCut);
  }
  last_camera_ = *camera;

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
  main_view.view_state_handle = kMainViewState;
  main_view.with_atmosphere = true;
  main_view.with_height_fog = HasHeightFog(*scene);
  // The renderer looks for the volumes itself, and draws none when there are
  // none.
  main_view.with_local_fog = true;
  views.views.push_back(std::move(main_view));
  views.main = main_view_id_;
}

auto PlayerModule::RetainInactiveView(const ViewId view_id) const noexcept
  -> bool
{
  // The view keeps its size and its textures for the next session.
  return view_id == main_view_id_;
}

auto PlayerModule::NotifyDiscontinuity(const vortex::ViewDiscontinuity reason)
  -> void
{
  if (const auto renderer = ResolveRenderer()) {
    // A view that was never published has no history to end.
    static_cast<void>(
      renderer->NotifyViewDiscontinuity(kMainViewState, reason));
  }
}

auto PlayerModule::Status() const -> std::string
{
  if (!launch_problem_.empty()) {
    return launch_problem_;
  }
  if (!session_) {
    return {};
  }
  if (const auto& failure = session_->Failure()) {
    return failure->message;
  }
  switch (session_->GetState()) {
  case PlaySession::State::kWaiting:
  case PlaySession::State::kLoading:
    return fmt::format("Loading {}", session_->ScenePath());
  case PlaySession::State::kPlaying:
    return session_->Scene()->ActiveCamera()
      ? ""
      : "The scene has no active camera.";
  case PlaySession::State::kFailed:
  case PlaySession::State::kEnded:
    break;
  }
  return "Stopped. Press Play to run the scene again.";
}

auto PlayerModule::OnGuiUpdate(const observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  co_await HostModule::OnGuiUpdate(context);
  const auto imgui = ResolveImGuiModule();
  if (!imgui || !imgui->IsFrameActive()
    || imgui->GetImGuiContext() == nullptr) {
    co_return;
  }
  ImGui::SetCurrentContext(imgui->GetImGuiContext());
  if (const auto status = Status(); !status.empty()) {
    DrawStatus(status);
  }
  if (loading_screen_) {
    DrawLoadingBar(loading_screen_->progress);
  }
  // Who hides the toolbar wants a clean picture.
  if (replay_ != nullptr && UiTopInset() > 0.0F) {
    replay_panel_.Draw(*replay_, SecondsOfTick());
  }
}

} // namespace oxygen::player
