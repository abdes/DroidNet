//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/ImportPipeline.h (PipelineCounters)

#include <Oxygen/Cooker/Import/Internal/ImportEventLoop.h>
#include <Oxygen/Cooker/Import/Internal/ImportPipeline.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Awaitables.h>
#include <Oxygen/OxCo/Channel.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::content::import::ImportEventLoop;
using oxygen::content::import::PipelineCounters;
namespace co = oxygen::co;

class PipelineCountersTest : public testing::Test {
protected:
  ImportEventLoop loop_;
  PipelineCounters counters_;
  co::Channel<int> channel_ { 1 };
};

//! A send the closed channel refuses leaves nothing pending.
NOLINT_TEST_F(PipelineCountersTest, RefusedSendIsWithdrawn)
{
  channel_.Close();
  auto sent = true;

  co::Run(
    loop_, [&] -> co::Co<> { sent = co_await counters_.Send(channel_, 1); });

  EXPECT_FALSE(sent);
  EXPECT_FALSE(counters_.HasPending());
  EXPECT_EQ(counters_.Progress().submitted, 0U);
}

//! A send cancelled while it waits for room leaves nothing pending.
NOLINT_TEST_F(PipelineCountersTest, CancelledSendIsWithdrawn)
{
  ASSERT_TRUE(counters_.TrySend(channel_, 1));

  co::Run(loop_, [&] -> co::Co<> {
    co_await co::AnyOf(counters_.Send(channel_, 2), co::kYield);
  });

  EXPECT_EQ(counters_.PendingCount(), 1U);
  EXPECT_EQ(counters_.Progress().submitted, 1U);
}

//! A full channel refuses a try-send without counting it.
NOLINT_TEST_F(PipelineCountersTest, RefusedTrySendIsNotCounted)
{
  ASSERT_TRUE(counters_.TrySend(channel_, 1));

  EXPECT_FALSE(counters_.TrySend(channel_, 2));
  EXPECT_EQ(counters_.PendingCount(), 1U);
}

//! Collected results move from in flight to completed or failed.
NOLINT_TEST_F(PipelineCountersTest, CollectedResultsAreCounted)
{
  auto big = co::Channel<int> { 4 };
  ASSERT_TRUE(counters_.TrySend(big, 1));
  ASSERT_TRUE(counters_.TrySend(big, 2));
  ASSERT_TRUE(counters_.TrySend(big, 3));

  counters_.OnCollected(true);
  counters_.OnCollected(false);

  const auto progress = counters_.Progress();
  EXPECT_EQ(progress.submitted, 3U);
  EXPECT_EQ(progress.completed, 1U);
  EXPECT_EQ(progress.failed, 1U);
  EXPECT_EQ(progress.in_flight, 1U);
  EXPECT_EQ(counters_.PendingCount(), 1U);
}

} // namespace
