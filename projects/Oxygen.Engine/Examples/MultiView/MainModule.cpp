//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "DemoShell/DemoShell.h"
#include "DemoShell/PanelCommands.h"
#include "DemoShell/Runtime/DemoModuleBase.h"
#include "DemoShell/Runtime/SceneActivationPolicy.h"
#include "MultiView/MainModule.h"
#include "MultiView/Panes.h"
#include "MultiView/Scenario.h"
#include "MultiView/ScenarioCatalog.h"
#include "MultiView/ScenarioPanel.h"
#include "MultiView/Story.h"
#include "MultiView/ViewSelection.h"
#include <fmt/format.h>
#include <imgui.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/HostModule.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/Host/HostWindow.h>
#include <Oxygen/ImGui/ImGuiModule.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Window.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Types/ExposureTransition.h>

namespace oxygen::examples::multiview {

MainModule::MainModule(
  const host::HostContext& host, const std::size_t scenario)
  : DemoModuleBase(host)
{
  shown_.index = scenario;
}

MainModule::~MainModule() = default;

auto MainModule::BuildWindowProperties() const -> platform::window::Properties
{
  auto properties = DemoModuleBase::BuildWindowProperties();
  properties.title = "Oxygen :: Examples :: MultiView";
  properties.extent = platform::window::ExtentT {
    .width = 2'560U,
    .height = 1'400U,
  };
  return properties;
}

// Attaching only builds the shell and the first scene; running out of memory
// there is not recoverable.
// NOLINTNEXTLINE(bugprone-exception-escape)
auto MainModule::OnAttachedImpl(
  const observer_ptr<IAsyncEngine> /*engine*/) noexcept
  -> std::unique_ptr<DemoShell>
{
  auto shell = std::make_unique<DemoShell>();
  auto config = MakeShellConfig();
  // A scenario brings its own light, sky and exposure.
  config.force_environment_override = false;
  config.scene_activation_policy = SceneActivationPolicy::kExperimentOwned;
  config.panel_config = {
    .camera_controls = true,
    .ground_grid = false,
  };
  CHECK_F(shell->Initialize(config), "The shell of MultiView failed");
  RegisterCommands(*shell);
  StageScenario(shown_.index);
  return shell;
}

auto MainModule::RegisterCommands(DemoShell& shell) -> void
{
  auto& commands = *shell.GetPanelCommands();
  auto names = std::vector<std::string> {};
  for (const auto& entry : AllScenarios()) {
    names.emplace_back(entry.name);
  }
  commands.AddEnum(std::string { kScenarioCommand }, "Scenario",
    "Show another scenario", std::move(names),
    [this](const std::size_t scenario) -> void { StageScenario(scenario); });
  commands.AddInt(
    std::string { kStepCommand }, "Step of the Story",
    "Hold the story at a step, from 1; 0 lets it go on",
    [this](const int step) -> void {
      const auto story = shown_.scenario != nullptr
        ? shown_.scenario->GetStory()
        : observer_ptr<Story> {};
      if (story == nullptr) {
        return;
      }
      if (step == 0) {
        story->GoOn();
      } else {
        story->HoldAt(static_cast<std::size_t>(step) - 1U);
      }
    },
    0);
  commands.AddText(std::string { kOnlyCommand }, "Only One View",
    "Draw the view with this name alone, to compare it with itself beside "
    "others; an empty name draws all",
    [this](const std::string& name) -> void { only_ = name; });

  CHECK_F(shell.RegisterPanel(std::make_shared<ScenarioPanel>(
    shell.GetPanelCommands(), shell.GetCameraRig(),
    [this] -> ScenarioPanel::Shown { return DescribeShown(); })));
}

auto MainModule::DescribeShown() const -> ScenarioPanel::Shown
{
  return {
    .scenario = shown_.index,
    .story = shown_.scenario != nullptr
      ? observer_ptr<const Story> { shown_.scenario->GetStory().get() }
      : nullptr,
    .views = choice_,
    .only = only_,
  };
}

auto MainModule::StageScenario(const std::size_t scenario) -> void
{
  auto scene
    = std::make_shared<scene::Scene>(std::string { GetName() } + ".Scene");
  Stage().Stage(scene);
  staged_ = {
    .index = scenario,
    .scenario = AllScenarios()[scenario].make(
      {
        .engine = Host().engine,
        .gfx = Host().gfx_weak,
        .view_id = [this](const std::string_view name) -> ViewId {
          return Publisher().GetOrCreateViewId(name);
        },
      },
      *scene),
  };
  Stage().SetStagedMainCamera(staged_.scenario->MainCamera());
}

auto MainModule::OnScenePublished(engine::FrameContext& context) -> void
{
  DemoModuleBase::OnScenePublished(context);
  shown_ = std::move(staged_);
  shown_for_ = {};
  staged_ = {};
  only_.clear();
  if (const auto window = Window() ? Window()->GetWindow() : nullptr) {
    window->SetTitle(fmt::format("Oxygen :: Examples :: MultiView :: {}",
      AllScenarios()[shown_.index].name));
  }
}

auto MainModule::OnShutdown() noexcept -> void
{
  views_.clear();
  shown_.scenario.reset();
  staged_.scenario.reset();
  Stage().Clear();
  DemoModuleBase::OnShutdown();
}

auto MainModule::OnSceneMutation(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  if (shown_.scenario != nullptr) {
    const auto step = Seconds { context->GetGameDeltaTime().get() };
    if (const auto story = shown_.scenario->GetStory();
      story != nullptr && story->Advance(step)) {
      shown_.scenario->BeginStep(story->Current());
    }
    shown_.scenario->Animate(step);

    // The first frames have no shapes yet, since these come to the GPU first.
    constexpr auto kUntilShapesAreThere = Seconds { 0.25F };
    const auto before = std::exchange(shown_for_, shown_for_ + step);
    if (before < kUntilShapesAreThere && shown_for_ >= kUntilShapesAreThere) {
      MeasureAnew();
    }
  }
  co_await DemoModuleBase::OnSceneMutation(context);
}

auto MainModule::MeasureAnew() const -> void
{
  const auto renderer = ResolveRenderer();
  for (const auto& [view, _] : views_) {
    const auto& exposure = view.render_settings.exposure;
    if (renderer != nullptr && exposure
      && exposure->mode == engine::ExposureMode::kAuto && exposure->enabled
      && view.exposure_source_view_id == kInvalidViewId
      && !renderer->QueueExposureTransition(
        view.view_state_handle, vortex::ExposureTransitionPolicy::kRemeter)) {
      LOG_F(WARNING, "{} does not measure its picture anew", view.name);
    }
  }
}

auto MainModule::FreeArea() -> ViewPort
{
  const auto framebuffer
    = Window() ? Window()->GetCurrentFrameBuffer().lock() : nullptr;
  if (framebuffer == nullptr) {
    return {};
  }
  const auto& image = framebuffer->GetDescriptor()
                        .color_attachments.front()
                        .texture->GetDescriptor();
  auto area = AreaOf({ .width = image.width, .height = image.height });
  area.top_left_x = GetShell().GetSideBarWidth();
  area.top_left_y = UiTopInset();
  area.width -= area.top_left_x;
  area.height -= area.top_left_y;
  return area;
}

auto MainModule::BuildViews(
  engine::FrameContext& /*context*/, host::HostViews& views) -> void
{
  views_.clear();
  choice_.clear();
  area_ = FreeArea();
  if (shown_.scenario == nullptr || !area_.IsValid()) {
    return;
  }
  views_ = shown_.scenario->MakeViews(area_);
  const auto is_moved = [&](const vortex::CompositionView& view) -> bool {
    return view.camera
      && view.camera->GetHandle() == shown_.scenario->MainCamera().GetHandle();
  };
  for (const auto& [view, title] : views_) {
    choice_.push_back({
      .name = std::string { view.name },
      // Without the name of the scenario, which all of them have.
      .title = title.empty()
        ? std::string { view.name.substr(view.name.find('.') + 1U) }
        : title,
      .is_moved = is_moved(view),
    });
  }
  if (!only_.empty()) {
    KeepOnly(views_, only_);
  }
  for (auto& [view, _] : views_) {
    view.view_state_handle = HistoryOf(view.id);
    if (!views.main && is_moved(view)) {
      views.main = view.id;
    }
    views.views.push_back(view);
  }
}

auto MainModule::RetainInactiveView(const ViewId view_id) const noexcept -> bool
{
  // The others are hidden, and come back as they were.
  return !only_.empty()
    || (shown_.scenario != nullptr && shown_.scenario->KeepsHistoryOf(view_id));
}

auto MainModule::OnPreRender(const observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  if (shown_.scenario != nullptr) {
    shown_.scenario->DrawImages(*context);
  }
  co_return;
}

auto MainModule::AppendCompositionLayers(engine::FrameContext& /*context*/,
  vortex::Renderer::RuntimeCompositionInput& input) -> void
{
  if (shown_.scenario != nullptr) {
    std::ranges::move(shown_.scenario->PlaceImages(area_),
      std::back_inserter(input.texture_layers));
  }
}

auto MainModule::OnGuiUpdate(const observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  co_await DemoModuleBase::OnGuiUpdate(context);
  const auto imgui_module = ResolveImGuiModule();
  if (shown_.scenario == nullptr || !imgui_module
    || !imgui_module->IsFrameActive()) {
    co_return;
  }
  ImGui::SetCurrentContext(imgui_module->GetImGuiContext());
  DrawTitles();
  shown_.scenario->DrawLabels(area_);
}

auto MainModule::DrawTitles() const -> void
{
  for (const auto& [view, title] : views_) {
    if (!title.empty()) {
      DrawFrame(view.view.viewport, title);
    }
  }
  if (const auto story = shown_.scenario->GetStory()) {
    constexpr auto kFromBottom = 32.0F;
    DrawLabel(area_,
      { area_.top_left_x + (area_.width * 0.5F),
        area_.top_left_y + area_.height - kFromBottom },
      story->Steps()[story->Current()].name);
  }
}

} // namespace oxygen::examples::multiview
