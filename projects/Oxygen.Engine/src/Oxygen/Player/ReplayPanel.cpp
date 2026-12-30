//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <ranges>
#include <span>
#include <string>
#include <utility>

#include <fmt/format.h>
#include <imgui.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/ImGui/Widgets/Toolbar.h>
#include <Oxygen/Player/ReplayPanel.h>
#include <Oxygen/Player/TimelineScale.h>
#include <Oxygen/Replay/Recording.h>
#include <Oxygen/Replay/ReplayModule.h>

namespace oxygen::player {

namespace {

  constexpr auto kTrack = IM_COL32(255, 255, 255, 50);
  constexpr auto kPlayed = IM_COL32(90, 180, 255, 255);
  constexpr auto kSqueezed = IM_COL32(0, 0, 0, 110);
  constexpr auto kFlag = IM_COL32(200, 205, 212, 255);
  constexpr auto kFlagPointedAt = IM_COL32(255, 255, 255, 255);
  constexpr auto kMark = IM_COL32(255, 205, 90, 255);
  constexpr auto kMarkToCome = IM_COL32(255, 205, 90, 110);

  //! How long an action is named after it was done, in seconds of the game.
  constexpr auto kNamedFor = 1.5F;

  //! Covers the picture while the game runs up to a moment, and says so.
  auto DrawPreparing(const float part) -> void
  {
    constexpr auto kBarWidth = 320.0F;
    constexpr auto kBarHeight = 6.0F;
    constexpr auto kCover = 0.92F;
    const auto* const viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowBgAlpha(kCover);
    constexpr auto kFlags = static_cast<ImGuiWindowFlags>(
      static_cast<unsigned>(ImGuiWindowFlags_NoDecoration)
      | static_cast<unsigned>(ImGuiWindowFlags_NoMove)
      | static_cast<unsigned>(ImGuiWindowFlags_NoSavedSettings)
      | static_cast<unsigned>(ImGuiWindowFlags_NoInputs)
      | static_cast<unsigned>(ImGuiWindowFlags_NoFocusOnAppearing));
    if (ImGui::Begin("##PreparingReplay", nullptr, kFlags)) {
      constexpr auto kText = "Preparing replay";
      const auto middle
        = ImVec2 { viewport->WorkSize.x * 0.5F, viewport->WorkSize.y * 0.5F };
      ImGui::SetCursorPos(
        { middle.x - (ImGui::CalcTextSize(kText).x * 0.5F), middle.y });
      ImGui::TextUnformatted(kText);
      ImGui::SetCursorPosX(middle.x - (kBarWidth * 0.5F));
      ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kPlayed);
      ImGui::ProgressBar(part, { kBarWidth, kBarHeight }, "");
      ImGui::PopStyleColor();
    }
    ImGui::End();
  }

  constexpr auto kSpeeds = std::array { 0.1, 0.25, 0.5, 1.0, 2.0, 4.0 };

  //! As wide as the longest speed, so nothing moves when it changes.
  auto SpeedButtonWidth() -> float
  {
    return ImGui::CalcTextSize("0.25x").x
      + (ImGui::GetStyle().FramePadding.x * 2.0F);
  }

  //! Shows how fast the replay goes, and lets somebody choose.
  auto DrawSpeedButton(replay::ReplayModule& replay) -> void
  {
    const auto present = replay.GetSpeed();
    if (ImGui::Button(fmt::format("{:g}x###speed", present).c_str(),
          { SpeedButtonWidth(), 0.0F })) {
      ImGui::OpenPopup("##speeds");
    }
    ImGui::SetItemTooltip("How fast it is played again");
    if (ImGui::BeginPopup("##speeds")) {
      for (const auto speed : kSpeeds) {
        if (ImGui::MenuItem(
              fmt::format("{:g}x", speed).c_str(), nullptr, speed == present)) {
          static_cast<void>(replay.SetSpeed(speed));
        }
      }
      ImGui::EndPopup();
    }
  }

  //! The line of time on the screen. The flags have a row of their own above
  //! it, so the line goes exactly where somebody clicks, also right before
  //! another scene begins.
  struct Line {
    static constexpr auto kFlagSize = 14.0F;
    static constexpr auto kMarkHeight = 16.0F;

    ImVec2 top_left;
    float width { 0.0F };
    TimelineScale scale;

    [[nodiscard]] auto Top() const -> float { return top_left.y + kFlagSize; }
    [[nodiscard]] auto Bottom() const -> float { return Top() + kMarkHeight; }
    [[nodiscard]] auto XAt(const double part) const -> float
    {
      return top_left.x + (width * static_cast<float>(part));
    }
    [[nodiscard]] auto XOf(const std::size_t tick) const -> float
    {
      return XAt(scale.PartOf(static_cast<double>(tick)));
    }
    [[nodiscard]] auto TickAt(const float x) const -> std::size_t
    {
      return static_cast<std::size_t>(
        scale.MomentAt(static_cast<double>((x - top_left.x) / width)));
    }
    //! A flag flies to the right of its pole, and that of the last scene to the
    //! left when there is no room.
    [[nodiscard]] auto FlagOf(const replay::RecordedScene& scene) const -> float
    {
      return std::min(XOf(scene.begin), top_left.x + width - kFlagSize);
    }
  };

  auto TimeOf(const std::size_t tick, const float seconds_of_tick)
    -> std::string
  {
    return imgui::FormatPlayTime(static_cast<float>(tick) * seconds_of_tick);
  }

  //! The first scene needs no flag.
  auto FlaggedScenes(const replay::Recording& recording)
  {
    return recording.scenes | std::views::drop(1);
  }

  //! Of two flags that lie over each other, the later one is on top.
  auto FindFlagAt(const Line& line, const replay::Recording& recording,
    const float x) -> observer_ptr<const replay::RecordedScene>
  {
    auto found = observer_ptr<const replay::RecordedScene> {};
    for (const auto& scene : FlaggedScenes(recording)) {
      const auto left = line.FlagOf(scene);
      if (x >= left && x <= left + Line::kFlagSize) {
        found = observer_ptr { &scene };
      }
    }
    return found;
  }

  auto DrawTrack(const Line& line, const std::size_t played) -> void
  {
    constexpr auto kHeight = 6.0F;
    auto& draw = *ImGui::GetWindowDrawList();
    const auto top = (line.Top() + line.Bottom() - kHeight) * 0.5F;
    const auto fill = [&](const float to, const ImU32 color) -> void {
      draw.AddRectFilled(
        { line.top_left.x, top }, { to, top + kHeight }, color, kHeight * 0.5F);
    };
    fill(line.XAt(1.0), kTrack);
    fill(line.XOf(played), kPlayed);
    // The squeezed ends are darker, and set off from the rest.
    const auto squeeze = [&](const float from, const float to) -> void {
      if (to - from >= 1.0F) {
        draw.AddRectFilled(
          { from, line.Top() }, { to, line.Bottom() }, kSqueezed);
      }
    };
    squeeze(line.top_left.x, line.XAt(line.scale.WideFrom()));
    squeeze(line.XAt(line.scale.WideTo()), line.XAt(1.0));
  }

  auto DrawMarks(const Line& line,
    const std::span<const replay::RecordedAction> actions,
    const std::size_t played) -> void
  {
    constexpr auto kWidth = 2.0F;
    auto& draw = *ImGui::GetWindowDrawList();
    for (const auto& action : actions) {
      const auto x = line.XOf(action.tick);
      draw.AddLine({ x, line.Top() }, { x, line.Bottom() },
        action.tick <= played ? kMark : kMarkToCome, kWidth);
    }
  }

  auto DrawFlags(const Line& line, const replay::Recording& recording,
    const observer_ptr<const replay::RecordedScene> pointed_at) -> void
  {
    constexpr auto kPole = 2.0F;
    auto& draw = *ImGui::GetWindowDrawList();
    const auto top = line.top_left.y;
    for (const auto& scene : FlaggedScenes(recording)) {
      const auto pole = line.XOf(scene.begin);
      const auto left = line.FlagOf(scene);
      const auto right = left + Line::kFlagSize;
      const auto color = pointed_at.get() == &scene ? kFlagPointedAt : kFlag;
      draw.AddLine({ pole, top }, { pole, line.Bottom() }, color, kPole);
      draw.AddRectFilled(
        { left, top }, { right, line.Top() - kPole }, color, kPole);
      // A dark edge, so that two that lie over each other can be told apart.
      draw.AddRect(
        { left, top }, { right, line.Top() - kPole }, IM_COL32_BLACK, kPole);
    }
  }

  //! What is near the mouse on the line. Two places at the same distance are
  //! not equally far apart in time, so there is always a time.
  auto DescribeAt(const Line& line,
    const std::span<const replay::RecordedAction> actions, const float x,
    const float seconds_of_tick) -> std::string
  {
    constexpr auto kNear = 5.0F; // pixels
    auto text = std::string {};
    for (const auto& action : actions) {
      if (std::abs(x - line.XOf(action.tick)) <= kNear) {
        text += fmt::format("{}{}  {}", text.empty() ? "" : "\n",
          TimeOf(action.tick, seconds_of_tick), action.name);
      }
    }
    return text.empty() ? TimeOf(line.TickAt(x), seconds_of_tick) : text;
  }

  //! What the player has just done, the last one first.
  auto DescribeJustDone(const std::span<const replay::RecordedAction> actions,
    const std::size_t played, const float seconds_of_tick) -> std::string
  {
    auto text = std::string {};
    for (const auto& action : actions | std::views::reverse) {
      if (action.tick > played) {
        continue;
      }
      if (static_cast<float>(played - action.tick) * seconds_of_tick
        > kNamedFor) {
        break;
      }
      text += (text.empty() ? "" : "   ") + action.name;
    }
    return text;
  }

} // namespace

auto ReplayPanel::DrawNews(replay::ReplayModule& replay) -> void
{
  constexpr auto kSeconds = 7.0;
  constexpr auto kMargin = 16.0F;
  for (auto& news : replay.TakeNews()) {
    news_ = std::move(news);
    news_until_ = ImGui::GetTime() + kSeconds;
  }
  if (ImGui::GetTime() >= news_until_) {
    return;
  }
  const auto* const viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(
    { viewport->WorkPos.x + (viewport->WorkSize.x * 0.5F),
      viewport->WorkPos.y + ImGui::GetFrameHeight() + (kMargin * 2.0F) },
    ImGuiCond_Always, { 0.5F, 0.0F });
  constexpr auto kFlags = static_cast<ImGuiWindowFlags>(
    static_cast<unsigned>(ImGuiWindowFlags_NoDecoration)
    | static_cast<unsigned>(ImGuiWindowFlags_AlwaysAutoResize)
    | static_cast<unsigned>(ImGuiWindowFlags_NoSavedSettings)
    | static_cast<unsigned>(ImGuiWindowFlags_NoFocusOnAppearing)
    | static_cast<unsigned>(ImGuiWindowFlags_NoNav)
    | static_cast<unsigned>(ImGuiWindowFlags_NoInputs));
  if (ImGui::Begin("##ReplayNews", nullptr, kFlags)) {
    ImGui::TextUnformatted(news_.c_str());
  }
  ImGui::End();
}

auto ReplayPanel::Draw(
  replay::ReplayModule& replay, const float seconds_of_tick) -> void
{
  DrawNews(replay);
  if (replay.IsPreparing()) {
    DrawPreparing(replay.GetPrepared());
  }
  if (replay.GetMode() != replay::ReplayModule::Mode::kWatching) {
    actions_.clear();
    ticks_ = 0U;
    is_pointed_at_ = false;
    return;
  }
  if (!replay.ShowsTimeline()) {
    return;
  }
  const auto& recording = replay.GetWatched();
  if (ticks_ != recording.ticks.size()) {
    ticks_ = recording.ticks.size();
    actions_ = replay::ListActions(recording);
  }
  if (ticks_ == 0U) {
    return;
  }

  constexpr auto kWidth = 0.6F; // of the window
  constexpr auto kMargin = 16.0F;
  constexpr auto kOpacity = 0.72F;
  const auto* const viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(
    { viewport->WorkPos.x + (viewport->WorkSize.x * 0.5F),
      viewport->WorkPos.y + viewport->WorkSize.y - kMargin },
    ImGuiCond_Always, { 0.5F, 1.0F });
  ImGui::SetNextWindowSize(
    { viewport->WorkSize.x * kWidth, 0.0F }, ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(kOpacity);
  constexpr auto kFlags = static_cast<ImGuiWindowFlags>(
    static_cast<unsigned>(ImGuiWindowFlags_NoDecoration)
    | static_cast<unsigned>(ImGuiWindowFlags_NoMove)
    | static_cast<unsigned>(ImGuiWindowFlags_NoSavedSettings)
    | static_cast<unsigned>(ImGuiWindowFlags_NoFocusOnAppearing)
    | static_cast<unsigned>(ImGuiWindowFlags_NoNav));
  if (ImGui::Begin("##Replay", nullptr, kFlags)) {
    DrawHead(replay, seconds_of_tick);
    DrawLine(replay, seconds_of_tick);
  }
  ImGui::End();
}

//! How far it is, what the player has just done, and how fast it goes.
auto ReplayPanel::DrawHead(
  replay::ReplayModule& replay, const float seconds_of_tick) -> void
{
  const auto played = replay.GetTicks();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(
    fmt::format("{} / {}    tick {} of {}", TimeOf(played, seconds_of_tick),
      TimeOf(ticks_, seconds_of_tick), played, ticks_)
      .c_str());

  const auto done = DescribeJustDone(actions_, played, seconds_of_tick);
  const auto& style = ImGui::GetStyle();
  const auto speed_left
    = ImGui::GetWindowWidth() - style.WindowPadding.x - SpeedButtonWidth();
  ImGui::SameLine();
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),
    speed_left - ImGui::CalcTextSize(done.c_str()).x
      - (style.ItemSpacing.x * 2.0F)));
  ImGui::TextColored(ImColor { kMark }, "%s", done.c_str());
  ImGui::SameLine();
  ImGui::SetCursorPosX(speed_left);
  DrawSpeedButton(replay);
}

auto ReplayPanel::DrawLine(
  replay::ReplayModule& replay, const float seconds_of_tick) -> void
{
  constexpr auto kSecondsToCome = 300.0;
  constexpr auto kSecondsPassed = 30.0;
  const auto played = replay.GetTicks();
  if (!is_pointed_at_) {
    wide_around_ = played;
  }
  const auto ticks_in_second = 1.0 / static_cast<double>(seconds_of_tick);
  const auto line = Line {
    .top_left = ImGui::GetCursorScreenPos(),
    .width = ImGui::GetContentRegionAvail().x,
    .scale = TimelineScale {
      static_cast<double>(ticks_),
      static_cast<double>(wide_around_),
      {
        .length = (kSecondsToCome + kSecondsPassed) * ticks_in_second,
        .passed = kSecondsPassed * ticks_in_second,
      },
    },
  };
  const auto is_pressed = ImGui::InvisibleButton(
    "##timeline", { line.width, line.Bottom() - line.top_left.y });
  is_pointed_at_ = ImGui::IsItemHovered();
  const auto mouse = ImGui::GetMousePos();
  const auto is_at_flags = mouse.y < line.Top();

  const auto& recording = replay.GetWatched();
  const auto flag = is_pointed_at_ && is_at_flags
    ? FindFlagAt(line, recording, mouse.x)
    : nullptr;
  DrawTrack(line, played);
  DrawMarks(line, actions_, played);
  DrawFlags(line, recording, flag);

  if (flag != nullptr) {
    const auto name = std::filesystem::path { flag->start.path }.stem();
    ImGui::SetTooltip("%s",
      fmt::format("{}  {}", TimeOf(flag->begin, seconds_of_tick), name.string())
        .c_str());
  } else if (is_pointed_at_ && !is_at_flags) {
    ImGui::SetTooltip(
      "%s", DescribeAt(line, actions_, mouse.x, seconds_of_tick).c_str());
  }
  if (is_pressed && flag != nullptr) {
    static_cast<void>(replay.SeekTo(flag->begin));
  } else if (is_pressed && !is_at_flags) {
    static_cast<void>(replay.SeekTo(line.TickAt(mouse.x)));
  }
}

} // namespace oxygen::player
