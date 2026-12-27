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

//! A scene of lamps.
class LitScene {
public:
  auto AddPoint(const scene::PointLightSettings& settings = {},
    const glm::vec3& place = glm::vec3 { 0.0F }) -> scene::SceneNode
  {
    return AddLamp<scene::PointLight>(settings, place);
  }
  auto AddSpot(const scene::SpotLightSettings& settings = {},
    const glm::vec3& place = glm::vec3 { 0.0F }) -> scene::SceneNode
  {
    return AddLamp<scene::SpotLight>(settings, place);
  }

  //! A lamp whose place is too far away to be a number.
  auto AddPointOutOfNumbers() -> scene::SceneNode
  {
    constexpr auto kFar = glm::vec3 { 3.0e38F, 0.0F, 0.0F };
    auto far_away = scene_->CreateNode("Far away");
    EXPECT_TRUE(far_away.GetTransform().SetLocalPosition(kFar));
    auto lamp = scene_->CreateChildNode(far_away, "Lost lamp");
    if (!lamp) {
      ADD_FAILURE() << "The scene takes no more nodes";
      return {};
    }
    EXPECT_TRUE(lamp->GetTransform().SetLocalPosition(kFar));
    EXPECT_TRUE(lamp->GetLight<scene::PointLight>().Attach());
    return *lamp;
  }

  [[nodiscard]] auto Get() const noexcept -> scene::Scene& { return *scene_; }
  //! As the selection of lights names it.
  [[nodiscard]] auto Generation() const noexcept -> std::uint64_t
  {
    return scene_->GetLifetimeId().get();
  }

private:
  template <typename Lamp, typename Settings>
  auto AddLamp(const Settings& settings, const glm::vec3& place)
    -> scene::SceneNode
  {
    auto lamp = scene_->CreateNode("Lamp");
    EXPECT_TRUE(lamp.GetLight<Lamp>().Attach(settings));
    EXPECT_TRUE(lamp.GetTransform().SetLocalPosition(place));
    return lamp;
  }

  std::shared_ptr<scene::Scene> scene_ {
    std::make_shared<scene::Scene>("Lamps"),
  };
};

} // namespace oxygen::vortex::testing
