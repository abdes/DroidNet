//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/VariantHelpers.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/ScenePrep/ViewStages.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep::testing {
namespace {

  using data::LodIndex;
  using data::pak::geometry::kMaxLodCount;
  using scene::DistancePolicy;
  using scene::FixedPolicy;
  using scene::LodPolicy;
  using scene::ScreenSpaceErrorPolicy;

  constexpr auto kFocalLength = 900.0F;
  constexpr auto kSphere = glm::vec4 { 5.0F, -3.0F, 2.0F, 1.5F };

  auto CameraAt(const float distance) -> LodCamera
  {
    return {
      .position = glm::vec3 { kSphere } + glm::vec3 { distance, 0.0F, 0.0F },
      .focal_length = kFocalLength,
    };
  }

  //! What a policy says, in its own words and one border after the other.
  auto FollowPolicy(const LodPolicy& policy, const std::size_t lod_count,
    const std::size_t shown, const float distance) -> std::size_t
  {
    const auto walk
      = [&](const std::size_t border_count, const auto& goes_coarser,
          const auto& goes_finer) -> std::size_t {
      auto lod = shown;
      while (lod < border_count && goes_coarser(lod)) {
        ++lod;
      }
      while (lod > 0U && goes_finer(lod - 1U)) {
        --lod;
      }
      return lod;
    };
    return std::visit(
      Overloads {
        [&](const FixedPolicy& fixed) -> std::size_t {
          return std::min<std::size_t>(fixed.index.get(), lod_count - 1U);
        },
        [&](const DistancePolicy& by_distance) -> std::size_t {
          const auto radii = distance / kSphere.w;
          const auto& borders = by_distance.thresholds;
          const auto margin = by_distance.hysteresis_ratio;
          return walk((std::min)(lod_count - 1U, borders.size()),
            [&](const std::size_t k) -> bool {
              return radii >= borders.at(k) * (1.0F + margin);
            },
            [&](const std::size_t k) -> bool {
              return radii < borders.at(k) * (1.0F - margin);
            });
        },
        [&](const ScreenSpaceErrorPolicy& by_size) -> std::size_t {
          const auto pixels = kFocalLength * kSphere.w / distance;
          return walk(
            (std::min)(lod_count - 1U, by_size.enter_finer_sse.size()),
            [&](const std::size_t k) -> bool {
              return pixels <= by_size.exit_coarser_sse.at(k);
            },
            [&](const std::size_t k) -> bool {
              return pixels > by_size.enter_finer_sse.at(k);
            });
        },
      },
      policy);
  }

  //! One of each kind, with a border between all LODs that a geometry can have.
  auto MakePolicies() -> std::vector<LodPolicy>
  {
    return {
      FixedPolicy { .index = LodIndex { 0U } },
      FixedPolicy { .index = LodIndex { 3U } },
      DistancePolicy {
        .thresholds = { 4.0F, 8.0F, 16.0F, 32.0F, 64.0F, 128.0F, 256.0F },
        .hysteresis_ratio = 0.1F,
      },
      DistancePolicy {
        .thresholds = { 10.0F, 20.0F },
        .hysteresis_ratio = 0.0F,
      },
      ScreenSpaceErrorPolicy {
        .enter_finer_sse = { 200.0F, 100.0F, 50.0F, 25.0F, 12.0F, 6.0F, 3.0F },
        .exit_coarser_sse = { 180.0F, 90.0F, 45.0F, 22.0F, 10.0F, 5.0F, 2.0F },
      },
    };
  }

  //! A shape for each policy and each number of LODs, all at one place.
  struct ShapeCase {
    LodPolicy policy;
    std::size_t lod_count { 1U };
    ShapeIndex index;
  };

  class ChooseLodsTest : public ::testing::Test {
  protected:
    auto SetUp() -> void override
    {
      for (const auto& policy : MakePolicies()) {
        for (auto count = std::size_t { 1U }; count <= kMaxLodCount; ++count) {
          Add(policy, count);
        }
      }
    }

    auto Add(const LodPolicy& policy, const std::size_t lod_count) -> ShapeIndex
    {
      const auto index
        = ShapeIndex { static_cast<std::uint32_t>(cases_.size()) };
      cases_.push_back({
        .policy = policy,
        .lod_count = lod_count,
        .index = index,
      });
      inputs_.Put(index, kSphere, scene::MakeLodBorders(policy, lod_count));
      return index;
    }

    LodInputs inputs_;
    std::vector<ShapeCase> cases_;
  };

  //! The camera goes away and comes back, in steps that are never at a border.
  NOLINT_TEST_F(ChooseLodsTest, EachShapeShowsWhatItsPolicySays)
  {
    constexpr auto kSteps = 700;
    constexpr auto kNearest = 0.5F;
    constexpr auto kGrowth = 1.0137F;
    auto view = ShownLods {};
    auto expected = std::vector<std::size_t>(cases_.size());
    auto coarsest = std::vector<std::size_t>(cases_.size());
    for (auto step = -kSteps; step <= kSteps; ++step) {
      const auto distance = kNearest
        * std::pow(kGrowth, static_cast<float>(kSteps - std::abs(step)));
      ChooseLods(inputs_, CameraAt(distance), view);
      for (auto i = std::size_t { 0U }; i < cases_.size(); ++i) {
        const auto& shape = cases_.at(i);
        expected.at(i) = FollowPolicy(
          shape.policy, shape.lod_count, expected.at(i), distance);
        ASSERT_EQ(view.At(shape.index).get(), expected.at(i))
          << "policy " << shape.policy.index() << " with " << shape.lod_count
          << " LODs, at " << distance;
        coarsest.at(i) = (std::max)(coarsest.at(i), expected.at(i));
      }
    }
    // The camera was far enough to see all LODs of those with all borders.
    EXPECT_EQ(std::ranges::max(coarsest), kMaxLodCount - 1U);
  }

  NOLINT_TEST_F(ChooseLodsTest, ShapeAtABorderStaysAtItsLod)
  {
    const auto shape = Add(
      DistancePolicy { .thresholds = { 10.0F }, .hysteresis_ratio = 0.1F }, 2U);
    auto from_near = ShownLods {};
    auto from_far = ShownLods {};
    ChooseLods(inputs_, CameraAt(kSphere.w), from_near);
    ChooseLods(inputs_, CameraAt(kSphere.w * 100.0F), from_far);

    for (const auto radii : { 10.5F, 9.5F, 10.9F, 9.1F, 10.0F }) {
      ChooseLods(inputs_, CameraAt(kSphere.w * radii), from_near);
      ChooseLods(inputs_, CameraAt(kSphere.w * radii), from_far);
      EXPECT_EQ(from_near.At(shape), LodIndex { 0U });
      EXPECT_EQ(from_far.At(shape), LodIndex { 1U });
    }
  }

  //! A camera that jumps does not leave a shape at a LOD for another distance.
  NOLINT_TEST_F(ChooseLodsTest, JumpGoesOverSeveralLods)
  {
    const auto shape = Add(
      DistancePolicy {
        .thresholds = { 2.0F, 10.0F },
        .hysteresis_ratio = 0.1F,
      },
      3U);
    auto view = ShownLods {};
    ChooseLods(inputs_, CameraAt(kSphere.w * 50.0F), view);
    EXPECT_EQ(view.At(shape), LodIndex { 2U });
    // Inside the margin of the first border, and far inside the second.
    ChooseLods(inputs_, CameraAt(kSphere.w * 1.9F), view);
    EXPECT_EQ(view.At(shape), LodIndex { 1U });
    ChooseLods(inputs_, CameraAt(kSphere.w), view);
    EXPECT_EQ(view.At(shape), LodIndex { 0U });
  }

  //! As when a sky or a vehicle moves with the camera.
  NOLINT_TEST_F(ChooseLodsTest, FixedLodIsShownFromInsideTheShape)
  {
    const auto shape = Add(FixedPolicy { .index = LodIndex { 2U } }, 4U);
    auto view = ShownLods {};
    ChooseLods(inputs_, CameraAt(0.0F), view);
    EXPECT_EQ(view.At(shape), LodIndex { 2U });
  }

  NOLINT_TEST_F(ChooseLodsTest, ViewWithoutHeightTakesTheFinestBySize)
  {
    const auto shape = Add(
      ScreenSpaceErrorPolicy {
        .enter_finer_sse = { 10.0F },
        .exit_coarser_sse = { 8.0F },
      },
      2U);
    auto view = ShownLods {};
    auto camera = CameraAt(kSphere.w * 1000.0F);
    ChooseLods(inputs_, camera, view);
    EXPECT_EQ(view.At(shape), LodIndex { 1U });
    camera.focal_length = 0.0F;
    ChooseLods(inputs_, camera, view);
    EXPECT_EQ(view.At(shape), LodIndex { 0U });
  }

  NOLINT_TEST_F(ChooseLodsTest, LastLodCanBeKept)
  {
    const auto shape = Add(
      DistancePolicy { .thresholds = { 10.0F }, .hysteresis_ratio = 0.1F }, 2U);
    auto view = ShownLods {};
    for (auto frame = 0; frame < 3; ++frame) {
      ChooseLods(inputs_, CameraAt(kSphere.w * 50.0F), view);
      EXPECT_EQ(view.At(shape), LodIndex { 1U });
      EXPECT_EQ(view.LastAt(shape), LodIndex { 0U });
      view.KeepLast(shape);
      EXPECT_EQ(view.At(shape), LodIndex { 0U });
    }
  }

  NOLINT_TEST_F(ChooseLodsTest, ShapeAtTheIndexOfAnotherStartsAnew)
  {
    const auto policy
      = DistancePolicy { .thresholds = { 10.0F }, .hysteresis_ratio = 0.1F };
    const auto shape = Add(policy, 2U);
    auto view = ShownLods {};
    ChooseLods(inputs_, CameraAt(kSphere.w * 50.0F), view);
    EXPECT_EQ(view.At(shape), LodIndex { 1U });

    inputs_.Remove(shape);
    ChooseLods(inputs_, CameraAt(kSphere.w * 10.0F), view);
    inputs_.Put(shape, kSphere, scene::MakeLodBorders(policy, 2U));
    ChooseLods(inputs_, CameraAt(kSphere.w * 10.0F), view);
    EXPECT_EQ(view.At(shape), LodIndex { 0U });
  }

} // namespace
} // namespace oxygen::vortex::sceneprep::testing
