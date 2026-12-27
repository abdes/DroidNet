//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "DemoShell/PanelCommands.h"
#include "DemoShell/UI/CameraControlPanel.h"
#include "DemoShell/UI/CameraRigController.h"
#include "MultiView/Scenario.h"
#include "MultiView/ScenarioCatalog.h"
#include "MultiView/ScenarioPanel.h"
#include "MultiView/Story.h"
#include <fmt/format.h>
#include <imgui.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/ImGui/Icons/IconsOxygenIcons.h>

namespace oxygen::examples::multiview {

namespace {

  auto Write(const std::string_view text) -> void
  {
    ImGui::PushTextWrapPos();
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    ImGui::PopTextWrapPos();
  }

  auto WriteIn(const ImVec4& color, const std::string_view text) -> void
  {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    Write(text);
    ImGui::PopStyleColor();
  }

  //! For what one reads once. The disabled color is too dark to read.
  constexpr auto kHint = ImVec4 { 0.8F, 0.83F, 0.88F, 1.0F };
  //! For what a person compares the picture with.
  constexpr auto kExpected = ImVec4 { 0.7F, 0.95F, 0.72F, 1.0F };

  //! A line of a list, as high as its text needs.
  auto DrawLine(const std::string& text, const bool is_chosen) -> bool
  {
    const auto place = ImGui::GetCursorScreenPos();
    const auto width = ImGui::GetContentRegionAvail().x;
    const auto height
      = ImGui::CalcTextSize(text.c_str(), nullptr, false, width).y;
    ImGui::PushID(text.c_str());
    const auto is_clicked
      = ImGui::Selectable("##line", is_chosen, 0, { 0.0F, height });
    ImGui::PopID();
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
      place, ImGui::GetColorU32(ImGuiCol_Text), text.c_str(), nullptr, width);
    return is_clicked;
  }

  //! Not while somebody writes into a text field.
  auto IsPressed(const ImGuiKey key) -> bool
  {
    return !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(key, false);
  }

  struct Neighbors {
    std::size_t previous;
    std::size_t next;
  };

  //! After the last one comes the first one.
  auto NeighborsOf(const std::size_t place, const std::size_t count)
    -> Neighbors
  {
    return {
      .previous = (place + count - 1U) % count,
      .next = (place + 1U) % count,
    };
  }

  auto DrawExperiments(const std::span<const Experiment> experiments) -> void
  {
    ImGui::SeparatorText("Try this");
    for (const auto& experiment : experiments) {
      ImGui::Bullet();
      ImGui::SameLine();
      ImGui::BeginGroup();
      Write(experiment.what_to_do);
      WriteIn(kExpected, fmt::format("Expect: {}", experiment.what_is_right));
      ImGui::EndGroup();
    }
  }

} // namespace

ScenarioPanel::ScenarioPanel(const observer_ptr<PanelCommands> commands,
  const observer_ptr<const ui::CameraRigController> camera_rig,
  std::function<Shown()> shown)
  : commands_(commands)
  , camera_rig_(camera_rig)
  , shown_(std::move(shown))
{
}

auto ScenarioPanel::GetName() const noexcept -> std::string_view
{
  return "Scenarios";
}

auto ScenarioPanel::GetIcon() const noexcept -> std::string_view
{
  return imgui::icons::kIconDemoPanel;
}

auto ScenarioPanel::GetPreferredWidth() const noexcept -> float
{
  constexpr auto kWidth = 620.0F;
  return kWidth;
}

auto ScenarioPanel::DrawContents() -> void
{
  const auto shown = shown_();
  const auto& scenario = AllScenarios()[shown.scenario];
  DrawChoice(shown.scenario);
  ImGui::Spacing();
  Write(scenario.what_one_sees);
  if (shown.story != nullptr) {
    DrawStory(*shown.story);
  }
  DrawExperiments(scenario.experiments);
  DrawCamera(shown.views);
  // The last one, since views come and go.
  DrawViews(shown);
}

auto ScenarioPanel::DrawChoice(const std::size_t scenario) const -> void
{
  const auto scenarios = AllScenarios();
  const auto choose = [&](const std::size_t place) -> void {
    commands_->RunText(kScenarioCommand, scenarios[place].name);
  };
  const auto [previous, next] = NeighborsOf(scenario, scenarios.size());

  if (ImGui::ArrowButton("Previous scenario", ImGuiDir_Left)
    || IsPressed(ImGuiKey_PageUp)) {
    choose(previous);
  }
  ImGui::SetItemTooltip("Previous scenario (Page Up)");
  ImGui::SameLine();
  if (ImGui::ArrowButton("Next scenario", ImGuiDir_Right)
    || IsPressed(ImGuiKey_PageDown)) {
    choose(next);
  }
  ImGui::SetItemTooltip("Next scenario (Page Down)");
  ImGui::SameLine();
  if (ImGui::Button("Start again")) {
    choose(scenario);
  }
  ImGui::SetItemTooltip("Builds the scenario anew, with its first camera");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-1.0F);
  if (ImGui::BeginCombo("##scenario",
        std::string { scenarios[scenario].name }.c_str(),
        ImGuiComboFlags_HeightLargest)) {
    for (auto i = std::size_t { 0U }; i < scenarios.size(); ++i) {
      if (ImGui::Selectable(
            std::string { scenarios[i].name }.c_str(), i == scenario)) {
        choose(i);
      }
    }
    ImGui::EndCombo();
  }
  WriteIn(kHint,
    fmt::format("{} of {}. Page Up and Page Down change it.", scenario + 1U,
      scenarios.size()));
}

auto ScenarioPanel::DrawStory(const Story& story) const -> void
{
  ImGui::SeparatorText("Steps");
  const auto steps = story.Steps();
  // The command counts from 1, and 0 lets the story go on.
  const auto hold = [&](const std::size_t step) -> void {
    commands_->RunInt(kStepCommand, static_cast<std::int64_t>(step) + 1);
  };
  const auto current = story.Current();
  const auto is_held = story.Held().has_value();
  const auto [previous, next] = NeighborsOf(current, steps.size());

  if (ImGui::ArrowButton("Previous step", ImGuiDir_Left)
    || IsPressed(ImGuiKey_LeftArrow)) {
    hold(previous);
  }
  ImGui::SetItemTooltip("Hold the previous step (Left)");
  ImGui::SameLine();
  if (ImGui::ArrowButton("Next step", ImGuiDir_Right)
    || IsPressed(ImGuiKey_RightArrow)) {
    hold(next);
  }
  ImGui::SetItemTooltip("Hold the next step (Right)");
  ImGui::SameLine();
  if (ImGui::Button(is_held ? "Go on" : "Hold") || IsPressed(ImGuiKey_P)) {
    if (is_held) {
      commands_->RunInt(kStepCommand, 0);
    } else {
      hold(current);
    }
  }
  ImGui::SetItemTooltip("Hold this step, or let the story go on (P)");
  ImGui::SameLine();
  const auto length = steps[current].length;
  const auto left = length - story.InStep();
  ImGui::ProgressBar(is_held ? 0.0F : story.InStep() / length, { -1.0F, 0.0F },
    is_held ? "Held"
            : fmt::format("{:.0f} s left", std::ceil(left.count())).c_str());

  for (auto i = std::size_t { 0U }; i < steps.size(); ++i) {
    if (DrawLine(fmt::format("{}  {}", i + 1U, steps[i].name), i == current)) {
      hold(i);
    }
  }
  WriteIn(kHint,
    "Click a step to hold it. Left and Right go through them, and P "
    "holds one or goes on.");
}

auto ScenarioPanel::DrawCamera(const std::span<const View> views) const -> void
{
  if (camera_rig_ == nullptr) {
    return;
  }
  ImGui::SeparatorText("Camera");
  const auto mode = camera_rig_->GetMode();
  ui::DrawCameraModes(*commands_, mode, camera_rig_->IsDroneAvailable());
  ui::DrawCameraKeys(mode);
  if (std::ranges::all_of(views, &View::is_moved)) {
    WriteIn(kHint, "It moves all views.");
  } else {
    for (const auto& view : views) {
      if (view.is_moved) {
        WriteIn(kHint, fmt::format("It moves: {}", view.title));
      }
    }
  }
  ui::DrawCameraReset(*commands_);
}

auto ScenarioPanel::DrawViews(const Shown& shown) const -> void
{
  ImGui::SeparatorText("Views");
  if (DrawLine("All", shown.only.empty())) {
    commands_->RunText(kOnlyCommand, "");
  }
  for (const auto& view : shown.views) {
    if (DrawLine(view.title, view.name == shown.only)) {
      commands_->RunText(kOnlyCommand, view.name);
    }
    ImGui::SetItemTooltip("%s %s", kOnlyCommand.data(), view.name.c_str());
  }
  WriteIn(kHint,
    "Click a view to draw it alone. It must look the same alone and "
    "beside the others.");
}

} // namespace oxygen::examples::multiview
