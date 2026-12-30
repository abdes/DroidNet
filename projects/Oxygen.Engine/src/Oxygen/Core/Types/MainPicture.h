//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/CameraSight.h>
#include <Oxygen/Core/Types/ViewPort.h>

namespace oxygen {

//! The picture of the main view: where it is in its window, and what it shows.
struct MainPicture {
  //! In its window, in pixels.
  ViewPort place;
  //! For points that are counted from the top left of the picture. Nothing when
  //! its camera has none.
  std::optional<CameraSight> sight;

  //! Where a point of the window is in the picture, in pixels from its top
  //! left. Nothing when it is outside.
  [[nodiscard]] auto FindPoint(const SubPixelPosition& in_window) const
    -> std::optional<Vec2>
  {
    const auto x = in_window.x - place.top_left_x;
    const auto y = in_window.y - place.top_left_y;
    const auto is_inside
      = x >= 0.0F && y >= 0.0F && x < place.width && y < place.height;
    return is_inside ? std::optional { Vec2 { x, y } } : std::nullopt;
  }
};

} // namespace oxygen
