//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <bit>
#include <cstdint>

#include <glm/gtc/quaternion.hpp>
#include <glm/vector_relational.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Scene/Detail/Places.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Types/WorldPlace.h>

using oxygen::scene::WorldPlace;
using oxygen::scene::detail::TransformComponent;

namespace {

//! Compares bit by bit, so that the slowest movement counts.
template <typename T> auto AreSameBits(const T& left, const T& right) -> bool
{
  using Bits = std::array<std::uint32_t, sizeof(T) / sizeof(std::uint32_t)>;
  return std::bit_cast<Bits>(left) == std::bit_cast<Bits>(right);
}

} // namespace

/*!
 Updates position, rotation, and scale simultaneously. This is more efficient
 than calling individual setters when changing multiple components, as it marks
 the transform dirty only once.

 @param position New local position vector.
 @param rotation New local rotation quaternion (must be normalized).
 @param scale New local scale vector (positive for normal scaling).
 */
auto TransformComponent::SetLocalTransform(WriteKey /*key*/,
  const Vec3& position, const Quat& rotation, const Vec3& scale) noexcept
  -> WriteResult<PlaceChange>
{
  return Take<PlaceChange>(position, rotation, scale);
}

/*!
 Updates the object's position in local space. For physics a place is an order,
 so it also counts as a change when it is the same place again.

 @param position New local position vector in local coordinate space.
 */
auto TransformComponent::SetLocalPosition(
  WriteKey /*key*/, const Vec3& position) noexcept -> WriteResult<PlaceChange>
{
  return Take<PlaceChange>(position, local_rotation_, local_scale_);
}

/*!
 Updates the object's orientation in local space using a quaternion.

 @param rotation New local rotation quaternion (should be normalized).
 @warning Non-normalized quaternions may cause unexpected behavior.
 */
auto TransformComponent::SetLocalRotation(
  WriteKey /*key*/, const Quat& rotation) noexcept -> WriteResult<PlaceChange>
{
  return Take<PlaceChange>(local_position_, rotation, local_scale_);
}

/*!
 Updates the object's scale in local space.

 @param scale New local scale vector. Negative components reflect the geometry;
  mesh rendering compensates world-transform handedness to preserve its
 exterior.
 @warning Zero scale values will cause degenerate transformations.
 */
auto TransformComponent::SetLocalScale(
  WriteKey /*key*/, const Vec3& scale) noexcept -> WriteResult<PlaceChange>
{
  return Take<PlaceChange>(local_position_, local_rotation_, scale);
}

/*!
 Moves the object by the specified offset vector. The movement can be applied in
 local space (relative to object's orientation) or world space.

 @param offset Distance to move along each axis.
 @param local If true, offset is rotated by current orientation before applying;
 if false, offset is applied directly in world space.
 */
auto TransformComponent::Translate(WriteKey /*key*/, const Vec3& offset,
  const bool local) noexcept -> WriteResult<PlaceChange>
{
  // A local offset is turned as the object is.
  const auto moved = local ? local_rotation_ * offset : offset;
  return Take<PlaceChange>(
    local_position_ + moved, local_rotation_, local_scale_);
}

/*!
 Rotates the object by the specified quaternion rotation. Can be applied as
 local rotation (after current rotation) or world rotation (before current).

 @param rotation Quaternion rotation to apply (should be normalized).
 @param local If true, applies rotation after current rotation (local space); if
 false, applies rotation before current rotation (world space).
 */
auto TransformComponent::Rotate(WriteKey /*key*/, const Quat& rotation,
  const bool local) noexcept -> WriteResult<PlaceChange>
{
  // A local rotation comes after the one that it has, another one before.
  const auto turned
    = local ? local_rotation_ * rotation : rotation * local_rotation_;
  return Take<PlaceChange>(local_position_, turned, local_scale_);
}

/*!
 Multiplies the current scale by the specified factor. This is cumulative
 scaling, not absolute scaling.

 @param scale_factor Multiplicative scale factor for each axis
 @warning Values of 0 will cause degenerate transformations.
 @warning Negative values will cause mesh inversion.
 */
auto TransformComponent::Scale(WriteKey /*key*/,
  const Vec3& scale_factor) noexcept -> WriteResult<PlaceChange>
{
  return Take<PlaceChange>(
    local_position_, local_rotation_, local_scale_ * scale_factor);
}

/*!
 The way in between does not exist: nothing is pushed on it, and nobody may take
 it for a movement. All that is noted for a place holds here too.
*/
auto TransformComponent::Teleport(WriteKey /*key*/, const Vec3& position,
  const Quat& rotation) noexcept -> WriteResult<TeleportChange>
{
  return Take<TeleportChange>(position, rotation, local_scale_);
}

template <typename NotedChange>
auto TransformComponent::Take(const Vec3& position, const Quat& rotation,
  const Vec3& scale) noexcept -> WriteResult<NotedChange>
{
  const auto is_finite = [](const auto& value) -> bool {
    return !glm::any(glm::isnan(value)) && !glm::any(glm::isinf(value));
  };
  const auto refuse = [](const char* const field) -> WriteResult<NotedChange> {
    return WriteResult<NotedChange>::Refused(
      { .field = field, .message = "The value is not finite" });
  };
  if (!is_finite(position)) {
    return refuse("position");
  }
  if (!is_finite(rotation)) {
    return refuse("rotation");
  }
  if (!is_finite(scale)) {
    return refuse("scale");
  }
  auto change = NotedChange {};
  if constexpr (std::is_same_v<NotedChange, PlaceChange>) {
    change.before = GetLocalPlace();
  }
  local_position_ = position;
  local_rotation_ = rotation;
  local_scale_ = scale;
  MarkDirty();
  return WriteResult<NotedChange>::Changed(std::move(change));
}

/*!
 Composes a 4x4 transformation matrix from the local position, rotation, and
 scale using the standard TRS (Translation x Rotation x Scale) order. This
 matrix represents the object's transformation in local coordinate space.

 @return 4x4 local transformation matrix (Translation x Rotation x Scale).
 @note Matrix composition order: T x R x S (translation applied last).
 */
auto TransformComponent::GetLocalMatrix() const -> Mat4
{
  return ToWorld({}, GetLocalPlace()).matrix;
}

/*!
 The scene computes the places of all nodes together, parents first, once in a
 frame. This is what the last time has given, also when the node was written
 since: then all places that are read in a frame are of one moment.

 @return Const reference to matrix, rotation and scale in the world.
 @note Aborts when no update has seen the component, see HasWorldTransform().
*/
auto TransformComponent::GetWorldPlace() const -> const WorldPlace&
{
  CHECK_F(has_world_transform_,
    "no place in the world for node `{}`: UpdateWorldTransform() has never "
    "been called",
    meta_data_ ? meta_data_->GetName() : "unknown");

  return world_place_;
}

/*!
 Called by the update of the scene, parents first. A root has no parent, and
 stands in the world as it is.

 @param parent The place of the parent in the world.
 @note Clears the dirty flag after computation.
 */
auto TransformComponent::UpdateWorldTransform(const WorldPlace& parent) -> bool
{
  const auto place = ToWorld(parent, GetLocalPlace());
  const bool is_different = !AreSameBits(place.matrix, world_place_.matrix)
    || !AreSameBits(place.rotation, world_place_.rotation)
    || !AreSameBits(place.scale, world_place_.scale);
  world_place_ = place;
  is_dirty_ = false;
  has_world_transform_ = true;
  return is_different;
}
