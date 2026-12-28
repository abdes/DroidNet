//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <utility>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Control/Internal/FrameClock.h>
#include <Oxygen/Control/Internal/RunStateCommands.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/OxCo/Co.h>

namespace oxygen::control::internal {

using commands::CommandArgs;
using commands::CommandContext;
using commands::CommandDefinition;
using commands::CommandParam;
using commands::CommandResult;
using commands::ExecutionStatus;
using commands::ParamType;
using commands::ParamValue;

RunStateCommands::RunStateCommands(
  const observer_ptr<IAsyncEngine> engine, const observer_ptr<FrameClock> clock)
  : engine_(engine)
  , clock_(clock)
{
  CHECK_NOTNULL_F(engine_);
  CHECK_NOTNULL_F(clock_);
}

auto RunStateCommands::CountFrame(const bool simulating) -> void
{
  if (simulating && engine_->IsPaused()) {
    ++stepped_frames_;
  }
}

auto RunStateCommands::Step(const int64_t frames) -> co::Co<CommandResult>
{
  const auto first = stepped_frames_;
  const auto asked = frame::Count { static_cast<uint64_t>(frames) };
  engine_->Step(asked);
  // The engine owns the step count: it reaches zero once every step has
  // begun, or when Resume or a session change cancels them, so the wait
  // always ends.
  co_await clock_->Next();
  while (engine_->GetPendingSteps() > frame::Count { 0U }) {
    co_await clock_->Next();
  }
  // The last step frame has begun; it has run at the next frame start.
  co_await clock_->Next();
  const auto ran = (std::min)(stepped_frames_ - first, asked);
  auto data = nlohmann::json { { "frames", frames }, { "ran", ran.get() } };
  if (ran < asked) {
    auto result = CommandResult::Failure(ExecutionStatus::kCancelled,
      fmt::format("{} of {} step frame(s) ran before the steps were "
                  "cancelled",
        ran, frames));
    result.data = std::move(data);
    co_return result;
  }
  co_return CommandResult::Success(
    fmt::format("stepped {} frame(s)", frames), std::move(data));
}

auto RunStateCommands::EndSession() -> co::Co<CommandResult>
{
  engine_->EndSession();
  while (engine_->GetSessionState() != IAsyncEngine::SessionState::kNone) {
    co_await clock_->Next();
  }
  co_return CommandResult::Success("session ended");
}

auto RunStateCommands::Register(commands::CommandRegistry& registry) -> void
{
  const auto add = [&registry](CommandDefinition definition) -> void {
    static_cast<void>(registry.Register(std::move(definition)));
  };

  add(CommandDefinition {
    .name = "ngin.pause",
    .label = "Pause",
    .help = "Pause simulation from the next frame; rendering continues",
    .handler
    = [this](const CommandArgs&, const CommandContext&) -> CommandResult {
      engine_->Pause();
      return CommandResult::Success();
    },
  });

  add(CommandDefinition {
    .name = "ngin.resume",
    .label = "Resume",
    .help = "Resume simulation and cancel pending frame steps",
    .handler
    = [this](const CommandArgs&, const CommandContext&) -> CommandResult {
      engine_->Resume();
      return CommandResult::Success();
    },
  });

  add(CommandDefinition {
    .name = "ngin.step",
    .label = "Step",
    .help = "Pause, simulate the given number of frames, and reply once they "
            "have run",
    .params = {
      CommandParam {
        .name = "frames",
        .type = ParamType::kInt,
        .help = "Frames to simulate",
        .default_value = ParamValue { int64_t { 1 } },
        .min_value = 1.0,
        .max_value = 100000.0,
      },
    },
    .async_handler = [this](const CommandArgs& args, const CommandContext&)
      -> co::Co<CommandResult> { return Step(args.GetInt("frames")); },
    .result_schema = nlohmann::json {
      { "type", "object" },
      { "properties",
        {
          { "frames", { { "type", "integer" } } },
          { "ran", { { "type", "integer" } } },
        }, },
    },
  });

  add(CommandDefinition {
    .name = "ngin.session.end",
    .label = "Stop",
    .help = "End the play session and reply once it has ended",
    .async_handler = [this](const CommandArgs&, const CommandContext&)
      -> co::Co<CommandResult> { return EndSession(); },
  });

  add(CommandDefinition {
    .name = "ngin.quit",
    .label = "Quit",
    .help = "Stop the engine; the application exits",
    .handler
    = [this](const CommandArgs&, const CommandContext&) -> CommandResult {
      engine_->Stop();
      return CommandResult::Success("stopping");
    },
  });
}

} // namespace oxygen::control::internal
