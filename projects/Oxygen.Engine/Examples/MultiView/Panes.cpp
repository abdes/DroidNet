//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "MultiView/Panes.h"
#include <glm/ext/vector_float2.hpp>
#include <imgui.h>

#include <Oxygen/Core/Types/Scissors.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>

namespace oxygen::examples::multiview {

namespace {

  constexpr auto kGap = 6.0F;
  constexpr auto kTitleHeight = 24.0F;

} // namespace

auto AreaOf(const ImageSize& size) -> ViewPort
{
  return {
    .width = static_cast<float>(size.width),
    .height = static_cast<float>(size.height),
  };
}

auto MakeView(const ViewPort& viewport) -> View
{
  auto view = View {};
  view.viewport = viewport;
  view.scissor = Scissors {
    .left = static_cast<std::int32_t>(viewport.top_left_x),
    .top = static_cast<std::int32_t>(viewport.top_left_y),
    .right = static_cast<std::int32_t>(viewport.top_left_x + viewport.width),
    .bottom = static_cast<std::int32_t>(viewport.top_left_y + viewport.height),
  };
  return view;
}

PaneGrid::PaneGrid(const ViewPort& area, const Shape& shape)
  : area_(area)
  , columns_(shape.columns)
  , size_(std::floor(area.width / static_cast<float>(shape.columns)),
      std::floor(area.height / static_cast<float>(shape.rows)))
{
}

auto PaneGrid::At(const std::size_t pane) const -> ViewPort
{
  const auto column = pane % columns_;
  const auto row = pane / columns_;
  return {
    .top_left_x
    = area_.top_left_x + (static_cast<float>(column) * size_.x) + kGap,
    .top_left_y = area_.top_left_y + (static_cast<float>(row) * size_.y) + kGap
      + kTitleHeight,
    .width = size_.x - (2.0F * kGap),
    .height = size_.y - (2.0F * kGap) - kTitleHeight,
  };
}

auto DrawFrame(const ViewPort& view, const std::string_view title) -> void
{
  constexpr auto kColor = IM_COL32(70, 110, 160, 255);
  constexpr auto kThickness = 2.0F;
  constexpr auto kIndent = 8.0F;
  const auto left = view.top_left_x;
  const auto right = left + view.width;
  const auto top = view.top_left_y - kTitleHeight;
  // Under all windows of the user interface.
  auto& list = *ImGui::GetBackgroundDrawList();
  list.AddRectFilled({ left, top }, { right, view.top_left_y }, kColor);
  list.AddRect({ left, top }, { right, view.top_left_y + view.height }, kColor,
    0.0F, 0, kThickness);
  list.AddText({ left + kIndent,
                 top + ((kTitleHeight - ImGui::GetTextLineHeight()) * 0.5F) },
    IM_COL32(255, 255, 255, 255), title.data(), title.data() + title.size());
}

auto DrawLabel(const ViewPort& within, const glm::vec2& middle,
  const std::string_view text) -> void
{
  constexpr auto kPadding = 4.0F;
  const auto* const begin = text.data();
  const auto* const end = begin + text.size();
  const auto size = ImGui::CalcTextSize(begin, end);
  const auto place = ImVec2 {
    std::floor(middle.x - (size.x * 0.5F)),
    std::floor(middle.y - (size.y * 0.5F)),
  };
  auto& list = *ImGui::GetBackgroundDrawList();
  list.PushClipRect({ within.top_left_x, within.top_left_y },
    { within.top_left_x + within.width, within.top_left_y + within.height });
  list.AddRectFilled({ place.x - kPadding, place.y - kPadding },
    { place.x + size.x + kPadding, place.y + size.y + kPadding },
    IM_COL32(0, 0, 0, 160));
  list.AddText(place, IM_COL32(255, 255, 255, 255), begin, end);
  list.PopClipRect();
}

} // namespace oxygen::examples::multiview
