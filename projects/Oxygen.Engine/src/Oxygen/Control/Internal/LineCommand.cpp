//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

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
#include <Oxygen/Console/Console.h>
#include <Oxygen/Control/Internal/Job.h>
#include <Oxygen/Control/Internal/JobRunner.h>
#include <Oxygen/Control/Internal/LineCommand.h>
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

namespace {

  //! What one command of the line has said, for the answer.
  auto Describe(const std::string& command, const CommandResult& result)
    -> nlohmann::json
  {
    auto described = nlohmann::json {
      { "command", command },
      { "status", commands::to_string(result.status) },
    };
    if (!result.output.empty()) {
      described["output"] = result.output;
    }
    if (!result.error.empty()) {
      described["error"] = result.error;
    }
    if (!result.data.is_null()) {
      described["data"] = result.data;
    }
    return described;
  }

  auto RunLine(const observer_ptr<IAsyncEngine> engine,
    const observer_ptr<JobRunner> jobs, const CommandArgs args,
    const CommandContext context) -> co::Co<CommandResult>
  {
    auto invocations = engine->GetConsole().Parse(args.GetString("line"));
    if (!invocations) {
      co_return std::move(invocations).error();
    }
    // A line of a file counts as that file, so files that run each other this
    // way come to an end too.
    const auto caller = jobs->Find(context.job);
    const auto depth = caller ? caller->order.file_depth : 0U;

    auto answer = CommandResult {};
    auto outputs = std::vector<std::string> {};
    auto described = nlohmann::json::array();
    for (auto& invocation : invocations.value()) {
      const auto name = invocation.name;
      auto order = JobOrder { .context = context, .file_depth = depth };
      order.invocations.push_back(std::move(invocation));
      auto result = co_await jobs->RunNow(std::move(order));
      described.push_back(Describe(name, result));
      if (!result.output.empty()) {
        outputs.push_back(std::move(result.output));
      }
      if (result.status != ExecutionStatus::kOk) {
        answer.status = result.status;
        answer.error = std::move(result.error);
        break;
      }
    }
    answer.output = fmt::format("{}", fmt::join(outputs, "\n"));
    answer.data = nlohmann::json { { "commands", std::move(described) } };
    co_return answer;
  }

} // namespace

auto RegisterLineCommand(commands::CommandRegistry& registry,
  const observer_ptr<IAsyncEngine> engine, const observer_ptr<JobRunner> jobs)
  -> void
{
  CHECK_NOTNULL_F(engine);
  CHECK_NOTNULL_F(jobs);
  static_cast<void>(registry.Register(CommandDefinition {
    .name = "cmd.run",
    .label = "Run Line",
    .help = "Run a line as the console would, and tell what each of its "
            "commands has said; for programs in which people type",
    .params = {
      CommandParam {
        .name = "line",
        .type = ParamType::kString,
        .required = true,
        .verbatim = true,
      },
    },
    .async_handler = [engine, jobs](CommandArgs args, CommandContext context)
      -> co::Co<CommandResult> {
      return RunLine(engine, jobs, std::move(args), std::move(context));
    },
  }));
}

} // namespace oxygen::control::internal
