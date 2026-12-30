//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Core/Types/ViewPort.h>

namespace oxygen::scene::detail {

//! What a camera sees, and where in the picture. It is the same for all kinds
//! of cameras.
struct CameraSight {
  Mat4 view { 1.0F };
  Mat4 projection { 1.0F };
  float near_plane { 0.0F };
  //! The part of the picture that the camera fills, in pixels.
  ViewPort area;

  [[nodiscard]] auto ScreenPointToRay(const Vec2& point) const -> Ray;
  [[nodiscard]] auto WorldToScreen(const Vec3& position) const
    -> std::optional<Vec3>;
};

} // namespace oxygen::scene::detail
