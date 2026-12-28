//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <exception>
#include <memory>
#include <string>
#include <utility>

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
#include <Oxygen/Player/IPlayerListener.h>
#include <Oxygen/Player/LaunchFile.h>
#include <Oxygen/Player/PlaySession.h>
#include <Oxygen/Player/PlayerModule.h>
#include <Oxygen/Player/Protocol/PlayCommand.h>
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
  if (!scene.empty()) {
    content->scene = scene;
  }
  if (!Host().engine->BeginSession()) {
    return Err(std::string("the engine refused a play session"));
  }
  launch_problem_.clear();
  session_ = std::make_shared<PlaySession>(std::move(content).value());
  return Ok(session_);
}

auto PlayerModule::OnSessionBegin(
  const observer_ptr<IAsyncEngine> engine) noexcept -> bool
{
  if (!session_ || session_->GetState() != PlaySession::State::kWaiting) {
    LOG_F(ERROR, "{}: nobody has asked it to play", GetName());
    return false;
  }
  try {
    const auto nursery = Host().nursery;
    CHECK_NOTNULL_F(nursery.get(), "the host has a nursery while it runs");
    session_->Begin(*nursery,
      PlaySession::Services {
        .loader = engine->GetAssetLoader(),
        .compiler = observer_ptr { &engine->GetScriptCompilationService() },
        .physics = physics_,
        .path_finder = engine->GetPathFinder(),
        .on_late_diagnostic
        = [listener = listener_](const scripting::ScriptDiagnostic& diagnostic)
          -> void { listener->OnScriptDiagnostic(diagnostic); },
      });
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
  return false;
}

auto PlayerModule::OnSessionEnd(
  [[maybe_unused]] const observer_ptr<IAsyncEngine> engine) noexcept -> void
{
  try {
    session_->End();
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
  }
}

auto PlayerModule::UpdateSession() -> void
{
  if (!session_ || !session_->Update()) {
    return;
  }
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
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: command registration failed: {}", GetName(), ex.what());
  }
}

auto PlayerModule::OnFrameStart(
  const observer_ptr<engine::FrameContext> context) -> void
{
  ClearStage();
  EndWithdrawnSession();
  UpdateSession();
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
  if (const auto status = Status(); !status.empty()) {
    ImGui::SetCurrentContext(imgui->GetImGuiContext());
    DrawStatus(status);
  }
}

} // namespace oxygen::player
