//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::frame::Count;
using oxygen::frame::kInvalidSequenceNumber;
using oxygen::frame::SequenceNumber;

NOLINT_TEST(FrameTest, TwoFramesAreSomeFramesApart)
{
  constexpr auto kLater = SequenceNumber { 900U };

  EXPECT_EQ(kLater - SequenceNumber { 600U }, Count { 300U });
  EXPECT_EQ(kLater - kLater, Count { 0U });
}

NOLINT_TEST(FrameTest, FramesAreCountedForwardAndBack)
{
  constexpr auto kFrame = SequenceNumber { 9U };

  EXPECT_EQ(kFrame + Count { 5U }, SequenceNumber { 14U });
  EXPECT_EQ(kFrame - Count { 9U }, SequenceNumber { 0U });
}

//! Frame numbers only increase. Who gets this wrong is stopped.
NOLINT_TEST(FrameDeathTest, AnEarlierFrameIsNotLater)
{
  const auto count
    = [](const SequenceNumber later, const SequenceNumber earlier) -> void {
    static_cast<void>(later - earlier);
  };

  EXPECT_DEATH_IF_SUPPORTED(
    count(SequenceNumber { 4U }, SequenceNumber { 9U }), "");
  EXPECT_DEATH_IF_SUPPORTED(
    count(kInvalidSequenceNumber, SequenceNumber { 9U }), "");
}

NOLINT_TEST(FrameDeathTest, ThereIsNoFrameOutsideTheNumbers)
{
  EXPECT_DEATH_IF_SUPPORTED(
    static_cast<void>(SequenceNumber { 4U } - Count { 5U }), "");
  EXPECT_DEATH_IF_SUPPORTED(static_cast<void>(SequenceNumber { 1U }
                              + Count { kInvalidSequenceNumber.get() - 1U }),
    "");
  EXPECT_DEATH_IF_SUPPORTED(
    static_cast<void>(kInvalidSequenceNumber + Count { 0U }), "");
}

} // namespace
