//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/matrix.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Scene/Detail/CameraSight.h>

namespace oxygen::scene::detail {

auto CameraSight::ScreenPointToRay(const Vec2& point) const -> Ray
{
  const auto across = (2.0F * (point.x - area.top_left_x) / area.width) - 1.0F;
  const auto up = 1.0F - (2.0F * (point.y - area.top_left_y) / area.height);

  // Straight from the projection. To undo it for a point of the far plane would
  // lose most digits, since the depth of that point is almost zero.
  const auto offset = glm::column(projection, 3);
  const auto sideways
    = Vec3 { (across - offset.x) / glm::column(projection, 0).x,
        (up - offset.y) / glm::column(projection, 1).y, 0.0F };
  const auto is_perspective = glm::column(projection, 2).w != 0.0F;
  const auto ahead
    = is_perspective ? sideways + space::look::Forward : space::look::Forward;
  const auto start = is_perspective
    ? ahead * near_plane
    : sideways + (space::look::Forward * near_plane);

  const auto to_world = glm::inverse(view);
  return Ray {
    .origin = Vec3 { to_world * glm::vec4 { start, 1.0F } },
    .direction = glm::normalize(Vec3 { to_world * glm::vec4 { ahead, 0.0F } }),
  };
}

auto CameraSight::WorldToScreen(const Vec3& position) const
  -> std::optional<Vec3>
{
  const auto seen = view * glm::vec4 { position, 1.0F };
  const auto distance = glm::dot(Vec3 { seen }, space::look::Forward);
  if (distance <= 0.0F) {
    return std::nullopt;
  }
  const auto clip = projection * seen;
  return Vec3 {
    area.top_left_x + (((clip.x / clip.w) + 1.0F) * 0.5F * area.width),
    area.top_left_y + ((1.0F - (clip.y / clip.w)) * 0.5F * area.height),
    distance,
  };
}

} // namespace oxygen::scene::detail
