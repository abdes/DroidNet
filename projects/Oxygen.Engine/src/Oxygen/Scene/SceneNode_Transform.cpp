//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <functional>
#include <optional>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Transforms/NodeFrame.h>
#include <Oxygen/Scene/Detail/SceneNode_safecall_impl.h> // IWYU pragma: keep
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/WorldPlace.h>

using oxygen::scene::LocalPlace;
using oxygen::scene::SceneNode;
using oxygen::scene::WorldPlace;
using oxygen::scene::detail::TransformComponent;

namespace {

//! What `get` gives for a place in the world, when there is one.
template <typename Value, typename Getter>
auto ReadWorld(
  const std::optional<std::reference_wrapper<const TransformComponent>>&
    transform,
  const Getter get) -> std::optional<Value>
{
  if (!transform || !transform->get().HasWorldTransform()) {
    return std::nullopt;
  }
  return std::invoke(get, transform->get());
}

} // namespace

// =============================================================================
// SceneNode::Transform Implementations
// =============================================================================

/*!
 @param position New local position vector.
 @param rotation New local rotation quaternion (should be normalized).
 @param scale New local scale vector (positive values recommended).
 @return True if the operation succeeded, false if the node is no longer valid.
*/
auto SceneNode::Transform::SetLocalTransform(const Vec3& position,
  const Quat& rotation, const Vec3& scale) noexcept -> bool
{
  return Write(owner_->MustHave<TransformComponent>(),
    &TransformComponent::SetLocalTransform, position, rotation, scale);
}

/*!
 @param position New local position vector in local coordinate space.
 @return True if the operation succeeded, false if the node is no longer valid.
*/
auto SceneNode::Transform::SetLocalPosition(const Vec3& position) noexcept
  -> bool
{
  return Write(owner_->MustHave<TransformComponent>(),
    &TransformComponent::SetLocalPosition, position);
}

/*!
 @param rotation New local rotation quaternion (should be normalized).
 @return True if the operation succeeded, false if the node is no longer valid.
*/
auto SceneNode::Transform::SetLocalRotation(const Quat& rotation) noexcept
  -> bool
{
  return Write(owner_->MustHave<TransformComponent>(),
    &TransformComponent::SetLocalRotation, rotation);
}

/*!
 @param scale New local scale vector (positive values recommended).
 @return True if the operation succeeded, false if the node is no longer valid.
*/
auto SceneNode::Transform::SetLocalScale(const Vec3& scale) noexcept -> bool
{
  return Write(owner_->MustHave<TransformComponent>(),
    &TransformComponent::SetLocalScale, scale);
}

/*!
 The node is there at once, without having moved there: physics takes no way for
 it, and a picture shows no streak. The same holds for all below it that follow
 it. For a node that the game moves, or that has no body.

 @param position Relative to the parent, as with SetLocalPosition().
 @param rotation Relative to the parent. The scale stays as it is.
 @return True if the operation succeeded, false if the node is no longer valid.
*/
auto SceneNode::Transform::Teleport(
  const Vec3& position, const Quat& rotation) noexcept -> bool
{
  return Write(owner_->MustHave<TransformComponent>(),
    &TransformComponent::Teleport, position, rotation);
}

/*!
 @return Optional local position vector, or std::nullopt if the node is no
 longer valid.
*/
auto SceneNode::Transform::GetLocalPosition() const noexcept
  -> std::optional<Vec3>
{
  return owner_->Read<TransformComponent>().transform(
    [](const auto& place) -> Vec3 { return place.get().GetLocalPosition(); });
}

/*!
 @return Optional local rotation quaternion, or std::nullopt if the node is no
 longer valid.
*/
auto SceneNode::Transform::GetLocalRotation() const noexcept
  -> std::optional<Quat>
{
  return owner_->Read<TransformComponent>().transform(
    [](const auto& place) -> Quat { return place.get().GetLocalRotation(); });
}

/*!
 @return Optional local scale vector, or std::nullopt if the node is no longer
 valid.
*/
auto SceneNode::Transform::GetLocalScale() const noexcept -> std::optional<Vec3>
{
  return owner_->Read<TransformComponent>().transform(
    [](const auto& place) -> Vec3 { return place.get().GetLocalScale(); });
}

/*!
 @param offset Distance to move along each axis.
 @param local If true, offset is rotated by current orientation; if false,
 offset is applied directly in world space.
 @return True if the operation succeeded, false if the node is no longer valid.
*/
auto SceneNode::Transform::Translate(
  const Vec3& offset, const bool local) noexcept -> bool
{
  return Write(owner_->MustHave<TransformComponent>(),
    &TransformComponent::Translate, offset, local);
}

/*!
 @param rotation Quaternion rotation to apply (should be normalized).
 @param local If true, applies rotation after current rotation (local space); if
 false, applies rotation before current rotation (world space).
 @return True if the operation succeeded, false if the node is no longer valid.
*/
auto SceneNode::Transform::Rotate(
  const Quat& rotation, const bool local) noexcept -> bool
{
  return Write(owner_->MustHave<TransformComponent>(),
    &TransformComponent::Rotate, rotation, local);
}

/*!
 @param scale_factor Multiplicative scale factor for each axis.
 @return True if the operation succeeded, false if the node is no longer valid.
*/
auto SceneNode::Transform::Scale(const Vec3& scale_factor) noexcept -> bool
{
  return Write(owner_->MustHave<TransformComponent>(),
    &TransformComponent::Scale, scale_factor);
}

/*!
 @return The world matrix that the last update of the scene has found. Nothing
 when no update has seen the node yet, or when it is gone.
*/
auto SceneNode::Transform::GetWorldMatrix() const noexcept
  -> std::optional<Mat4>
{
  return ReadWorld<Mat4>(
    owner_->Read<TransformComponent>(), &TransformComponent::GetWorldMatrix);
}

/*!
 @return The position in the world that the last update of the scene has found.
 Nothing when no update has seen the node yet, or when it is gone.
*/
auto SceneNode::Transform::GetWorldPosition() const noexcept
  -> std::optional<Vec3>
{
  return ReadWorld<Vec3>(
    owner_->Read<TransformComponent>(), &TransformComponent::GetWorldPosition);
}

/*!
 @return The rotation in the world that the last update of the scene has found.
 Nothing when no update has seen the node yet, or when it is gone.
*/
auto SceneNode::Transform::GetWorldRotation() const noexcept
  -> std::optional<Quat>
{
  return ReadWorld<Quat>(
    owner_->Read<TransformComponent>(), &TransformComponent::GetWorldRotation);
}

/*!
 @return The scale in the world that the last update of the scene has found.
 Nothing when no update has seen the node yet, or when it is gone.
*/
auto SceneNode::Transform::GetWorldScale() const noexcept -> std::optional<Vec3>
{
  return ReadWorld<Vec3>(
    owner_->Read<TransformComponent>(), &TransformComponent::GetWorldScale);
}

auto SceneNode::Transform::GetDrawnPlace() const noexcept
  -> std::optional<WorldPlace>
{
  const auto transform = owner_->Read<TransformComponent>();
  if (!transform || transform->get().FindDrawnPlace() == nullptr) {
    return std::nullopt;
  }
  return *transform->get().FindDrawnPlace();
}

auto SceneNode::Transform::ComputeWorldPlace() const noexcept
  -> std::optional<WorldPlace>
{
  const auto scene = owner_->scene_weak_.lock();
  const auto node = owner_->GetImpl();
  if (scene == nullptr || !node) {
    return std::nullopt;
  }
  return scene->ComputeWorldPlace(*node);
}

auto SceneNode::Transform::ComputeLocalPlace(const Vec3& world_position,
  const Quat& world_rotation) const noexcept -> std::optional<LocalPlace>
{
  const auto scene = owner_->scene_weak_.lock();
  const auto node = owner_->GetImpl();
  if (scene == nullptr || !node) {
    return std::nullopt;
  }
  auto wanted = WorldPlace { .rotation = world_rotation };
  wanted.matrix[3] = { world_position, 1.0F };
  auto place = scene->ComputeLocalPlace(*node, wanted);
  place.scale = node->get().GetComponent<TransformComponent>().GetLocalScale();
  return place;
}

/*!
 Rotates the node so that its forward (`space::node::Forward`) points toward
 the target position and its up leans toward `up_direction`. This sets the local
 rotation directly without attempting to compute inverse parent transforms, as
 world transform computation is deferred and handled by the Scene.

 @param target_position World-space position to look at.
 @param up_direction World-space up direction (default:
 ::oxygen::space::move::Up).
 @return False when the node is gone, or when it has no place in the world yet.
 @note It looks from the place of the last update.
*/
auto SceneNode::Transform::LookAt(
  const Vec3& target_position, const Vec3& up_direction) noexcept -> bool
{
  const auto world_pos = GetWorldPosition();
  if (!world_pos) {
    return false;
  }
  return SetLocalRotation(transforms::LookRotation(
    { .forward = target_position - *world_pos, .up = up_direction }));
}
