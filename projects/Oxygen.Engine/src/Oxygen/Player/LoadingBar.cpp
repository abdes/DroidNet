//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <imgui.h>

#include <Oxygen/Player/LoadingBar.h>

namespace oxygen::player {

auto DrawLoadingBar(const float progress) -> void
{
  constexpr auto kWidth = 0.5F; // of the window
  constexpr auto kFromBelow = 0.07F;
  constexpr auto kHeight = 6.0F;
  const auto* const viewport = ImGui::GetMainViewport();
  const auto width = viewport->WorkSize.x * kWidth;
  const auto left = viewport->WorkPos.x + ((viewport->WorkSize.x - width) / 2);
  const auto top
    = viewport->WorkPos.y + (viewport->WorkSize.y * (1.0F - kFromBelow));
  // Behind the windows, so the console can still be used.
  auto& draw = *ImGui::GetBackgroundDrawList();
  draw.AddRectFilled({ left, top }, { left + width, top + kHeight },
    IM_COL32(0, 0, 0, 150), kHeight / 2);
  draw.AddRectFilled({ left, top },
    { left + (width * progress), top + kHeight }, IM_COL32(255, 255, 255, 225),
    kHeight / 2);
}

} // namespace oxygen::player
