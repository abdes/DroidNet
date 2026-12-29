//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <optional>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Scripting/Api/Input/Mouse.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::input {

namespace {

  auto FindMouse(const Asking& now) -> oxygen::input::MouseState
  {
    const auto frame = now.Frame();
    const auto snapshot = frame != nullptr
      ? std::static_pointer_cast<const oxygen::input::InputSnapshot>(
          frame->GetInputSnapshot())
      : nullptr;
    return snapshot ? snapshot->GetMouse() : oxygen::input::MouseState {};
  }

} // namespace

auto GetPosition(const Asking& now, const Mouse& /*self*/)
  -> std::optional<Vec3>
{
  const auto in_window = FindMouse(now).position;
  const auto picture = in_window ? now.Frame()->GetMainPicture() : std::nullopt;
  if (!in_window || !picture) {
    return std::nullopt;
  }
  const auto x = in_window->x - picture->top_left_x;
  const auto y = in_window->y - picture->top_left_y;
  const auto is_inside
    = x >= 0.0F && y >= 0.0F && x < picture->width && y < picture->height;
  return is_inside ? std::optional { Vec3 { x, y, 0.0F } } : std::nullopt;
}

auto GetIsOverUi(const Asking& now, const Mouse& /*self*/) -> bool
{
  return FindMouse(now).is_over_ui;
}

} // namespace oxygen::scripting::api::input
