//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Control/Internal/FrameClock.h>
#include <Oxygen/Control/Internal/Job.h>
#include <Oxygen/Control/Internal/JobRunner.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Executor.h>
#include <Oxygen/OxCo/Nursery.h>

namespace oxygen::control::internal {

using commands::CommandResult;
using commands::ExecutionStatus;
using commands::JobId;

namespace {

  //! A job running this many frames is reported once, so a stuck command is
  //! visible in the log.
  constexpr auto kSlowJobFrames = frame::Count { 600U };

  auto Cancelled() -> CommandResult
  {
    return CommandResult::Failure(ExecutionStatus::kCancelled, "cancelled");
  }

  //! The command a job is known by: its first.
  auto NameOf(const Job& job) -> const std::string&
  {
    return job.order.invocations.front().name;
  }

  //! The data of the `command` event of a job that has ended. The README of the
  //! module describes it.
  auto EventOf(const Job& job, const CommandResult& result) -> nlohmann::json
  {
    auto invoked = nlohmann::json::array();
    for (const auto& invocation : job.order.invocations) {
      invoked.push_back({
        { "command", invocation.name },
        { "args", invocation.args.ToJson() },
      });
    }
    const auto& context = job.order.context;
    auto event = nlohmann::json {
      { "job", job.id.get() },
      { "commands", std::move(invoked) },
      { "source", commands::to_string(context.source) },
      { "status", commands::to_string(result.status) },
      { "start_frame", job.start_frame.get() },
    };
    if (!context.client.empty()) {
      event["client"] = context.client;
    }
    if (!result.error.empty()) {
      event["error"] = result.error;
    }
    if (!job.order.line.empty()) {
      event["line"] = job.order.line;
    }
    return event;
  }

} // namespace

JobRunner::JobRunner(const observer_ptr<IAsyncEngine> engine,
  const observer_ptr<const FrameClock> clock,
  const observer_ptr<EventLog> events)
  : engine_(engine)
  , clock_(clock)
  , events_(events)
{
  CHECK_NOTNULL_F(engine_);
  CHECK_NOTNULL_F(clock_);
}

auto JobRunner::ActivateAsync(co::TaskStarted<> started) -> co::Co<>
{
  return OpenNursery(nursery_, std::move(started));
}

auto JobRunner::Stop() -> void
{
  if (nursery_ != nullptr) {
    nursery_->Cancel();
  }
}

auto JobRunner::Queue(JobOrder order) -> JobId
{
  return queue_.emplace_back(Make(std::move(order)))->id;
}

auto JobRunner::Run(JobOrder order) -> co::Co<CommandResult>
{
  auto job = Make(std::move(order));
  queue_.push_back(job);
  co_return co_await Await(std::move(job));
}

auto JobRunner::RunNow(JobOrder order) -> co::Co<CommandResult>
{
  auto job = Make(std::move(order));
  Begin(job);
  co_return co_await Await(std::move(job));
}

auto JobRunner::Make(JobOrder order) -> JobPtr
{
  auto job = std::make_shared<Job>();
  job->id = JobId { next_id_++ };
  job->order = std::move(order);
  job->order.context.job = job->id;
  return job;
}

auto JobRunner::Begin(JobPtr job) -> void
{
  job->start_frame = clock_->Frame();
  DLOG_F(1, "command job {} ({}) from {} starts at frame {}", job->id,
    NameOf(*job), job->order.context.source, job->start_frame);
  running_.emplace(job->id, job);
  nursery_->Start(&JobRunner::RunCommands, this, std::move(job));
}

auto JobRunner::Await(JobPtr job) -> co::Co<CommandResult>
{
  const auto abandon = ScopeGuard([this, job] noexcept -> void {
    if (!job->result) {
      static_cast<void>(Cancel(job->id));
    }
  });
  co_await job->done;
  co_return job->result.value_or(Cancelled());
}

auto JobRunner::Cancel(const JobId id) -> bool
{
  if (const auto it = running_.find(id); it != running_.end()) {
    it->second->cancel.Trigger();
    return true;
  }
  for (auto it = queue_.begin(); it != queue_.end(); ++it) {
    if ((*it)->id == id) {
      (*it)->result = Cancelled();
      (*it)->done.Trigger();
      queue_.erase(it);
      return true;
    }
  }
  return false;
}

auto JobRunner::Find(const JobId id) const -> observer_ptr<const Job>
{
  const auto it = running_.find(id);
  return it == running_.end() ? nullptr : observer_ptr { it->second.get() };
}

auto JobRunner::Running() const -> std::vector<observer_ptr<const Job>>
{
  auto jobs = std::vector<observer_ptr<const Job>> {};
  jobs.reserve(running_.size());
  for (const auto& [_, job] : running_) {
    jobs.emplace_back(job.get());
  }
  return jobs;
}

auto JobRunner::OnFrameStart() -> void
{
  ReportSlowJobs();
  if (nursery_ == nullptr) {
    return;
  }
  auto* executor = nursery_->GetExecutor();
  for (auto& job : std::exchange(queue_, {})) {
    // Every co_await is an executor hop, so jobs started together would
    // interleave by await depth: a later synchronous command could act before
    // an earlier asynchronous one reached its handler. Draining the captured
    // queue runs this job until it first waits before the next one starts.
    executor->Capture([&]() -> void {
      Begin(std::move(job));
      executor->Drain();
    });
  }
}

auto JobRunner::ReportSlowJobs() -> void
{
  for (const auto& [_, job] : running_) {
    const auto frames = clock_->Frame() - job->start_frame;
    if (job->is_reported_slow || frames < kSlowJobFrames) {
      continue;
    }
    job->is_reported_slow = true;
    LOG_F(WARNING, "command job {} ({}) from {} still running after {} frames",
      job->id, NameOf(*job), job->order.context.source, frames);
  }
}

auto JobRunner::RunCommands(JobPtr job) -> co::Co<>
{
  auto result = Cancelled();
  auto& registry = engine_->GetCommands();
  co_await co::AnyOf(
    [&]() -> co::Co<> {
      for (const auto& invocation : job->order.invocations) {
        result = co_await registry.Run(invocation, job->order.context);
        if (result.status != ExecutionStatus::kOk) {
          break;
        }
        if (!job->order.line.empty()) {
          engine_->GetConsole().RecordUsage(invocation);
        }
      }
    },
    job->cancel);
  End(*job, std::move(result));
}

auto JobRunner::End(Job& job, CommandResult result) -> void
{
  running_.erase(job.id);
  DLOG_F(1, "command job {} ({}) {} after {} frame(s){}", job.id, NameOf(job),
    result.status, clock_->Frame() - job.start_frame,
    result.error.empty() ? "" : ": " + result.error);
  if (!job.order.line.empty()) {
    engine_->GetConsole().RecordExecution(job.order.line, result);
  }
  if (events_ != nullptr) {
    events_->Publish("command", EventOf(job, result));
  }
  job.result = std::move(result);
  job.done.Trigger();
}

} // namespace oxygen::control::internal
