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
#include <Oxygen/Scene/Camera/CameraType.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scripting/Api/Scene/Cameras.h>
#include <Oxygen/Scripting/Api/Scene/ComponentSettings.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Cameras.h> // IWYU pragma: keep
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

} // namespace oxygen::scripting::api::scene
