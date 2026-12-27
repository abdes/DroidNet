//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <limits>
#include <random>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Shadows/Internal/LightReach.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>

namespace oxygen::vortex::shadows::internal::testing {
namespace {

  auto Find(const LightReach& reach, const std::size_t light_count,
    const glm::vec4& sphere) -> std::vector<bool>
  {
    auto touched = std::vector<LocalLightIndex> {};
    reach.FindTouched(sphere, touched);
    auto found = std::vector<bool>(light_count);
    for (const auto light : touched) {
      found.at(light.get()) = true;
    }
    return found;
  }

  NOLINT_TEST(LightReachTest, NothingIsFoundWithoutLights)
  {
    const auto reach = LightReach {};
    EXPECT_TRUE(Find(reach, 0U, { 0.0F, 0.0F, 0.0F, 1.0F }).empty());
  }

  NOLINT_TEST(LightReachTest, LightsAreFoundAcrossSquaresAndHeights)
  {
    const auto lights = std::array {
      LightSphere {
        .light = LocalLightIndex { 0U },
        .position = { 19.0F, 0.0F, 0.0F },
        .range = 5.0F,
      },
      LightSphere {
        .light = LocalLightIndex { 1U },
        .position = { -1000.0F, 40.0F, 0.0F },
        .range = 5.0F,
      },
      // The same ground as the first one, but far above it.
      LightSphere {
        .light = LocalLightIndex { 2U },
        .position = { 19.0F, 0.0F, 100.0F },
        .range = 5.0F,
      },
      // It reaches everything around.
      LightSphere {
        .light = LocalLightIndex { 3U },
        .position = { 0.0F, 0.0F, 0.0F },
        .range = 5000.0F,
      },
    };
    auto reach = LightReach {};
    reach.Rebuild(lights);
    EXPECT_EQ(Find(reach, 4U, { 23.0F, 0.0F, 0.0F, 1.0F }),
      (std::vector { true, false, false, true }));
    EXPECT_EQ(Find(reach, 4U, { -1000.0F, 40.0F, 0.0F, 1.0F }),
      (std::vector { false, true, false, true }));
    EXPECT_EQ(Find(reach, 4U, { 0.0F, 0.0F, 9000.0F, 1.0F }),
      (std::vector { false, false, false, false }));
  }

  //! Nobody knows how large it is, so its shadow could be anywhere.
  NOLINT_TEST(LightReachTest, SphereWithoutASizeReachesAllLights)
  {
    const auto lights = std::array {
      LightSphere {
        .light = LocalLightIndex { 1U },
        .position = { 0.0F, 0.0F, 0.0F },
        .range = 5.0F,
      },
      LightSphere {
        .light = LocalLightIndex { 2U },
        .position = { 900.0F, 0.0F, 0.0F },
        .range = 5.0F,
      },
    };
    auto reach = LightReach {};
    reach.Rebuild(lights);
    constexpr auto kEndless = std::numeric_limits<float>::infinity();
    for (const auto size : { 0.0F, -1.0F, kEndless }) {
      EXPECT_EQ(Find(reach, 3U, { 0.0F, 0.0F, 0.0F, size }),
        (std::vector { false, true, true }));
    }
  }

  //! At places that are no whole number of squares any more, and at none.
  NOLINT_TEST(LightReachTest, PlacesThatNobodyCanComputeWithDoNoHarm)
  {
    constexpr auto kFar = 1.0e30F;
    constexpr auto kNowhere = std::numeric_limits<float>::quiet_NaN();
    const auto lights = std::array {
      LightSphere {
        .light = LocalLightIndex { 0U },
        .position = { kFar, kFar, 0.0F },
        .range = 5.0F,
      },
      LightSphere {
        .light = LocalLightIndex { 1U },
        .position = { kNowhere, 0.0F, 0.0F },
        .range = 5.0F,
      },
      LightSphere {
        .light = LocalLightIndex { 2U },
        .position = { 0.0F, 0.0F, 0.0F },
        .range = 5.0F,
      },
    };
    auto reach = LightReach {};
    reach.Rebuild(lights);
    EXPECT_EQ(Find(reach, 3U, { 0.0F, 0.0F, 0.0F, 1.0F }),
      (std::vector { false, false, true }));
  }

  //! It finds the same lights as a test of each pair.
  NOLINT_TEST(LightReachTest, RandomSpheresFindWhatEachPairFinds)
  {
    constexpr auto kSeeds = 16U;
    constexpr auto kLights = 200U;
    constexpr auto kSpheres = 500U;
    // Close to the edge, the grid may find one more.
    constexpr auto kClose = 0.05F;
    for (auto seed = 0U; seed < kSeeds; ++seed) {
      SCOPED_TRACE(seed);
      // The same in each run.
      // NOLINTNEXTLINE(bugprone-random-generator-seed)
      auto random = std::mt19937 { seed };
      auto place = std::uniform_real_distribution { -400.0F, 400.0F };
      auto range = std::uniform_real_distribution { 0.5F, 120.0F };
      auto lights = std::vector<LightSphere> {};
      for (auto i = 0U; i < kLights; ++i) {
        lights.push_back({
          .light = LocalLightIndex { i },
          .position = { place(random), place(random), place(random) * 0.1F },
          .range = range(random),
        });
      }
      auto reach = LightReach {};
      reach.Rebuild(lights);
      for (auto i = 0U; i < kSpheres; ++i) {
        const auto sphere = glm::vec4 {
          place(random),
          place(random),
          place(random) * 0.1F,
          range(random) * 0.1F,
        };
        const auto found = Find(reach, kLights, sphere);
        for (const auto& light : lights) {
          const auto apart = glm::distance(glm::vec3 { sphere }, light.position)
            - (light.range + sphere.w);
          const auto is_found = found.at(light.light.get());
          EXPECT_TRUE(is_found || apart > 0.0F);
          EXPECT_TRUE(!is_found || apart <= (sphere.w * kClose) + kClose);
        }
      }
    }
  }

} // namespace
} // namespace oxygen::vortex::shadows::internal::testing
