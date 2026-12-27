//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <limits>
#include <vector>

#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scene {
namespace {

  using ::testing::ElementsAre;
  using ::testing::FloatEq;

  constexpr auto kNever = std::numeric_limits<float>::infinity();

  //! All distances of `LodBorders`, there are seven of them.
  auto AreBorders(const float first, const float second, const float third)
  {
    return ElementsAre(FloatEq(first), FloatEq(second), FloatEq(third), kNever,
      kNever, kNever, kNever);
  }

  NOLINT_TEST(LodBordersTest, DistancesHaveAMarginOnBothSides)
  {
    const auto borders = MakeLodBorders(
      DistancePolicy {
        .thresholds = { 2.0F, 10.0F, 40.0F },
        .hysteresis_ratio = 0.25F,
      },
      4U);
    EXPECT_THAT(borders.coarser_beyond, AreBorders(2.5F, 12.5F, 50.0F));
    EXPECT_THAT(borders.finer_within, AreBorders(1.5F, 7.5F, 30.0F));
    EXPECT_FALSE(borders.by_size);
  }

  NOLINT_TEST(LodBordersTest, SizesBecomeDistancesForAFocalLengthOfOnePixel)
  {
    const auto borders = MakeLodBorders(
      ScreenSpaceErrorPolicy {
        .enter_finer_sse = { 50.0F, 20.0F, 0.0F },
        .exit_coarser_sse = { 40.0F, 10.0F, 0.0F },
      },
      4U);
    // A shape is never so small that the last border counts.
    EXPECT_THAT(
      borders.coarser_beyond, AreBorders(1.0F / 40.0F, 1.0F / 10.0F, kNever));
    EXPECT_THAT(
      borders.finer_within, AreBorders(1.0F / 50.0F, 1.0F / 20.0F, kNever));
    EXPECT_TRUE(borders.by_size);
  }

  NOLINT_TEST(LodBordersTest, FixedLodIsBeyondAllBordersBeforeIt)
  {
    const auto borders
      = MakeLodBorders(FixedPolicy { .index = data::LodIndex { 2U } }, 4U);
    EXPECT_THAT(borders.coarser_beyond, AreBorders(0.0F, 0.0F, kNever));
    EXPECT_EQ(borders.finer_within, borders.coarser_beyond);

    const auto too_coarse
      = MakeLodBorders(FixedPolicy { .index = data::LodIndex { 9U } }, 2U);
    EXPECT_THAT(too_coarse.coarser_beyond, AreBorders(0.0F, kNever, kNever));
  }

  NOLINT_TEST(LodBordersTest, OnlyBordersBetweenTwoLodsCount)
  {
    const auto policy = DistancePolicy {
      .thresholds = { 1.0F, 2.0F, 3.0F },
      .hysteresis_ratio = 0.0F,
    };
    EXPECT_EQ(MakeLodBorders(policy, 0U), LodBorders {});
    EXPECT_EQ(MakeLodBorders(policy, 1U), LodBorders {});
    EXPECT_THAT(MakeLodBorders(policy, 3U).coarser_beyond,
      AreBorders(1.0F, 2.0F, kNever));

    // More LODs than the policy knows: those are never shown.
    EXPECT_THAT(
      MakeLodBorders(policy, 8U).coarser_beyond, AreBorders(1.0F, 2.0F, 3.0F));
  }

  //! A script can set a policy that no cooker has checked.
  NOLINT_TEST(LodBordersTest, BordersNeverDecreaseOrOverlap)
  {
    const auto policies = std::vector<LodPolicy> {
      DistancePolicy {
        .thresholds = { 10.0F, -2.0F, 30.0F },
        .hysteresis_ratio = 7.0F,
      },
      DistancePolicy {
        .thresholds = { -1.0F, 4.0F, 3.0F },
        .hysteresis_ratio = -1.0F,
      },
      ScreenSpaceErrorPolicy {
        .enter_finer_sse = { 10.0F, 50.0F, -3.0F },
        .exit_coarser_sse = { 90.0F, 5.0F },
      },
      ScreenSpaceErrorPolicy {
        .enter_finer_sse = { 10.0F, 5.0F, 1.0F },
        .exit_coarser_sse = {},
      },
    };
    for (const auto& policy : policies) {
      const auto borders = MakeLodBorders(policy, 4U);
      auto last_out = 0.0F;
      auto last_in = 0.0F;
      for (auto k = std::size_t { 0U }; k < borders.finer_within.size(); ++k) {
        const auto out = borders.coarser_beyond.at(k);
        const auto in = borders.finer_within.at(k);
        EXPECT_LE(in, out);
        EXPECT_GE(out, last_out);
        EXPECT_GE(in, last_in);
        last_out = out;
        last_in = in;
      }
    }
  }

} // namespace
} // namespace oxygen::scene
