//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "InputSystem/Gesture.h"
#include "InputSystem/InputView.h"
#include "InputSystem/InputWatch.h"
#include <fmt/format.h>
#include <imgui.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Platform/Input.h>

// NOLINTBEGIN(bugprone-signed-bitwise) - ImGui's flags are signed enumerators.

namespace oxygen::examples::input_system {

namespace {

  // The lamps of the machines have the same colours.
  constexpr auto kOngoing = IM_COL32(216, 177, 60, 255);
  constexpr auto kTriggered = IM_COL32(77, 163, 255, 255);
  constexpr auto kCompleted = IM_COL32(88, 200, 120, 255);
  constexpr auto kCanceled = IM_COL32(255, 107, 87, 255);
  constexpr auto kKeyIsDown = IM_COL32(139, 144, 155, 255);
  constexpr auto kLane = IM_COL32(24, 26, 32, 255);
  constexpr auto kLine = IM_COL32(44, 47, 56, 255);
  constexpr auto kPanel = IM_COL32(16, 17, 22, 255);
  constexpr auto kDark = IM_COL32(17, 18, 22, 255);
  constexpr auto kText = IM_COL32(228, 230, 234, 255);
  constexpr auto kQuiet = IM_COL32(150, 156, 168, 255);

  auto Begin(std::string_view text) -> const char* { return text.data(); }
  auto End(std::string_view text) -> const char*
  {
    return std::to_address(text.end());
  }

  auto WidthOf(const std::string_view text) -> float
  {
    return ImGui::CalcTextSize(Begin(text), End(text)).x;
  }

  auto ColorOf(const ShownState state) -> ImU32
  {
    switch (state) {
    case ShownState::kIdle:
      return IM_COL32(38, 40, 47, 255);
    case ShownState::kOngoing:
      return kOngoing;
    case ShownState::kTriggered:
      return kTriggered;
    case ShownState::kCompleted:
      return kCompleted;
    case ShownState::kCanceled:
      return kCanceled;
    }
    return kText;
  }

  struct ChipColors {
    ImU32 fill;
    ImU32 text;
  };

  //! A filled box with a text in its middle. Takes its place in the line.
  auto Chip(const std::string_view text, const float width,
    const ChipColors& colors) -> void
  {
    const auto place = ImGui::GetCursorScreenPos();
    const auto height = ImGui::GetTextLineHeight() * 1.2F;
    auto& list = *ImGui::GetWindowDrawList();
    list.AddRectFilled(
      place, { place.x + width, place.y + height }, colors.fill, height * 0.2F);
    list.AddText({ place.x + ((width - WidthOf(text)) * 0.5F),
                   place.y + (height * 0.08F) },
      colors.text, Begin(text), End(text));
    ImGui::Dummy({ width, height });
  }

  auto KeyName(const platform::InputSlot& key) -> std::string_view
  {
    if (key == platform::InputSlots::LeftMouseButton) {
      return "LMB";
    }
    if (key == platform::InputSlots::RightMouseButton) {
      return "RMB";
    }
    if (key == platform::InputSlots::MiddleMouseButton) {
      return "MMB";
    }
    return key.GetName();
  }

  auto OpenPanel(const char* name, const ViewPort& area) -> bool
  {
    ImGui::SetNextWindowPos({ area.top_left_x, area.top_left_y });
    ImGui::SetNextWindowSize({ area.width, area.height });
    ImGui::PushStyleColor(ImGuiCol_WindowBg, kPanel);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
    const bool is_open = ImGui::Begin(name, nullptr,
      ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav
        | ImGuiWindowFlags_NoFocusOnAppearing
        | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    return is_open;
  }

  //! The last seconds of an action, from the left to now.
  class Lane {
  public:
    explicit Lane(const float width)
      : list_(ImGui::GetWindowDrawList())
      , low_(ImGui::GetCursorScreenPos())
      , high_(low_.x + width, low_.y + (ImGui::GetTextLineHeight() * 1.2F))
    {
      ImGui::Dummy({ width, high_.y - low_.y });
      list_->AddRectFilled(low_, high_, kLane, 2.0F);
      for (int second = 1;
        static_cast<float>(second) < InputWatch::kMemory.count(); ++second) {
        const auto x = At(Seconds { static_cast<float>(second) });
        list_->AddLine({ x, low_.y }, { x, high_.y }, kLine);
      }
    }

    auto Draw(const Track& track) const -> void
    {
      list_->PushClipRect(low_, high_, true);
      const bool is_axis
        = track.action->GetValueType() != input::ActionValueType::kBool;
      auto end = Seconds {};
      for (const auto& stretche : std::views::reverse(track.stretches)) {
        const auto begin = end + stretche.length;
        const auto span = Span { .left = At(begin), .right = At(end) };
        if (stretche.ongoing) {
          Band(span, { .top = 0.18F, .bottom = 0.68F }, kOngoing);
        }
        if (stretche.key_is_down) {
          Band(span, { .top = 0.84F, .bottom = 0.98F }, kKeyIsDown);
        }
        if (stretche.triggered && !is_axis) {
          Band(
            {
              .left = span.left,
              .right = std::max(span.right, span.left + 3.0F),
            },
            { .top = 0.06F, .bottom = 0.74F }, kTriggered);
        }
        if (is_axis) {
          Level(stretche.value.x, span, kTriggered);
          Level(stretche.value.y, span, kText);
        }
        end = begin;
      }
      // The ends lie over all else.
      end = {};
      for (const auto& stretche : std::views::reverse(track.stretches)) {
        end += stretche.length;
        if (stretche.completed) {
          list_->AddCircleFilled(
            { At(end), Height(0.42F) }, Height(0.27F) - low_.y, kCompleted);
        }
        if (stretche.canceled) {
          Cross({ At(end), Height(0.42F) }, Height(0.24F) - low_.y);
        }
      }
      list_->PopClipRect();
    }

  private:
    //! From where to where in the lane, in pixels of the window.
    struct Span {
      float left;
      float right;
    };
    //! Which part of the height of the lane, from 0 to 1.
    struct Part {
      float top;
      float bottom;
    };

    [[nodiscard]] auto At(const Seconds before_now) const -> float
    {
      return high_.x
        - ((before_now / InputWatch::kMemory) * (high_.x - low_.x));
    }
    [[nodiscard]] auto Height(const float part) const -> float
    {
      return low_.y + (part * (high_.y - low_.y));
    }
    auto Band(const Span& span, const Part& part, const ImU32 color) const
      -> void
    {
      list_->AddRectFilled({ span.left, Height(part.top) },
        { std::max(span.right, span.left + 1.0F), Height(part.bottom) }, color);
    }
    //! The value of an axis, with zero in the middle.
    auto Level(const float value, const Span& span, const ImU32 color) const
      -> void
    {
      const auto y = Height(0.42F - (0.34F * std::clamp(value, -1.0F, 1.0F)));
      list_->AddLine({ span.left, y }, { span.right, y }, color, 2.0F);
    }
    auto Cross(const ImVec2 middle, const float size) const -> void
    {
      list_->AddLine({ middle.x - size, middle.y - size },
        { middle.x + size, middle.y + size }, kCanceled, 3.0F);
      list_->AddLine({ middle.x + size, middle.y - size },
        { middle.x - size, middle.y + size }, kCanceled, 3.0F);
    }

    ImDrawList* list_;
    ImVec2 low_;
    ImVec2 high_;
  };

  auto DrawLegend() -> void
  {
    ImGui::PushStyleColor(ImGuiCol_Text, kQuiet);
    const auto title
      = fmt::format("The last {:.0f} seconds", InputWatch::kMemory.count());
    ImGui::TextUnformatted(title.c_str());
    constexpr auto kEntries = std::array {
      std::pair { "key is down", kKeyIsDown },
      std::pair { "ongoing", kOngoing },
      std::pair { "triggered", kTriggered },
      std::pair { "completed", kCompleted },
      std::pair { "canceled", kCanceled },
    };
    const auto line = ImGui::GetTextLineHeight();
    for (const auto& [name, color] : kEntries) {
      ImGui::SameLine(0.0F, line * 1.2F);
      const auto place = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddRectFilled(
        { place.x, place.y + (line * 0.25F) },
        { place.x + (line * 0.7F), place.y + (line * 0.8F) }, color, 2.0F);
      ImGui::Dummy({ line * 0.7F, line });
      ImGui::SameLine(0.0F, line * 0.3F);
      ImGui::TextUnformatted(name);
    }
    ImGui::PopStyleColor();
  }

} // namespace

auto DivideWindow(const ViewPort& free, const float line_height) -> Layout
{
  constexpr auto kLinesHigh = 20.0F;
  constexpr auto kLinesWide = 25.0F;
  constexpr auto kMostHigh = 0.42F;
  constexpr auto kMostWide = 0.3F;
  const auto high = std::min(line_height * kLinesHigh, free.height * kMostHigh);
  const auto wide = std::min(line_height * kLinesWide, free.width * kMostWide);
  auto layout = Layout { .scene = free, .timeline = free, .sets = free };
  layout.scene.width -= wide;
  layout.scene.height -= high;
  layout.timeline.width -= wide;
  layout.timeline.height = high;
  layout.timeline.top_left_y += layout.scene.height;
  layout.sets.width = wide;
  layout.sets.top_left_x += layout.scene.width;
  return layout;
}

InputView::InputView(const observer_ptr<const InputWatch> watch, ShowMe show_me)
  : watch_(watch)
  , show_me_(std::move(show_me))
{
}

auto InputView::Draw(const Layout& layout) -> void
{
  DrawTimeline(layout.timeline);
  DrawSets(layout.sets);
}

auto InputView::DrawKeys(const std::span<const platform::InputSlot> keys) const
  -> void
{
  const auto line = ImGui::GetTextLineHeight();
  for (bool is_first = true; const auto& key : keys) {
    if (!std::exchange(is_first, false)) {
      ImGui::SameLine(0.0F, line * 0.2F);
    }
    const auto name = KeyName(key);
    const auto width = std::max(line * 1.3F, WidthOf(name) + (line * 0.6F));
    const bool is_down = watch_->IsDown(key);
    Chip(name, width,
      {
        .fill = is_down ? kText : IM_COL32(52, 56, 67, 255),
        .text = is_down ? kDark : kText,
      });
  }
}

auto InputView::DrawTrack(const Track& track) const -> void
{
  const auto line = ImGui::GetTextLineHeight();
  const auto& name = track.action->GetName();
  ImGui::PushID(name.c_str());
  ImGui::TableNextRow();
  ImGui::TableNextColumn();
  DrawKeys(track.keys);

  ImGui::TableNextColumn();
  ImGui::TextUnformatted(name.c_str());
  if (ImGui::BeginItemTooltip()) {
    const auto text
      = fmt::format("{}\nstarted {}, triggered {}, completed {}, canceled {}",
        track.trigger, track.counts.started, track.counts.triggered,
        track.counts.completed, track.counts.canceled);
    ImGui::TextUnformatted(text.c_str());
    ImGui::EndTooltip();
  }

  ImGui::TableNextColumn();
  const auto state = track.shown == ShownState::kOngoing
    ? fmt::format("{:.1f} s", track.elapsed.count())
    : std::string { to_string(track.shown) };
  Chip(state, line * 4.6F,
    {
      .fill = ColorOf(track.shown),
      .text = track.shown == ShownState::kIdle ? kQuiet : kDark,
    });

  ImGui::TableNextColumn();
  Lane { ImGui::GetContentRegionAvail().x }.Draw(track);

  ImGui::TableNextColumn();
  const auto mapping = watch_->FindMapping(name);
  const auto gesture
    = mapping != nullptr ? FindGesture(*mapping, *watch_) : std::nullopt;
  if (gesture) {
    if (ImGui::SmallButton("Show me")) {
      show_me_(name, false);
    }
    if (!gesture->mistake.empty()) {
      ImGui::SameLine();
      if (ImGui::SmallButton(gesture->mistake_name.c_str())) {
        show_me_(name, true);
      }
    }
  }
  ImGui::PopID();
}

auto InputView::DrawTimeline(const ViewPort& area) const -> void
{
  if (OpenPanel("##InputTimeline", area)) {
    DrawLegend();
    if (watch_->Tracks().empty()) {
      ImGui::PushStyleColor(ImGuiCol_Text, kQuiet);
      ImGui::TextUnformatted("No scene has brought keys. If there is no scene, "
                             "start once with --pak <file>.");
      ImGui::PopStyleColor();
    } else if (ImGui::BeginTable("##tracks", 5,
                 ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit)) {
      // As wide as their content; the time has the rest.
      ImGui::TableSetupColumn("keys");
      ImGui::TableSetupColumn("action");
      ImGui::TableSetupColumn("state");
      ImGui::TableSetupColumn("time", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("show");
      for (const auto& track : watch_->Tracks()) {
        DrawTrack(track);
      }
      ImGui::EndTable();
    }
  }
  ImGui::End();
}

auto InputView::DrawSets(const ViewPort& area) const -> void
{
  if (OpenPanel("##InputSets", area)) {
    const auto line = ImGui::GetTextLineHeight();
    ImGui::PushStyleColor(ImGuiCol_Text, kQuiet);
    ImGui::TextUnformatted("Sets of keys, the strongest on top");
    ImGui::PopStyleColor();
    if (ImGui::BeginChild("##sets")) {
      for (const auto& set : watch_->Sets()) {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, set.is_active ? 1.0F : 0.4F);
        const auto title = fmt::format("{}   priority {}, {}", set.name,
          set.priority, set.is_active ? "on" : "off");
        ImGui::SeparatorText(title.c_str());
        for (const auto& row : set.rows) {
          const bool is_taken = set.is_active && !row.taken_by.empty();
          if (is_taken) {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.45F);
          }
          DrawKeys(row.keys);
          ImGui::SameLine(0.0F, line * 0.5F);
          ImGui::TextUnformatted(row.action.c_str());
          const auto what = is_taken ? "taken by " + row.taken_by : row.trigger;
          ImGui::SameLine(0.0F, line * 0.8F);
          ImGui::PushStyleColor(ImGuiCol_Text, is_taken ? kCanceled : kQuiet);
          ImGui::TextUnformatted(what.c_str());
          ImGui::PopStyleColor();
          if (is_taken) {
            ImGui::PopStyleVar();
          }
        }
        ImGui::PopStyleVar();
      }
    }
    ImGui::EndChild();
  }
  ImGui::End();
}

} // namespace oxygen::examples::input_system

// NOLINTEND(bugprone-signed-bitwise)
