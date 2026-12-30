//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <functional>
#include <optional>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/matrix.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Transforms/NodeFrame.h>
#include <Oxygen/Core/Types/CameraAspectMode.h>
#include <Oxygen/Core/Types/CameraSight.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Core/Types/ViewHelpers.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>

namespace oxygen::scene {

/*!
 Computes the perspective projection matrix for this camera.

 @return The perspective projection matrix.

 @note The projection matrix is right-handed, z in [0, 1] and reversed-Z, with
 NDC +Y up on every backend (`space::clip`).
 @warning Undefined behavior if aspect ratio or near/far planes are invalid.
 @see GetFieldOfView, GetAspectRatio, GetNearPlane, GetFarPlane
 @see https://en.wikipedia.org/wiki/3D_projection
*/
auto PerspectiveCamera::ProjectionMatrix() const -> Mat4
{
  return ProjectionMatrix(ActiveViewport());
}

auto PerspectiveCamera::ProjectionMatrix(const ViewPort& target) const -> Mat4
{
  // Engine canonical projection: right-handed, z in [0,1], reversed-Z.
  return MakeReversedZPerspectiveProjectionRH_ZO(GetFieldOfView(),
    ResolveAspectRatio(target), GetNearPlane(), GetFarPlane());
}

auto PerspectiveCamera::ResolveAspectRatio(const ViewPort& target) const
  -> float
{
  return GetAspectMode() == CameraAspectMode::kAuto && target.IsValid()
    ? target.width / target.height
    : GetAspectRatio();
}

auto PerspectiveCamera::UpdateDependencies(
  const std::function<Component&(TypeId)>& get_component) noexcept -> void
{
  transform_ = &static_cast<detail::TransformComponent&>(
    get_component(detail::TransformComponent::ClassTypeId()));
}

auto PerspectiveCamera::SightIn(const ViewPort& picture) const -> CameraSight
{
  DCHECK_NOTNULL_F(transform_);
  const auto area = GetViewport().value_or(picture);
  // From where the picture was made, and not from where the tick has put it.
  const auto& place = transform_->GetDrawnPlace();
  return CameraSight {
    .view = transforms::NodeViewMatrix(place.Position(), place.rotation),
    .projection = ProjectionMatrix(area),
    .near_plane = GetNearPlane(),
    .area = area,
  };
}

auto PerspectiveCamera::ScreenPointToRay(
  const Vec2& point, const ViewPort& picture) const -> Ray
{
  return SightIn(picture).ScreenPointToRay(point);
}

auto PerspectiveCamera::WorldToScreen(
  const Vec3& position, const ViewPort& picture) const -> std::optional<Vec3>
{
  return SightIn(picture).WorldToScreen(position);
}

/*!
 Returns the set viewport, or a default rectangle if unset. Used by the renderer
 to determine where to draw the camera's output.

 @return The active viewport rectangle.

 @see GetViewport
*/
auto PerspectiveCamera::ActiveViewport() const -> ViewPort
{
  return GetViewport().value_or(ViewPort {});
}

/*!
 Returns the extents of the camera's frustum at the near plane, in view space.
 This rectangle is useful for culling and visualization.

 @return (left, bottom, right, top) at the near plane.

 @see https://en.wikipedia.org/wiki/3D_projection
 @see GetFieldOfView, GetAspectRatio, GetNearPlane
*/
auto PerspectiveCamera::ClippingRectangle() const -> Vec4
{
  // Return the horizontal/vertical FOV extents at the near plane in view space
  const float tan_half_fov = std::tan(GetFieldOfView() * 0.5F);
  const float nh = GetNearPlane() * tan_half_fov;
  const float nw = nh * ResolveAspectRatio(ActiveViewport());
  // (left, bottom, right, top) at near plane
  return { -nw, -nh, nw, nh };
}

} // namespace oxygen::scene
