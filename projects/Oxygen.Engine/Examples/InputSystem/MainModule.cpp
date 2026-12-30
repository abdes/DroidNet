//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "DemoShell/DemoShell.h"
#include "DemoShell/PanelCommands.h"
#include "DemoShell/Runtime/SceneDemoModule.h"
#include "InputSystem/Gesture.h"
#include "InputSystem/InputView.h"
#include "InputSystem/InputWatch.h"
#include "InputSystem/MainModule.h"
#include <fmt/format.h>
#include <imgui.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/HostWindow.h>
#include <Oxygen/ImGui/ImGuiModule.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Input.h>
#include <Oxygen/Platform/Window.h>

namespace oxygen::examples::input_system {

namespace {

  // The commands of the example. They are not those of the engine's input.
  constexpr std::string_view kShowCommand = "inputdemo.show";
  constexpr std::string_view kStateCommand = "inputdemo.state";
  constexpr std::string_view kForgetCommand = "inputdemo.forget";

  constexpr std::string_view kAction = "action";
  constexpr std::string_view kMistake = "mistake";

  //! The name that `input.event` gives to a button of the mouse.
  auto NameOfButton(const platform::InputSlot& button) -> std::string_view
  {
    if (button == platform::InputSlots::LeftMouseButton) {
      return "left";
    }
    if (button == platform::InputSlots::RightMouseButton) {
      return "right";
    }
    return "middle";
  }

} // namespace

MainModule::MainModule(const host::HostContext& host, SceneDemoOptions options)
  : SceneDemoModule(host, std::move(options))
  , watch_(observer_ptr { host.input_system.get() })
  , player_([this](const platform::InputSlot& key, const bool is_down) -> void {
    Send(key, is_down);
  })
  , view_(observer_ptr<const InputWatch> { &watch_ },
      [this](const std::string_view action, const bool mistake) -> void {
        GetShell().GetPanelCommands()->Run(kShowCommand,
          { { kAction, std::string { action } }, { kMistake, mistake } });
      })
{
}

MainModule::~MainModule() = default;

auto MainModule::BuildWindowProperties() const -> platform::window::Properties
{
  auto properties = SceneDemoModule::BuildWindowProperties();
  properties.title = "Oxygen :: Examples :: InputSystem";
  return properties;
}

// Attaching only builds the shell and its commands; running out of memory there
// is not recoverable.
// NOLINTNEXTLINE(bugprone-exception-escape)
auto MainModule::OnAttachedImpl(
  const observer_ptr<IAsyncEngine> engine) noexcept
  -> std::unique_ptr<DemoShell>
{
  auto shell = SceneDemoModule::OnAttachedImpl(engine);
  if (shell != nullptr) {
    RegisterDemoCommands(*shell);
  }
  return shell;
}

auto MainModule::RegisterDemoCommands(DemoShell& shell) -> void
{
  using commands::CommandArgs;
  using commands::CommandContext;
  using commands::CommandResult;
  auto& commands = *shell.GetPanelCommands();
  commands.Add({
    .name = std::string { kShowCommand },
    .label = "Show the Gesture",
    .help = "Press the keys that trigger an action, or make the mistake that "
            "is easy to make",
    .params = {
      {
        .name = std::string { kAction },
        .type = commands::ParamType::kString,
        .help = "The name of the action",
        .required = true,
      },
      {
        .name = std::string { kMistake },
        .type = commands::ParamType::kBool,
        .help = "Do it wrong: too early, too late, or not to the end",
        .default_value = commands::ParamValue { false },
      },
    },
    .handler = [this](const CommandArgs& args,
                 const CommandContext& /*context*/) -> CommandResult {
      const auto wrong
        = ShowMe(args.GetString(kAction), args.GetBool(kMistake));
      return wrong ? CommandResult::Failure(
                       commands::ExecutionStatus::kInvalidArguments, *wrong)
                   : CommandResult::Success();
    },
  });
  commands.Add({
    .name = std::string { kStateCommand },
    .label = "State of the Input",
    .help = "What each action is now, how often each edge was seen, and which "
            "sets of keys are on",
    .handler = [this](const CommandArgs& /*args*/,
                 const CommandContext& /*context*/) -> CommandResult {
      auto state = DescribeState();
      auto text = state.dump(2);
      return CommandResult::Success(std::move(text), std::move(state));
    },
  });
  commands.AddAction(std::string { kForgetCommand }, "Forget the Input",
    "Empty the tracks, and count the edges from zero",
    [this] -> void { watch_.Forget(); });
}

auto MainModule::InstallInput(engine::InputSystem& input) -> void
{
  SceneDemoModule::InstallInput(input);
  watch_.BeginScene();
}

auto MainModule::ShowMe(const std::string_view action, const bool mistake)
  -> std::optional<std::string>
{
  const auto mapping = watch_.FindMapping(action);
  if (mapping == nullptr) {
    return fmt::format("no set of keys that is on has the action '{}'", action);
  }
  auto gesture = FindGesture(*mapping, watch_);
  if (!gesture) {
    return fmt::format("no key triggers '{}'", action);
  }
  if (mistake && gesture->mistake.empty()) {
    return fmt::format("nothing can go wrong with '{}'", action);
  }
  player_.Play(std::move(mistake ? gesture->mistake : gesture->right));
  return std::nullopt;
}

auto MainModule::Send(const platform::InputSlot& key, const bool is_down)
  -> void
{
  auto event = nlohmann::json { { "state", is_down ? "pressed" : "released" } };
  if (key.IsMouseButton()) {
    event["type"] = "mouse_button";
    event["button"] = NameOfButton(key);
  } else {
    event["type"] = "key";
    event["key"] = std::string { key.GetName() };
  }
  GetShell().GetPanelCommands()->Run("input.event", event);
}

auto MainModule::DescribeState() const -> nlohmann::json
{
  auto actions = nlohmann::json::object();
  for (const auto& track : watch_.Tracks()) {
    const auto now
      = track.stretches.empty() ? Stretch {} : track.stretches.back();
    actions[track.action->GetName()] = {
      { "ongoing", now.ongoing },
      { "elapsed_seconds", track.elapsed.count() },
      { "value", { now.value.x, now.value.y } },
      { "started", track.counts.started },
      { "triggered", track.counts.triggered },
      { "completed", track.counts.completed },
      { "canceled", track.counts.canceled },
    };
  }
  auto sets = nlohmann::json::array();
  for (const auto& set : watch_.Sets()) {
    sets.push_back({
      { "name", set.name },
      { "priority", set.priority },
      { "is_active", set.is_active },
    });
  }
  return {
    { "actions", std::move(actions) },
    { "sets", std::move(sets) },
    { "is_showing", player_.IsPlaying() },
  };
}

auto MainModule::MainViewArea() -> ViewPort
{
  layout_.reset();
  const auto framebuffer
    = Window() ? Window()->GetCurrentFrameBuffer().lock() : nullptr;
  if (framebuffer == nullptr || line_height_ <= 0.0F) {
    return {};
  }
  const auto& image = framebuffer->GetDescriptor()
                        .color_attachments.front()
                        .texture->GetDescriptor();
  const auto left = GetShell().GetSideBarWidth();
  const auto top = UiTopInset();
  const auto layout = DivideWindow(
    {
      .top_left_x = left,
      .top_left_y = top,
      .width = static_cast<float>(image.width) - left,
      .height = static_cast<float>(image.height) - top,
    },
    line_height_);
  if (!layout.scene.IsValid()) {
    return {};
  }
  layout_ = layout;
  return layout.scene;
}

auto MainModule::OnSceneMutation(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  const auto step
    = Seconds { context->GetModuleTimingData().physical_delta_time.get() };
  if (const auto snapshot
    = std::static_pointer_cast<const input::InputSnapshot>(
      context->GetInputSnapshot())) {
    watch_.Record(*snapshot, step);
  }
  player_.Advance(step);
  co_await SceneDemoModule::OnSceneMutation(context);
}

auto MainModule::OnGuiUpdate(const observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  co_await SceneDemoModule::OnGuiUpdate(context);
  const auto imgui_module = ResolveImGuiModule();
  if (!imgui_module || !imgui_module->IsFrameActive()) {
    co_return;
  }
  ImGui::SetCurrentContext(imgui_module->GetImGuiContext());
  line_height_ = ImGui::GetTextLineHeight();
  if (layout_) {
    view_.Draw(*layout_);
  }
}

} // namespace oxygen::examples::input_system
