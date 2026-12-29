//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Control/Internal/FileCommand.h>
#include <Oxygen/Control/Internal/FrameClock.h>
#include <Oxygen/Control/Internal/Job.h>
#include <Oxygen/Control/Internal/JobCommands.h>
#include <Oxygen/Control/Internal/JobRunner.h>
#include <Oxygen/Control/Internal/LineCommand.h>
#include <Oxygen/Control/Internal/RunStateCommands.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>

namespace oxygen::control {

using commands::CommandContext;
using commands::CommandInvocation;
using commands::CommandResult;

namespace {

  auto OrderOf(CommandInvocation invocation, CommandContext context)
    -> internal::JobOrder
  {
    auto order = internal::JobOrder { .context = std::move(context) };
    order.invocations.push_back(std::move(invocation));
    return order;
  }

} // namespace

struct CommandDispatcher::Impl {
  Impl(const observer_ptr<IAsyncEngine> in_engine,
    const observer_ptr<EventLog> in_events)
    : engine(in_engine)
    , events(in_events)
    , jobs(in_engine, observer_ptr { &clock }, in_events)
    , run_state(in_engine, observer_ptr { &clock })
  {
  }

  observer_ptr<IAsyncEngine> engine;
  observer_ptr<EventLog> events;
  internal::FrameClock clock;
  internal::JobRunner jobs;
  internal::RunStateCommands run_state;
};

CommandDispatcher::CommandDispatcher(
  const observer_ptr<IAsyncEngine> engine, const observer_ptr<EventLog> events)
  : impl_(std::make_unique<Impl>(engine, events))
{
}

CommandDispatcher::~CommandDispatcher() = default;

auto CommandDispatcher::ActivateAsync(co::TaskStarted<> started) -> co::Co<>
{
  return impl_->jobs.ActivateAsync(std::move(started));
}

auto CommandDispatcher::Stop() -> void { impl_->jobs.Stop(); }

auto CommandDispatcher::IsRunning() const -> bool
{
  return impl_->jobs.IsActive();
}

auto CommandDispatcher::Post(
  CommandInvocation invocation, CommandContext context) -> commands::JobId
{
  return impl_->jobs.Queue(OrderOf(std::move(invocation), std::move(context)));
}

auto CommandDispatcher::PostLine(std::string line, CommandContext context)
  -> void
{
  auto& console = impl_->engine->GetConsole();
  if (context.source == commands::CommandSource::kLocalConsole) {
    console.RecordHistory(line);
  }
  auto invocations = console.Parse(line);
  if (!invocations) {
    console.RecordExecution(std::move(line), std::move(invocations).error());
    return;
  }
  impl_->jobs.Queue({
    .invocations = std::move(invocations).value(),
    .context = std::move(context),
    .line = std::move(line),
  });
}

auto CommandDispatcher::Run(
  CommandInvocation invocation, CommandContext context) -> co::Co<CommandResult>
{
  return impl_->jobs.Run(OrderOf(std::move(invocation), std::move(context)));
}

auto CommandDispatcher::Cancel(const commands::JobId job) -> bool
{
  return impl_->jobs.Cancel(job);
}

auto CommandDispatcher::NextFrame() -> co::Co<> { return impl_->clock.Next(); }

auto CommandDispatcher::OnFrameStart(
  const frame::SequenceNumber frame, const bool simulating) -> void
{
  if (impl_->events != nullptr) {
    impl_->events->SetFrame(frame);
  }
  impl_->run_state.CountFrame(simulating);
  impl_->clock.Advance(frame);
  impl_->jobs.OnFrameStart();
}

auto CommandDispatcher::RegisterCommands(commands::CommandRegistry& registry)
  -> void
{
  impl_->run_state.Register(registry);
  const auto jobs = observer_ptr { &impl_->jobs };
  internal::RegisterFileCommand(registry, impl_->engine, jobs);
  internal::RegisterLineCommand(registry, impl_->engine, jobs);
  internal::RegisterJobCommands(registry, jobs);
}

} // namespace oxygen::control
