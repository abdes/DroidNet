//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Finally.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>

namespace {

using nlohmann::json;
using oxygen::control::EventLog;
using oxygen::control::EventNumber;
using oxygen::frame::SequenceNumber;
using oxygen::testing::ScopedLogCapture;

//! Events are numbered across topics and stamped with the current frame.
NOLINT_TEST(EventLog, NumbersAndStampsEvents)
{
  EventLog log;
  log.SetFrame(SequenceNumber { 7U });

  log.Publish("lifecycle", json { { "state", "paused" } });
  log.Publish("command", json { { "job", 1 } });

  const auto batch = log.Since(EventNumber {});
  ASSERT_EQ(batch.events.size(), 2U);
  EXPECT_EQ(batch.events[0].seq, EventNumber { 1U });
  EXPECT_EQ(batch.events[1].seq, EventNumber { 2U });
  EXPECT_EQ(batch.events[1].frame, SequenceNumber { 7U });
  EXPECT_EQ(log.LatestSeq(), EventNumber { 2U });
}

//! Catch-up filters by topic and limit, and reports what the buffer dropped.
NOLINT_TEST(EventLog, CatchUpFiltersLimitsAndReportsDrops)
{
  EventLog log(3U);
  for (int i = 0; i < 5; ++i) {
    log.Publish(i % 2 == 0 ? "a" : "b", json { { "i", i } });
  }

  const auto all = log.Since(EventNumber {});
  const auto only_a
    = log.Since(EventNumber {}, std::vector<std::string> { "a" });
  const auto limited = log.Since(EventNumber { 2U }, {}, 1U);

  EXPECT_EQ(all.dropped, 2U);
  ASSERT_EQ(all.events.size(), 3U);
  EXPECT_EQ(all.events.front().seq, EventNumber { 3U });
  EXPECT_EQ(only_a.events.size(), 2U);
  ASSERT_EQ(limited.events.size(), 1U);
  EXPECT_EQ(limited.events.front().seq, EventNumber { 3U });
}

//! Whoever asks on with `next_seq` gets every event once, also with a limit
//! and also what is published later.
NOLINT_TEST(EventLog, NextSeqGoesOnWithoutAGap)
{
  EventLog log;
  log.Publish("a", 1);
  log.Publish("b", 2);
  log.Publish("a", 3);

  auto seen = std::vector<int> {};
  auto since = EventNumber {};
  const auto read = [&] -> void {
    const auto batch = log.Since(since, {}, 2U);
    for (const auto& event : batch.events) {
      seen.push_back(event.data.get<int>());
    }
    since = batch.next_seq;
  };
  read();
  read();
  read();
  log.Publish("b", 4);
  read();

  EXPECT_EQ(seen, (std::vector { 1, 2, 3, 4 }));
}

//! Interest is counted per topic.
NOLINT_TEST(EventLog, CountsInterest)
{
  EventLog log;

  log.AddInterest("gpu_work");
  log.AddInterest("gpu_work");
  log.RemoveInterest("gpu_work");
  const bool after_one = log.HasInterest("gpu_work");
  log.RemoveInterest("gpu_work");

  EXPECT_TRUE(after_one);
  EXPECT_FALSE(log.HasInterest("gpu_work"));
}

//! The published handler runs after every event.
NOLINT_TEST(EventLog, CallsThePublishedHandler)
{
  EventLog log;
  int calls = 0;
  log.SetPublishedHandler([&calls] -> void { ++calls; });

  log.Publish("a", json::object());
  log.Publish("b", json::object());

  EXPECT_EQ(calls, 2);
}

//! While captured, the log is on topic `log`: script output on channel
//! `script`, other lines on the name of their file. Lines below INFO are not.
NOLINT_TEST(EventLog, CapturesTheLog)
{
  const auto verbosity
    = std::exchange(loguru::g_global_verbosity, loguru::Verbosity_1);
  const auto restore = oxygen::Finally(
    [verbosity] -> void { loguru::g_global_verbosity = verbosity; });
  const ScopedLogCapture expected("CapturesTheLog");
  EventLog log;

  log.StartLogCapture();
  LOG_F(WARNING, "[lua.warn] hello world");
  LOG_F(ERROR, "the crane stops");
  LOG_F(1, "a detail");
  log.StopLogCapture();
  LOG_F(WARNING, "nobody listens");

  const auto events
    = log.Since(EventNumber {}, std::vector<std::string> { "log" }).events;
  ASSERT_EQ(events.size(), 2U);
  EXPECT_EQ(events[0].data["severity"], "warning");
  EXPECT_EQ(events[0].data["channel"], "script");
  EXPECT_EQ(events[0].data["text"], "hello world");
  EXPECT_EQ(events[1].data["severity"], "error");
  EXPECT_EQ(events[1].data["channel"], "EventLog_test");
  EXPECT_EQ(events[1].data["text"], "the crane stops");
}

} // namespace
