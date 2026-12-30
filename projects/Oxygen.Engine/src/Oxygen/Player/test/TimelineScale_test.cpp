//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>

#include <Oxygen/Player/TimelineScale.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::player::TimelineScale;

constexpr auto kHour = 3600.0;
//! Five minutes that come, and half a minute that has just passed.
constexpr auto kWide = TimelineScale::Wide { .length = 330.0, .passed = 30.0 };

NOLINT_TEST(TimelineScaleTest, ShortGameHasOneScale)
{
  const auto scale = TimelineScale { 200.0, 150.0, kWide };
  EXPECT_DOUBLE_EQ(scale.PartOf(0.0), 0.0);
  EXPECT_DOUBLE_EQ(scale.PartOf(50.0), 0.25);
  EXPECT_DOUBLE_EQ(scale.PartOf(200.0), 1.0);
  EXPECT_DOUBLE_EQ(scale.WideFrom(), 0.0);
  EXPECT_DOUBLE_EQ(scale.WideTo(), 1.0);
}

//! In the middle of an hour, the next five minutes have most of the line, and
//! the last half minute can still be reached.
NOLINT_TEST(TimelineScaleTest, LongGameIsWideAroundThePresent)
{
  const auto present = kHour / 2.0;
  const auto scale = TimelineScale { kHour, present, kWide };
  EXPECT_GT(scale.PartOf(present + 300.0) - scale.PartOf(present), 0.6);
  EXPECT_GT(scale.PartOf(present) - scale.PartOf(present - 30.0), 0.06);
  EXPECT_DOUBLE_EQ(scale.PartOf(0.0), 0.0);
  EXPECT_DOUBLE_EQ(scale.PartOf(kHour), 1.0);
}

//! At both ends of the game there is nothing to squeeze on that side.
NOLINT_TEST(TimelineScaleTest, EndsOfTheGameHaveNoSqueezedPart)
{
  EXPECT_DOUBLE_EQ((TimelineScale { kHour, 0.0, kWide }).WideFrom(), 0.0);
  EXPECT_DOUBLE_EQ((TimelineScale { kHour, kHour, kWide }).WideTo(), 1.0);
}

//! A click goes to the moment that is shown there, and never back in time when
//! it is further to the right.
NOLINT_TEST(TimelineScaleTest, ClickGoesToTheMomentThatIsShownThere)
{
  for (const auto present : { 0.0, 100.0, 1800.0, 3550.0, kHour }) {
    const auto scale = TimelineScale { kHour, present, kWide };
    auto last = -1.0;
    for (auto moment = 0.0; moment <= kHour; moment += 7.0) {
      const auto part = scale.PartOf(moment);
      EXPECT_GT(part, last) << moment << " at " << present;
      EXPECT_NEAR(scale.MomentAt(part), moment, 1.0e-6);
      last = part;
    }
  }
}

//! While the game goes on, nothing on the line jumps.
NOLINT_TEST(TimelineScaleTest, NothingJumpsWhileTheGameGoesOn)
{
  constexpr auto kTick = 1.0 / 60.0;
  for (const auto mark : { 40.0, 400.0, 3000.0 }) {
    auto before = TimelineScale { kHour, 0.0, kWide }.PartOf(mark);
    for (auto present = kTick; present <= kHour; present += kTick) {
      const auto now = TimelineScale { kHour, present, kWide }.PartOf(mark);
      ASSERT_LT(std::abs(now - before), 0.001) << mark << " at " << present;
      before = now;
    }
  }
}

} // namespace
