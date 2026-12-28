//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Control/Internal/Job.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>

namespace oxygen {
class IAsyncEngine;
} // namespace oxygen

namespace oxygen::control {
class EventLog;
} // namespace oxygen::control

namespace oxygen::control::internal {

class FrameClock;

//! Runs orders as jobs, and tells how each has ended.
class JobRunner final {
public:
  //! `events` may be null.
  JobRunner(observer_ptr<IAsyncEngine> engine,
    observer_ptr<const FrameClock> clock, observer_ptr<EventLog> events);
  ~JobRunner() = default;

  OXYGEN_MAKE_NON_COPYABLE(JobRunner)
  OXYGEN_MAKE_NON_MOVABLE(JobRunner)

  //! Opens the nursery of the jobs; without it, they stay in the queue.
  [[nodiscard]] auto ActivateAsync(co::TaskStarted<> started) -> co::Co<>;
  auto Stop() -> void;
  [[nodiscard]] auto IsActive() const noexcept -> bool
  {
    return nursery_ != nullptr;
  }

  //! Lets a job begin at the next frame start.
  auto Queue(JobOrder order) -> commands::JobId;
  //! Queues a job and waits for its result. Who stops waiting cancels it.
  [[nodiscard]] auto Run(JobOrder order) -> co::Co<commands::CommandResult>;
  //! Like `Run`, but the job begins at once: a job uses it for its own parts.
  [[nodiscard]] auto RunNow(JobOrder order) -> co::Co<commands::CommandResult>;
  //! Cancels a queued or running job; false when there is none.
  auto Cancel(commands::JobId id) -> bool;

  //! A running job; null when there is none.
  [[nodiscard]] auto Find(commands::JobId id) const -> observer_ptr<const Job>;
  //! The running jobs, oldest first.
  [[nodiscard]] auto Running() const -> std::vector<observer_ptr<const Job>>;

  //! Begins the queued jobs in their order, each until it first waits, and
  //! reports those that run for too long.
  auto OnFrameStart() -> void;

private:
  using JobPtr = std::shared_ptr<Job>;

  auto Make(JobOrder order) -> JobPtr;
  auto Begin(JobPtr job) -> void;
  auto RunCommands(JobPtr job) -> co::Co<>;
  auto Await(JobPtr job) -> co::Co<commands::CommandResult>;
  auto End(Job& job, commands::CommandResult result) -> void;
  auto ReportSlowJobs() -> void;

  observer_ptr<IAsyncEngine> engine_;
  observer_ptr<const FrameClock> clock_;
  observer_ptr<EventLog> events_;
  co::Nursery* nursery_ { nullptr };
  uint64_t next_id_ { 1U };
  std::vector<JobPtr> queue_;
  //! By id, and so by age.
  std::map<commands::JobId, JobPtr> running_;
};

} // namespace oxygen::control::internal
