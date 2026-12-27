//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>

#include <glm/vec3.hpp>

#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::vortex::testing {

//! A scene of local lights.
class LitScene {
public:
  auto AddPoint(const scene::PointLightSettings& settings = {},
    const glm::vec3& place = glm::vec3 { 0.0F }) -> scene::SceneNode
  {
    return AddLight<scene::PointLight>(settings, place);
  }
  auto AddSpot(const scene::SpotLightSettings& settings = {},
    const glm::vec3& place = glm::vec3 { 0.0F }) -> scene::SceneNode
  {
    return AddLight<scene::SpotLight>(settings, place);
  }

  //! A local light whose place is too far away to be a number.
  auto AddPointOutOfNumbers() -> scene::SceneNode
  {
    constexpr auto kFar = glm::vec3 { 3.0e38F, 0.0F, 0.0F };
    auto far_away = scene_->CreateNode("Far away");
    EXPECT_TRUE(far_away.GetTransform().SetLocalPosition(kFar));
    auto light = scene_->CreateChildNode(far_away, "Lost local light");
    if (!light) {
      ADD_FAILURE() << "The scene takes no more nodes";
      return {};
    }
    EXPECT_TRUE(light->GetTransform().SetLocalPosition(kFar));
    EXPECT_TRUE(light->GetLight<scene::PointLight>().Attach());
    return *light;
  }

  [[nodiscard]] auto Get() const noexcept -> scene::Scene& { return *scene_; }
  //! As the selection of lights names it.
  [[nodiscard]] auto Generation() const noexcept -> std::uint64_t
  {
    return scene_->GetLifetimeId().get();
  }

private:
  template <typename LightType, typename Settings>
  auto AddLight(const Settings& settings, const glm::vec3& place)
    -> scene::SceneNode
  {
    auto light = scene_->CreateNode("Local light");
    EXPECT_TRUE(light.GetLight<LightType>().Attach(settings));
    EXPECT_TRUE(light.GetTransform().SetLocalPosition(place));
    return light;
  }

  std::shared_ptr<scene::Scene> scene_ {
    std::make_shared<scene::Scene>("Local lights"),
  };
};

} // namespace oxygen::vortex::testing
