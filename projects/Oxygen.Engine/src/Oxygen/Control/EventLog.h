//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Control/api_export.h>
#include <Oxygen/Core/Types/Frame.h>

namespace oxygen::control {

//! The place of an event in the log. It increases by one per event, across all
//! topics. The first is 1; 0 is before all of them.
using EventNumber = NamedType<uint64_t, struct EventNumberTag,
  // clang-format off
  DefaultInitialized,
  PreIncrementable,
  Comparable,
  Printable>; // clang-format on

//! One published event.
struct ControlEvent {
  EventNumber seq;
  //! The engine frame being run when the event was published.
  frame::SequenceNumber frame;
  std::string topic;
  nlohmann::json data;
};

//! The events after a number.
struct EventBatch {
  std::vector<ControlEvent> events;
  //! What to ask for next: the `since` that goes on without a gap.
  EventNumber next_seq;
  //! How many events after `since` the buffer no longer holds.
  std::size_t dropped { 0U };
};

//! The numbered events a running engine publishes for remote clients.
/*!
 Publishers (the command dispatcher, application modules, log capture) add
 events from any thread; the buffer keeps the most recent `capacity` of them
 whether or not anybody listens, so a client can catch up after a gap.

 Topics are free-form names (`lifecycle`, `command`, `log`, `diagnostic`,
 `gpu_work`). A publisher whose events cost something to produce asks
 `HasInterest` first; the control server registers interest for the topics
 its clients subscribe to.
*/
class EventLog final {
public:
  static constexpr std::size_t kDefaultCapacity = 4096U;

  OXGN_CTRL_API explicit EventLog(std::size_t capacity = kDefaultCapacity);
  OXGN_CTRL_API ~EventLog();

  OXYGEN_MAKE_NON_COPYABLE(EventLog)
  OXYGEN_MAKE_NON_MOVABLE(EventLog)

  //! Thread-safe; must not log (it runs inside log capture).
  OXGN_CTRL_API auto Publish(
    std::string_view topic, nlohmann::json data) noexcept -> void;
  //! The events after `since`, the last one already seen; 0 for all. With
  //! `topics`, only theirs; with `limit`, at most as many.
  OXGN_CTRL_NDAPI auto Since(EventNumber since,
    std::span<const std::string> topics = {}, std::size_t limit = 0U) const
    -> EventBatch;
  OXGN_CTRL_NDAPI auto LatestSeq() const -> EventNumber;

  //! Stamps later events with the frame being run.
  OXGN_CTRL_API auto SetFrame(frame::SequenceNumber frame) noexcept -> void;

  //! Called after each publish, from the publishing thread.
  OXGN_CTRL_API auto SetPublishedHandler(std::function<void()> handler) -> void;

  OXGN_CTRL_API auto AddInterest(std::string_view topic) -> void;
  OXGN_CTRL_API auto RemoveInterest(std::string_view topic) -> void;
  OXGN_CTRL_NDAPI auto HasInterest(std::string_view topic) const -> bool;

  //! Publishes log lines at INFO and above on topic `log` until stopped: script
  //! output (`[lua.<level>] text`) on channel `script`, other lines on the name
  //! of their source file.
  OXGN_CTRL_API auto StartLogCapture() -> void;
  OXGN_CTRL_API auto StopLogCapture() noexcept -> void;

private:
  std::size_t capacity_;
  mutable std::mutex mutex_;
  std::deque<ControlEvent> events_;
  EventNumber latest_;
  std::atomic<frame::SequenceNumber> frame_;
  std::function<void()> published_;
  std::map<std::string, int, std::less<>> interest_;
  bool capturing_ { false };
};

} // namespace oxygen::control
