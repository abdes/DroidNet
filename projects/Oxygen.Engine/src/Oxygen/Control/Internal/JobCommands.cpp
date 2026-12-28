//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Control/Internal/Job.h>
#include <Oxygen/Control/Internal/JobCommands.h>
#include <Oxygen/Control/Internal/JobRunner.h>

namespace oxygen::control::internal {

using commands::CommandArgs;
using commands::CommandContext;
using commands::CommandDefinition;
using commands::CommandParam;
using commands::CommandResult;
using commands::ExecutionStatus;
using commands::JobId;
using commands::ParamType;

auto RegisterJobCommands(commands::CommandRegistry& registry,
  const observer_ptr<JobRunner> jobs) -> void
{
  CHECK_NOTNULL_F(jobs);
  const auto add = [&registry](CommandDefinition definition) -> void {
    static_cast<void>(registry.Register(std::move(definition)));
  };

  add(CommandDefinition {
    .name = "cmd.jobs",
    .label = "Running Commands",
    .help = "List the commands that are still running",
    .handler = [jobs](const CommandArgs&,
                 const CommandContext& context) -> CommandResult {
      auto running = nlohmann::json::array();
      auto lines = std::vector<std::string> {};
      for (const auto job : jobs->Running()) {
        if (job->id == context.job) {
          continue;
        }
        const auto& name = job->order.invocations.front().name;
        const auto& asked_by = job->order.context;
        auto entry = nlohmann::json {
          { "job", job->id.get() },
          { "command", name },
          { "source", commands::to_string(asked_by.source) },
          { "start_frame", job->start_frame.get() },
        };
        if (!asked_by.client.empty()) {
          entry["client"] = asked_by.client;
        }
        running.push_back(std::move(entry));
        lines.push_back(fmt::format("{} {}", job->id, name));
      }
      return CommandResult::Success(
        fmt::format("{}", fmt::join(lines, "\n")), std::move(running));
    },
    .result_schema = nlohmann::json {
      { "type", "array" },
      { "items",
        {
          { "type", "object" },
          { "properties",
            {
              { "job", { { "type", "integer" } } },
              { "command", { { "type", "string" } } },
              { "source", { { "type", "string" } } },
              { "client", { { "type", "string" } } },
              { "start_frame", { { "type", "integer" } } },
            }, },
        }, },
    },
  });

  add(CommandDefinition {
    .name = "cmd.cancel",
    .label = "Cancel Command",
    .help = "Cancel a running or queued command",
    .params = {
      CommandParam {
        .name = "job",
        .type = ParamType::kInt,
        .required = true,
        .min_value = 1.0,
      },
    },
    .handler = [jobs](const CommandArgs& args,
                 const CommandContext&) -> CommandResult {
      const auto job = JobId { static_cast<uint64_t>(args.GetInt("job")) };
      if (!jobs->Cancel(job)) {
        return CommandResult::Failure(ExecutionStatus::kNotFound,
          fmt::format("no running command {}", job));
      }
      return CommandResult::Success();
    },
  });
}

} // namespace oxygen::control::internal
