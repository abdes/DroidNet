//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string_view>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::examples::multiview {

struct CameraPose {
  glm::vec3 from { 0.0F };
  glm::vec3 at { 0.0F };
};

//! Adds a camera that follows the shape of whatever it is drawn to.
[[nodiscard]] auto AddCamera(scene::Scene& scene, std::string_view name,
  const CameraPose& pose) -> scene::SceneNode;

//! Puts a camera at another place.
auto MoveCamera(const scene::SceneNode& camera, const CameraPose& pose) -> void;

//! Where the camera sees a place, in pixels of the window.
/*!
 \return None when it is behind the camera.
*/
[[nodiscard]] auto FindOnScreen(const scene::SceneNode& camera,
  const ViewPort& viewport, const glm::vec3& place) -> std::optional<glm::vec2>;

} // namespace oxygen::examples::multiview
