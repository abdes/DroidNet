//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <random>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>

#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/SceneLocalLightsTest.h>

namespace oxygen::vortex::testing {
namespace {

  //! Whatever is done to the lights, in any order, they are those that
  //! would be there if all were made anew.
  class SceneLocalLightsEditsTest
    : public SceneLocalLightsTest,
      public ::testing::WithParamInterface<unsigned> {
  protected:
    auto Chance(const unsigned one_in) -> bool
    {
      return random_() % one_in == 0U;
    }
    auto Somewhere() -> glm::vec3
    {
      constexpr auto kSize = 200U;
      return { static_cast<float>(random_() % kSize),
        static_cast<float>(random_() % kSize), 0.0F };
    }

    template <typename LightType> auto Change(scene::SceneNode& node) -> bool
    {
      constexpr auto kKinds = 4U;
      const auto value = static_cast<float>((random_() % 100U) + 1U);
      auto light = node.GetLight<LightType>();
      switch (random_() % kKinds) {
      case 0U:
        return light.SetRange(value);
      case 1U:
        return light.SetLuminousFluxLm(value);
      case 2U:
        return light.SetCastsShadows(Chance(2U));
      default:
        return light.SetAffectsWorld(Chance(2U));
      }
    }

    auto Edit() -> void
    {
      constexpr auto kKinds = 7U;
      if (nodes_.empty() || Chance(4U)) {
        nodes_.push_back(Chance(2U) ? Scene().AddPoint({}, Somewhere())
                                    : Scene().AddSpot({}, Somewhere()));
        return;
      }
      auto& light = nodes_.at(random_() % nodes_.size());
      const auto is_point = light.GetLightAs<scene::PointLight>().has_value();
      auto done = true;
      switch (random_() % kKinds) {
      case 0U:
        done = light.GetTransform().SetLocalPosition(Somewhere());
        break;
      case 1U:
        done = light.GetFlags().SetLocalValue(
          scene::SceneNodeFlags::kVisible, Chance(2U));
        break;
      case 2U:
        // The other kind, at the same node.
        done = light.DetachLight()
          && (is_point ? light.GetLight<scene::SpotLight>().Attach()
                       : light.GetLight<scene::PointLight>().Attach());
        break;
      case 3U:
        std::swap(light, nodes_.back());
        done = Scene().Get().DestroyNode(nodes_.back());
        nodes_.pop_back();
        break;
      default:
        done = is_point ? Change<scene::PointLight>(light)
                        : Change<scene::SpotLight>(light);
        break;
      }
      EXPECT_TRUE(done);
    }

    //! A row that was another light's in the last frames is not given out
    //! yet.
    auto CheckIndices() -> void
    {
      constexpr auto kFramesOnTheirWay = 2U;
      const auto lights = Kept().Lights();
      auto now = std::vector<scene::NodeHandle> {};
      for (const auto& light : lights.rows) {
        now.push_back(light.source_node);
      }
      for (const auto& before : last_owners_) {
        for (auto row = std::size_t { 0U }; row < before.size(); ++row) {
          EXPECT_TRUE(!before.at(row).IsValid() || !now.at(row).IsValid()
            || before.at(row) == now.at(row))
            << "row " << row << " stands for two lights";
        }
      }
      last_owners_.push_back(std::move(now));
      if (last_owners_.size() > kFramesOnTheirWay) {
        last_owners_.erase(last_owners_.begin());
      }
    }

    // The same in each run.
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    std::mt19937 random_ { GetParam() };
    std::vector<scene::SceneNode> nodes_;
    //! Of the frames that the GPU may still draw.
    std::vector<std::vector<scene::NodeHandle>> last_owners_;
  };

  NOLINT_TEST_P(SceneLocalLightsEditsTest, LightsAreThoseThatTheSceneHasNow)
  {
    constexpr auto kFrames = 80U;
    constexpr auto kMostEdits = 6U;
    for (auto i = 0U; i < kFrames && !HasFailure(); ++i) {
      SCOPED_TRACE(i);
      StartFrame();
      // Not at all, once, or again after it was edited in the same frame.
      for (auto lit = random_() % 3U; lit > 0U; --lit) {
        for (auto edits = random_() % kMostEdits; edits > 0U; --edits) {
          Edit();
        }
        Gfx().SetFailSubmission(Chance(10U));
        Light();
        Gfx().SetFailSubmission(false);
      }
      CheckIndices();
    }
  }

  INSTANTIATE_TEST_SUITE_P(
    Seeds, SceneLocalLightsEditsTest, ::testing::Range(0U, 16U));

} // namespace
} // namespace oxygen::vortex::testing
