//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <string>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Control/api_export.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/LiveObject.h>
#include <Oxygen/OxCo/Nursery.h>

namespace oxygen {
class IAsyncEngine;
} // namespace oxygen

namespace oxygen::control {

class EventLog;

//! Runs every command invocation, from any source, as a job.
/*!
 Invocations queue until the next frame start, then start in arrival order on
 the engine thread. Each job runs until it first waits before the next one
 starts, so effects apply in arrival order: `ngin.step 5` followed by
 `ngin.resume` requests the steps, then cancels them. A synchronous command
 completes there; an asynchronous one keeps running in the dispatcher's nursery
 and may await frames.

 The dispatcher is a `co::LiveObject` owned by whoever composes the engine
 (the host), activated in that owner's nursery so its jobs outlive module
 teardown. `CommandDispatchModule` ticks it from the engine's frame start.

 It registers the commands that need jobs or frames: those of the run state
 (`ngin.pause`, `ngin.resume`, `ngin.step`, `ngin.session.end`, `ngin.quit`),
 `exec`, `cmd.jobs` and `cmd.cancel`.
*/
class CommandDispatcher final : public co::LiveObject {
public:
  //! `events`, when given, receives a `command` event per finished job.
  OXGN_CTRL_API CommandDispatcher(
    observer_ptr<IAsyncEngine> engine, observer_ptr<EventLog> events);
  OXGN_CTRL_API ~CommandDispatcher() override;

  OXYGEN_MAKE_NON_COPYABLE(CommandDispatcher)
  OXYGEN_MAKE_NON_MOVABLE(CommandDispatcher)

  OXGN_CTRL_NDAPI auto ActivateAsync(co::TaskStarted<> started)
    -> co::Co<> override;
  OXGN_CTRL_API auto Stop() -> void override;
  OXGN_CTRL_NDAPI auto IsRunning() const -> bool override;

  //! Queue an invocation for the next frame start.
  OXGN_CTRL_API auto Post(commands::CommandInvocation invocation,
    commands::CommandContext context) -> commands::JobId;
  //! Queue a console line (commands separated by `;`, run in order, stopping
  //! at the first failure). The outcome is recorded in the console's output;
  //! a line that does not parse is recorded at once.
  OXGN_CTRL_API auto PostLine(
    std::string line, commands::CommandContext context) -> void;
  using LiveObject::Run;
  //! Queue an invocation and await its result. Cancelling the awaiter
  //! cancels the job.
  OXGN_CTRL_NDAPI auto Run(commands::CommandInvocation invocation,
    commands::CommandContext context) -> co::Co<commands::CommandResult>;
  OXGN_CTRL_API auto Cancel(commands::JobId job) -> bool;

  //! Completes at the next frame start.
  OXGN_CTRL_NDAPI auto NextFrame() -> co::Co<>;

  //! Counts a frame step, wakes frame waiters and starts the queued jobs;
  //! called at frame start. `simulating` is false on a paused frame.
  OXGN_CTRL_API auto OnFrameStart(frame::SequenceNumber frame, bool simulating)
    -> void;
  OXGN_CTRL_API auto RegisterCommands(commands::CommandRegistry& registry)
    -> void;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace oxygen::control
