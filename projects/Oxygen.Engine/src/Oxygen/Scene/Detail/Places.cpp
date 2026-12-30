//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>

#include <glm/common.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Detail/Places.h>
#include <Oxygen/Scene/Types/WorldPlace.h>

namespace oxygen::scene::detail {

namespace {

  //! How a rotation looks behind a parent with this scale.
  /*!
   A negative scale is a mirror. Behind a mirror along X, whatever turns about Y
   or Z turns the other way. To mirror again gives the first rotation.
  */
  auto Mirrored(const Quat& rotation, const Vec3& scale) -> Quat
  {
    const auto sign
      = [](const float value) -> float { return value < 0.0F ? -1.0F : 1.0F; };
    const auto x = sign(scale.x);
    const auto y = sign(scale.y);
    const auto z = sign(scale.z);
    return { rotation.w, rotation.x * y * z, rotation.y * x * z,
      rotation.z * x * y };
  }

  auto UndoScale(const Vec3& scale) -> Vec3
  {
    const auto undo = [](const float value) -> float {
      return value != 0.0F ? 1.0F / value : 1.0F;
    };
    return { undo(scale.x), undo(scale.y), undo(scale.z) };
  }

} // namespace

auto ToWorld(const WorldPlace& parent, const LocalPlace& local) -> WorldPlace
{
  const auto parent_axes = glm::mat3 { parent.matrix };
  const auto turned = glm::mat3_cast(local.rotation);
  return {
    .matrix = Mat4 {
      glm::vec4 { parent_axes * (turned[0] * local.scale.x), 0.0F },
      glm::vec4 { parent_axes * (turned[1] * local.scale.y), 0.0F },
      glm::vec4 { parent_axes * (turned[2] * local.scale.z), 0.0F },
      glm::vec4 { (parent_axes * local.position) + parent.Position(), 1.0F },
    },
    .rotation = glm::normalize(
      parent.rotation * Mirrored(local.rotation, parent.scale)),
    .scale = parent.scale * local.scale,
  };
}

auto ToLocal(const WorldPlace& parent, const WorldPlace& world) -> LocalPlace
{
  const auto undo_rotation = glm::inverse(parent.rotation);
  const auto undo_scale = UndoScale(parent.scale);
  const auto offset = world.Position() - parent.Position();
  const auto parent_axes = glm::mat3 { parent.matrix };
  return {
    .position = std::isnormal(glm::determinant(parent_axes))
      ? glm::inverse(parent_axes) * offset
      : undo_scale * (undo_rotation * offset),
    .rotation
    = glm::normalize(Mirrored(undo_rotation * world.rotation, parent.scale)),
    .scale = undo_scale * world.scale,
  };
}

auto Between(const LocalPlace& from, const LocalPlace& to, const float part)
  -> LocalPlace
{
  return {
    .position = glm::mix(from.position, to.position, part),
    .rotation = glm::normalize(glm::slerp(from.rotation, to.rotation, part)),
    .scale = glm::mix(from.scale, to.scale, part),
  };
}

} // namespace oxygen::scene::detail
