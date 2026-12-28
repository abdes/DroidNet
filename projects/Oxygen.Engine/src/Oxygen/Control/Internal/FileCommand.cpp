//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/StringUtils.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Control/Internal/FileCommand.h>
#include <Oxygen/Control/Internal/Job.h>
#include <Oxygen/Control/Internal/JobRunner.h>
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

  //! Files can run files, but not without end.
  constexpr uint32_t kMaxFileDepth = 8U;

  //! The lines of a file; nothing when it cannot be read.
  auto ReadLines(const std::filesystem::path& path)
    -> std::optional<std::vector<std::string>>
  {
    auto file = std::ifstream(path);
    if (!file.is_open()) {
      return std::nullopt;
    }
    auto lines = std::vector<std::string> {};
    for (std::string line; std::getline(file, line);) {
      lines.emplace_back(string_utils::Trim(line));
    }
    return lines;
  }

  auto IsComment(const std::string_view line) -> bool
  {
    return line.starts_with('#') || line.starts_with("//");
  }

  //! Runs each line of a file as a job of its own, and stops at the first that
  //! fails.
  auto RunFile(const observer_ptr<IAsyncEngine> engine,
    const observer_ptr<JobRunner> jobs, const CommandArgs args,
    const CommandContext context) -> co::Co<CommandResult>
  {
    const auto path = engine->GetPathFinder().Workspace().PathOf(
      WorkspaceFolder::kScripts, args.GetString("path"));
    if (!path) {
      co_return CommandResult::Failure(
        ExecutionStatus::kInvalidArguments, path.error());
    }
    const auto caller = jobs->Find(context.job);
    const auto depth = caller ? caller->order.file_depth + 1U : 1U;
    if (depth > kMaxFileDepth) {
      co_return CommandResult::Failure(ExecutionStatus::kDenied,
        fmt::format("more than {} files run each other", kMaxFileDepth));
    }
    // Read whole: somebody may save the file while its commands wait for
    // frames.
    const auto lines = ReadLines(*path);
    if (!lines) {
      co_return CommandResult::Failure(ExecutionStatus::kNotFound,
        fmt::format("cannot read '{}'", path->string()));
    }

    auto number = 0U;
    auto ran = 0U;
    for (const auto& line : *lines) {
      ++number;
      if (line.empty() || IsComment(line)) {
        continue;
      }
      auto result = CommandResult {};
      if (auto invocations = engine->GetConsole().Parse(line); !invocations) {
        result = std::move(invocations).error();
      } else {
        result = co_await jobs->RunNow({
          .invocations = std::move(invocations).value(),
          .context = {
            .source = commands::CommandSource::kConfigFile,
            .shipping_build = context.shipping_build,
            .client = context.client,
          },
          .line = line,
          .file_depth = depth,
        });
      }
      if (result.status != ExecutionStatus::kOk) {
        result.error
          = fmt::format("{}:{}: {}", path->string(), number, result.error);
        co_return result;
      }
      ++ran;
    }
    co_return CommandResult::Success(
      fmt::format("ran {} line(s) of '{}'", ran, path->string()),
      nlohmann::json { { "path", path->string() }, { "lines", ran } });
  }

} // namespace

auto RegisterFileCommand(commands::CommandRegistry& registry,
  const observer_ptr<IAsyncEngine> engine, const observer_ptr<JobRunner> jobs)
  -> void
{
  CHECK_NOTNULL_F(engine);
  CHECK_NOTNULL_F(jobs);
  const auto add = [&registry](CommandDefinition definition) -> void {
    static_cast<void>(registry.Register(std::move(definition)));
  };

  add(CommandDefinition {
    .name = "exec",
    .label = "Run File",
    .help = "Run a file of console lines, one after the other, and reply once "
            "they have run; a plain name is a file in the scripts of the work "
            "area",
    .params = {
      CommandParam {
        .name = "path",
        .type = ParamType::kPath,
        .required = true,
        .rest_of_line = true,
      },
    },
    .async_handler = [engine, jobs](CommandArgs args, CommandContext context)
      -> co::Co<CommandResult> {
      return RunFile(engine, jobs, std::move(args), std::move(context));
    },
  });
}

} // namespace oxygen::control::internal
