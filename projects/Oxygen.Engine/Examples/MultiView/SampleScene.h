//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <string>

#include "MultiView/Weather.h"
#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::examples::multiview {

//! A sphere, a cube, a cylinder and a cone in daylight, with a warm spot light
//! and a cool point light.
class SampleScene {
public:
  //! What the cameras look at.
  static constexpr auto kMiddle = glm::vec3 { -0.75F, 0.0F, 0.0F };

  //! \param scene It is empty, and lives longer than this.
  explicit SampleScene(scene::Scene& scene);

  //! Makes the cube shine, the cylinder clear, and the cone a mask.
  auto MixMaterials() -> void;

  //! Its local fog is around the sphere.
  [[nodiscard]] auto GetWeather() -> Weather& { return weather_; }
  [[nodiscard]] auto GetWeather() const -> const Weather& { return weather_; }

private:
  struct Shape {
    std::string name;
    std::shared_ptr<const data::GeometryAsset> geometry;
    glm::vec3 position { 0.0F };
    glm::vec3 angles { 0.0F }; //!< Around the axes, in degrees.
  };

  auto AddShape(const Shape& shape) -> scene::SceneNode;
  auto AddGround() -> void;
  auto AddLocalLights() -> void;

  observer_ptr<scene::Scene> scene_;
  Weather weather_;
  scene::SceneNode cube_;
  scene::SceneNode cylinder_;
  scene::SceneNode cone_;
};

} // namespace oxygen::examples::multiview
