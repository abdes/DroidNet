//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <cstddef>
#include <limits>
#include <random>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::shadows::internal::testing {
namespace {

  auto MakeLight(const LocalLightKind kind) -> LocalLight
  {
    return {
      .source_node = {},
      .kind = kind,
      .position = { 1.0F, 2.0F, 3.0F },
      .range = 10.0F,
      .direction = glm::normalize(glm::vec3 { 1.0F, -2.0F, 0.5F }),
      .outer_cone_half_angle_radians = 0.4F,
    };
  }

  //! Whether a point can be seen on a side of a map, as the GPU decides it.
  auto IsOnSide(const LocalShadowDepth& depth, const std::size_t side,
    const glm::vec3 point) -> bool
  {
    const auto clip = depth.matrices.at(side) * glm::vec4 { point, 1.0F };
    return clip.w > 0.0F && std::abs(clip.x) <= clip.w
      && std::abs(clip.y) <= clip.w && clip.z >= 0.0F && clip.z <= clip.w;
  }

  //! No part of a shape is on a side that is not found.
  NOLINT_TEST(LocalShadowProjectionTest, AllSidesThatASphereIsOnAreFound)
  {
    constexpr auto kSpheres = 2'000U;
    constexpr auto kPoints = 50U;
    // The same in each run.
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    auto random = std::mt19937 { 7U };
    auto along = std::uniform_real_distribution { -8.0F, 8.0F };
    auto size = std::uniform_real_distribution { 0.05F, 2.0F };
    auto unit = std::uniform_real_distribution { -1.0F, 1.0F };
    for (const auto kind : { LocalLightKind::kPoint, LocalLightKind::kSpot }) {
      const auto light = MakeLight(kind);
      const auto depth = DescribeShadowDepth(light, 512U);
      const auto all = AllSides(depth.is_cube);
      for (auto i = 0U; i < kSpheres; ++i) {
        const auto middle = light.position
          + glm::vec3 { along(random), along(random), along(random) };
        const auto radius = size(random);
        const auto found = FindTouchedSides(light, { middle, radius });
        EXPECT_TRUE((found & ~all).none());
        for (auto point = 0U; point < kPoints; ++point) {
          const auto inside
            = glm::vec3 { unit(random), unit(random), unit(random) };
          if (glm::length(inside) > 1.0F) {
            continue;
          }
          for (auto side = std::size_t { 0U }; side < all.count(); ++side) {
            EXPECT_TRUE(found.test(side)
              || !IsOnSide(depth, side, middle + (inside * radius)))
              << "side " << side;
          }
        }
      }
    }
  }

  //! What is small and in the middle of a side is on no other one.
  NOLINT_TEST(LocalShadowProjectionTest, SmallSphereIsOnOneSideOnly)
  {
    const auto light = MakeLight(LocalLightKind::kPoint);
    for (auto axis = 0; axis < 3; ++axis) {
      for (const auto away : { -3.0F, 3.0F }) {
        auto middle = light.position;
        middle[axis] += away;
        EXPECT_EQ(FindTouchedSides(light, { middle, 0.5F }).count(), 1U);
      }
    }
    const auto spot = MakeLight(LocalLightKind::kSpot);
    const auto ahead = spot.position + (3.0F * spot.direction);
    const auto behind = spot.position - (3.0F * spot.direction);
    EXPECT_TRUE(FindTouchedSides(spot, { ahead, 0.5F }).any());
    EXPECT_TRUE(FindTouchedSides(spot, { behind, 0.5F }).none());
  }

  NOLINT_TEST(LocalShadowProjectionTest, SphereWithoutASizeIsOnAllSides)
  {
    constexpr auto kEndless = std::numeric_limits<float>::infinity();
    const auto far_away = glm::vec3 { 900.0F, 0.0F, 0.0F };
    for (const auto size : { 0.0F, kEndless }) {
      EXPECT_EQ(
        FindTouchedSides(MakeLight(LocalLightKind::kPoint), { far_away, size }),
        AllSides(true));
      EXPECT_EQ(
        FindTouchedSides(MakeLight(LocalLightKind::kSpot), { far_away, size }),
        AllSides(false));
    }
  }

} // namespace
} // namespace oxygen::vortex::shadows::internal::testing
