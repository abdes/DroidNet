//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>
#include <variant>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/Rays.h>
#include <Oxygen/Scripting/Api/Scene/SameNode.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Changes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::OrthographicCameraSettings;
using oxygen::scene::PerspectiveCameraSettings;
using oxygen::scene::SceneNode;

enum class CameraKind : std::uint8_t {
  kPerspective,
  kOrthographic,
};

//! The settings of a camera, of whatever kind.
using CameraSettings
  = std::variant<PerspectiveCameraSettings, OrthographicCameraSettings>;

//! The camera of a node. It is gone when the node has none any more.
class Camera {
public:
  explicit Camera(SceneNode node)
    : node_(std::move(node))
  {
  }

  [[nodiscard]] auto Node(this auto& self) -> auto& { return self.node_; }

  [[nodiscard]] auto operator==(const Camera& other) const -> bool
  {
    return AreSameNode(node_, other.node_);
  }

private:
  SceneNode node_;
};

//=== On a node ===---------------------------------------------------------//

//! The camera of the node, or nil when it has none.
auto GetCamera(const Asking& now, const SceneNode& self)
  -> std::optional<Camera>;

//! Gives the node a camera that sees like an eye: what is far away is small.
//! What `settings` does not name has its usual value. Refused when the node has
//! a camera already.
auto AttachPerspectiveCamera(const Changing& now, SceneNode& self,
  const std::optional<PerspectiveCameraSettings>& settings)
  -> Result<Camera, Failure>;

//! Gives the node a camera to which all things keep their size, however far
//! they are. What `settings` does not name has its usual value. Refused when
//! the node has a camera already.
auto AttachOrthographicCamera(const Changing& now, SceneNode& self,
  const std::optional<OrthographicCameraSettings>& settings)
  -> Result<Camera, Failure>;

//! Takes the camera away from the node. False when it has none.
auto DetachCamera(const Changing& now, SceneNode& self) -> bool;

//=== On a camera ===-------------------------------------------------------//

//! What kind of camera it is. It decides which settings the camera has.
auto GetKind(const Asking& now, const Camera& self) -> WhileThere<CameraKind>;

//! The settings of the camera.
auto GetSettings(const Asking& now, const Camera& self)
  -> std::optional<CameraSettings>;

//! Changes several settings together, and leaves the others as they are. Both
//! planes are changed this way: the far one is always beyond the near one.
auto SetSettings(const Changing& now, Camera& self,
  const Changes<CameraSettings>& changes) -> Result<void, Failure>;

//=== Between the picture and the scene ===--------------------------------//

//! The ray from the camera through a point of the picture, such as
//! `oxygen.input.mouse.position`: pixels from the top left, and `z` does not
//! count. The camera is where the last picture was taken from. Nil when there
//! is no picture.
auto ScreenPointToRay(const Asking& now, const Camera& self, const Vec3& point)
  -> std::optional<Ray>;

//! Where a position of the world is in the picture: `x` and `y` in pixels from
//! the top left, and in `z` how far ahead of the camera it is. It can be
//! beside the picture. Nil when it is behind the camera, and when there is no
//! picture.
auto WorldToScreen(const Asking& now, const Camera& self, const Vec3& position)
  -> std::optional<Vec3>;

} // namespace oxygen::scripting::api::scene

namespace oxygen::scripting::api {

//! The range of depths is for a renderer that draws in layers.
template <> struct ScriptView<ViewPort> {
  static constexpr auto kHidden
    = std::tuple { &ViewPort::min_depth, &ViewPort::max_depth };
};
template <> struct ScriptView<scene::CameraSettings> {
  static constexpr const char* kName = "CameraSettings";
};

} // namespace oxygen::scripting::api
