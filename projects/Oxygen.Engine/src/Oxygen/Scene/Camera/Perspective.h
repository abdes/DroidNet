//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <functional>
#include <memory>
#include <optional>

#include <Oxygen/Composition/Component.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/CameraAspectMode.h>
#include <Oxygen/Core/Types/CameraSight.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Camera/CameraExposure.h>
#include <Oxygen/Scene/Detail/CameraSettingsOwner.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {

//! What an author says about a perspective camera.
struct PerspectiveCameraSettings {
  //! Vertical field of view, in radians: how wide the camera sees. Typical
  //! values are between 45° and 90°.
  float fov_y = 1.0F;

  //! Width over height, for a fixed aspect. It is kept when the aspect follows
  //! the target, and no target changes it.
  float aspect_ratio = kDefaultCameraAspectRatio;

  //! What is closer than this is not drawn, in metres.
  float near_plane = 0.1F;
  //! What is farther than this is not drawn, in metres.
  float far_plane = 1000.0F;

  //! How the picture follows the shape of what it is drawn to.
  CameraAspectMode aspect_mode = CameraAspectMode::kAuto;

  //! How bright the picture becomes, as with a real camera.
  CameraExposure exposure {};

  //! The part of the target that it fills; empty for the whole.
  std::optional<ViewPort> viewport;

  auto operator==(const PerspectiveCameraSettings&) const -> bool = default;
};

//! Why these settings are not valid together; empty when they are.
OXGN_SCN_NDAPI auto ValidateSettings(const PerspectiveCameraSettings& settings)
  -> std::optional<EditError>;

//! Perspective camera component for 3D scene nodes
/*!
 Implements a perspective projection camera for use in 3D scenes. This camera
 models the way a real-world pinhole camera or human eye projects 3D points onto
 a 2D image plane, using a frustum defined by field of view, aspect ratio, and
 near/far clipping planes.

 ### Key Features
 - **Perspective projection**: Simulates depth and foreshortening as in real
   cameras. Objects farther from the camera appear smaller, mimicking real-world
   depth perception.
 - **Configurable FOV, aspect, near/far**: Matches real camera lens and film
   properties. The projection matrix encodes these parameters, defining the
   visible view frustum.
 - **Perspective division**: After transformation, 3D points are divided by
   their w coordinate, scaling x and y by depth. This creates the illusion of
   depth and perspective in the final 2D image.
 - **Viewport support**: Allows rendering to subregions of the screen.
 - **Scene node integration**: Always attached to a node with a transform.

 ### Usage Patterns
 Attach to a scene node to define the view for rendering. Adjust FOV and aspect
 to match the desired lens and output resolution. Use the transform component
 for camera position and orientation.

 ### Architecture Notes
 - The camera's transform is always provided by the owning node's
   TransformComponent.
 - Projection parameters are independent of position/orientation.
 - The near and far planes limit the visible range and affect depth buffer
   precision.

   @note Perspective division (dividing by w) is what creates the depth effect
 in the final 2D image. Without it, the scene would appear flat and lack
 realistic depth cues.
 @see TransformComponent
*/
class PerspectiveCamera final
  : public Component,
    public detail::CameraSettingsOwner<PerspectiveCameraSettings> {
  OXYGEN_COMPONENT(PerspectiveCamera)
  OXYGEN_COMPONENT_REQUIRES(detail::TransformComponent)

public:
  PerspectiveCamera() = default;
  explicit PerspectiveCamera(const PerspectiveCameraSettings& settings)
    : CameraSettingsOwner(settings)
  {
  }

  ~PerspectiveCamera() override = default;

  PerspectiveCamera(const PerspectiveCamera&) = default;
  PerspectiveCamera(PerspectiveCamera&&) = default;
  // To assign would go around the interface of the node.
  auto operator=(const PerspectiveCamera&) -> PerspectiveCamera& = delete;
  auto operator=(PerspectiveCamera&&) -> PerspectiveCamera& = delete;

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<PerspectiveCamera>(GetSettings());
  }

  //! Gets the vertical field of view (FOV) in radians.
  [[nodiscard]] auto GetFieldOfView() const noexcept -> float
  {
    return GetSettings().fov_y;
  }

  //! Gets the fixed aspect ratio (width/height).
  [[nodiscard]] auto GetAspectRatio() const noexcept -> float
  {
    return GetSettings().aspect_ratio;
  }

  //! Gets the near clipping plane distance.
  [[nodiscard]] auto GetNearPlane() const noexcept -> float
  {
    return GetSettings().near_plane;
  }

  //! Gets the far clipping plane distance.
  [[nodiscard]] auto GetFarPlane() const noexcept -> float
  {
    return GetSettings().far_plane;
  }

  //! Gets the framing policy.
  [[nodiscard]] auto GetAspectMode() const noexcept -> CameraAspectMode
  {
    return GetSettings().aspect_mode;
  }

  //! Gets the exposure settings.
  [[nodiscard]] auto Exposure() const noexcept -> const CameraExposure&
  {
    return GetSettings().exposure;
  }

  //! The viewport if one is set, and nothing for the full target.
  [[nodiscard]] auto GetViewport() const noexcept
    -> const std::optional<ViewPort>&
  {
    return GetSettings().viewport;
  }

  //! What the camera sees in this picture, or in its part of it. An update must
  //! have seen the node.
  OXGN_SCN_NDAPI auto SightIn(const ViewPort& picture) const -> CameraSight;

  //! The ray from the near plane through a point of the picture, in pixels
  //! from the top left. The camera is where the last update has put it.
  OXGN_SCN_NDAPI auto ScreenPointToRay(
    const Vec2& point, const ViewPort& picture) const -> Ray;

  //! Where a position is in the picture: x and y in pixels from the top
  //! left, and how far ahead of the camera it is. It can be beside the
  //! picture. Nothing for what is behind the camera.
  OXGN_SCN_NDAPI auto WorldToScreen(
    const Vec3& position, const ViewPort& picture) const -> std::optional<Vec3>;

  //! Returns the set viewport, or a default rectangle if unset.
  OXGN_SCN_NDAPI auto ActiveViewport() const -> ViewPort;

  //! Returns the extents of the camera's frustum at the near plane, in view
  //! space.
  OXGN_SCN_NDAPI auto ClippingRectangle() const -> Vec4;

  //! Computes the perspective projection matrix for this camera (engine
  //! canonical).
  OXGN_SCN_NDAPI auto ProjectionMatrix() const -> Mat4;

  //! Resolves Auto against this target while preserving authored camera state.
  OXGN_SCN_NDAPI auto ProjectionMatrix(const ViewPort& target) const -> Mat4;

protected:
  OXGN_SCN_API auto UpdateDependencies(
    const std::function<Component&(TypeId)>& get_component) noexcept
    -> void override;

private:
  [[nodiscard]] auto ResolveAspectRatio(const ViewPort& target) const -> float;

  detail::TransformComponent* transform_ { nullptr };
};

} // namespace oxygen::scene
