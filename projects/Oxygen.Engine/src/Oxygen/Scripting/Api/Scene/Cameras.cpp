//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <utility>
#include <variant>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/VariantHelpers.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Camera/CameraType.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scripting/Api/Scene/Cameras.h>
#include <Oxygen/Scripting/Api/Scene/ComponentSettings.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Cameras.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Api/Scene/Rays.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Changes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

namespace {

  using oxygen::scene::CameraType;
  using oxygen::scene::OrthographicCamera;
  using oxygen::scene::PerspectiveCamera;

  template <CameraType Component>
  auto Attach(SceneNode& node,
    const std::optional<typename Component::Settings>& settings)
    -> Result<Camera, Failure>
  {
    if (auto done = AttachWith(node.GetCamera<Component>(), settings); !done) {
      return Err(std::move(done).error());
    }
    return Ok(Camera { node });
  }

  auto SettingsOf(const SceneNode& node) -> std::optional<CameraSettings>
  {
    return PresentSettings<CameraSettings>(node.GetCamera<PerspectiveCamera>(),
      node.GetCamera<OrthographicCamera>());
  }

  //! What `look(camera, picture)` answers for the camera of the node. Nothing
  //! without a picture, or before an update has seen the node.
  template <typename Look>
  auto InPicture(const Asking& now, const SceneNode& node, const Look& look)
    -> decltype(look(
      std::declval<const PerspectiveCamera&>(), std::declval<ViewPort>()))
  {
    const auto frame = now.Frame();
    const auto main = frame != nullptr ? frame->GetMainPicture() : std::nullopt;
    if (!main || !node.GetTransform().GetWorldPosition()) {
      return std::nullopt;
    }
    // Points are counted from the picture, wherever it is in the window.
    const auto picture
      = ViewPort { .width = main->place.width, .height = main->place.height };
    if (const auto camera = node.GetCameraAs<PerspectiveCamera>()) {
      return look(camera->get(), picture);
    }
    if (const auto camera = node.GetCameraAs<OrthographicCamera>()) {
      return look(camera->get(), picture);
    }
    return std::nullopt;
  }

} // namespace

auto GetCamera(const Asking& /*now*/, const SceneNode& self)
  -> std::optional<Camera>
{
  return self.HasCamera() ? std::optional { Camera { self } } : std::nullopt;
}

auto AttachPerspectiveCamera(const Changing& /*now*/, SceneNode& self,
  const std::optional<PerspectiveCameraSettings>& settings)
  -> Result<Camera, Failure>
{
  return Attach<PerspectiveCamera>(self, settings);
}

auto AttachOrthographicCamera(const Changing& /*now*/, SceneNode& self,
  const std::optional<OrthographicCameraSettings>& settings)
  -> Result<Camera, Failure>
{
  return Attach<OrthographicCamera>(self, settings);
}

auto DetachCamera(const Changing& /*now*/, SceneNode& self) -> bool
{
  return self.DetachCamera();
}

auto GetKind(const Asking& /*now*/, const Camera& self)
  -> WhileThere<CameraKind>
{
  const auto settings = SettingsOf(self.Node());
  if (!settings) {
    return std::nullopt;
  }
  return std::holds_alternative<PerspectiveCameraSettings>(*settings)
    ? CameraKind::kPerspective
    : CameraKind::kOrthographic;
}

auto GetSettings(const Asking& /*now*/, const Camera& self)
  -> std::optional<CameraSettings>
{
  return SettingsOf(self.Node());
}

auto SetSettings(const Changing& /*now*/, Camera& self,
  const Changes<CameraSettings>& changes) -> Result<void, Failure>
{
  auto& node = self.Node();
  return SetChanged(SettingsOf(node), changes,
    Overloads {
      [&node](
        const PerspectiveCameraSettings& changed) -> Result<void, Failure> {
        return SetWith(node.GetCamera<PerspectiveCamera>(), changed);
      },
      [&node](
        const OrthographicCameraSettings& changed) -> Result<void, Failure> {
        return SetWith(node.GetCamera<OrthographicCamera>(), changed);
      },
    });
}

auto ScreenPointToRay(const Asking& now, const Camera& self, const Vec3& point)
  -> std::optional<Ray>
{
  return InPicture(now, self.Node(),
    [&point](
      const auto& camera, const ViewPort& picture) -> std::optional<Ray> {
      return Ray { camera.ScreenPointToRay(Vec2 { point }, picture) };
    });
}

auto WorldToScreen(const Asking& now, const Camera& self, const Vec3& position)
  -> std::optional<Vec3>
{
  return InPicture(now, self.Node(),
    [&position](
      const auto& camera, const ViewPort& picture) -> std::optional<Vec3> {
      return camera.WorldToScreen(position, picture);
    });
}

} // namespace oxygen::scripting::api::scene
