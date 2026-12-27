//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string>
#include <string_view>

#include "MultiView/Cameras.h"
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/trigonometric.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Transforms/NodeFrame.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::examples::multiview {

auto AddCamera(scene::Scene& scene, const std::string_view name,
  const CameraPose& pose) -> scene::SceneNode
{
  constexpr auto kFieldOfView = 45.0F; // degrees
  auto node = scene.CreateNode(std::string { name });
  auto camera = node.GetCamera<scene::PerspectiveCamera>();
  CHECK_F(camera.Attach(), "Failed to attach the camera {}", name);
  CHECK_F(camera.SetFieldOfView(glm::radians(kFieldOfView)));
  CHECK_F(camera.SetClipPlanes(0.1F, 10'000.0F));
  MoveCamera(node, pose);
  return node;
}

auto MoveCamera(const scene::SceneNode& camera, const CameraPose& pose) -> void
{
  auto transform = camera.GetTransform();
  transform.SetLocalPosition(pose.from);
  transform.SetLocalRotation(
    transforms::LookRotation({ .forward = pose.at - pose.from }));
}

auto FindOnScreen(const scene::SceneNode& camera, const ViewPort& viewport,
  const glm::vec3& place) -> std::optional<glm::vec2>
{
  const auto lens = camera.GetCameraAs<scene::PerspectiveCamera>();
  const auto position = camera.GetTransform().GetLocalPosition();
  const auto rotation = camera.GetTransform().GetLocalRotation();
  if (!lens || !position || !rotation) {
    return std::nullopt;
  }
  const auto clip = lens->get().ProjectionMatrix(viewport)
    * transforms::NodeViewMatrix(*position, *rotation)
    * glm::vec4 { place, 1.0F };
  if (clip.w <= 0.0F) {
    return std::nullopt;
  }
  return glm::vec2 {
    viewport.top_left_x + (((clip.x / clip.w) + 1.0F) * 0.5F * viewport.width),
    viewport.top_left_y + ((1.0F - (clip.y / clip.w)) * 0.5F * viewport.height),
  };
}

} // namespace oxygen::examples::multiview
