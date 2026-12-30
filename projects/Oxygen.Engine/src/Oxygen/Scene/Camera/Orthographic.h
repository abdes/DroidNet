//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>

#include <glm/glm.hpp>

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

//! What an author says about an orthographic camera: the box that it sees, in
//! view space, and how.
struct OrthographicCameraSettings {
  //! Where the box begins on the left of the camera, in metres. What is on the
  //! left has a negative place.
  float left = -1.0F;
  //! Where the box ends on the right of the camera, in metres.
  float right = 1.0F;
  //! Where the box begins below the camera, in metres. What is below has a
  //! negative place.
  float bottom = -1.0F;
  //! Where the box ends above the camera, in metres.
  float top = 1.0F;
  //! What is closer than this is not drawn, in metres.
  float near_plane = 0.1F;
  //! What is farther than this is not drawn, in metres.
  float far_plane = 1000.0F;

  //! Fixed keeps left and right. Auto keeps the height and the middle, and
  //! derives the width from the shape of the target.
  CameraAspectMode aspect_mode = CameraAspectMode::kAuto;

  //! How bright the picture becomes, as with a real camera.
  CameraExposure exposure {};

  //! The part of the target that it fills; empty for the whole.
  std::optional<ViewPort> viewport;

  auto operator==(const OrthographicCameraSettings&) const -> bool = default;
};

//! Why these settings are not valid together; empty when they are.
OXGN_SCN_NDAPI auto ValidateSettings(const OrthographicCameraSettings& settings)
  -> std::optional<EditError>;

//! Orthographic camera component for 3D scene nodes
/*!
 Implements an orthographic projection camera for use in 3D scenes. This camera
 projects 3D points onto a 2D image plane using a cuboid (box) frustum, with no
 perspective foreshortening. Useful for 2D games, UI, CAD, and isometric views.

 ### Key Features
 - **Orthographic projection**: No perspective; objects retain their size
   regardless of depth.
 - **Configurable extents**: Set left, right, bottom, top, near, and far planes.
 - **Viewport support**: Allows rendering to subregions of the screen.
 - **Scene node integration**: Always attached to a node with a transform.

 ### Usage Patterns
 Attach to a scene node to define an orthographic view for rendering. Adjust
 extents to match the desired view region and output resolution. Use the
 transform component for camera position and orientation.

 ### Architecture Notes
 - The camera's transform is always provided by the owning node's
   TransformComponent.
 - Projection parameters are independent of position/orientation.
 - The near and far planes limit the visible range and affect depth buffer
   precision.

 @note Orthographic projection does not perform perspective division; w is
 always 1.0 after projection.
 @see TransformComponent
*/
class OrthographicCamera final
  : public Component,
    public detail::CameraSettingsOwner<OrthographicCameraSettings> {
  OXYGEN_COMPONENT(OrthographicCamera)
  OXYGEN_COMPONENT_REQUIRES(detail::TransformComponent)

public:
  OrthographicCamera() = default;
  explicit OrthographicCamera(const OrthographicCameraSettings& settings)
    : CameraSettingsOwner(settings)
  {
  }

  ~OrthographicCamera() override = default;

  OrthographicCamera(const OrthographicCamera&) = default;
  OrthographicCamera(OrthographicCamera&&) = default;
  // To assign would go around the interface of the node.
  auto operator=(const OrthographicCamera&) -> OrthographicCamera& = delete;
  auto operator=(OrthographicCamera&&) -> OrthographicCamera& = delete;

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<OrthographicCamera>(GetSettings());
  }

  //! Gets the orthographic extents as (left, right, bottom, top, near, far).
  [[nodiscard]] auto GetExtents() const noexcept -> std::array<float, 6>
  {
    const auto& box = GetSettings();
    return {
      box.left,
      box.right,
      box.bottom,
      box.top,
      box.near_plane,
      box.far_plane,
    };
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

  //! Returns the extents of the camera's box at the near plane, in view space,
  //! resolved against the active viewport.
  OXGN_SCN_NDAPI auto ClippingRectangle() const -> Vec4;

  //! Computes the orthographic projection matrix for this camera (engine
  //! canonical) against its active viewport.
  OXGN_SCN_NDAPI auto ProjectionMatrix() const -> Mat4;

  //! Computes the projection for one render target without changing state.
  OXGN_SCN_NDAPI auto ProjectionMatrix(const ViewPort& target) const -> Mat4;

protected:
  OXGN_SCN_API auto UpdateDependencies(
    const std::function<Component&(TypeId)>& get_component) noexcept
    -> void override;

private:
  //! Returns (left, right, bottom, top) after applying the framing policy.
  [[nodiscard]] auto ResolveExtents(const ViewPort& target) const
    -> std::array<float, 4>;

  detail::TransformComponent* transform_ { nullptr };
};

} // namespace oxygen::scene
