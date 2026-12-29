//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cmath>
#include <optional>

#include <glm/geometric.hpp>

#include <Oxygen/Core/Constants.h>

namespace oxygen {

//! A line in the world that begins at a point, and goes on without an end.
struct Ray {
  Vec3 origin { 0.0F, 0.0F, 0.0F };
  //! Where it goes. Its length is 1.
  Vec3 direction { space::move::Forward };

  auto operator==(const Ray&) const -> bool = default;

  //! Where it meets the plane through `point` that faces along `normal`, from
  //! either side. Nothing when it runs beside the plane, or away from it.
  [[nodiscard]] auto HitPlane(const Vec3& point, const Vec3& normal) const
    -> std::optional<Vec3>
  {
    const auto distance
      = glm::dot(point - origin, normal) / glm::dot(direction, normal);
    if (!std::isfinite(distance) || distance < 0.0F) {
      return std::nullopt;
    }
    return origin + (direction * distance);
  }
};

} // namespace oxygen
