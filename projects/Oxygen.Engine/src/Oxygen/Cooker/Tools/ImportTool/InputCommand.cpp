//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "SourceMountOptions.h"

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Clap/Command.h>
#include <Oxygen/Clap/Fluent/CommandBuilder.h>
#include <Oxygen/Clap/Fluent/DSL.h>
#include <Oxygen/Clap/Option.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/InputImportRequestBuilder.h>
#include <Oxygen/Cooker/Import/InputImportSettings.h>
#include <Oxygen/Cooker/Import/Internal/Utils/DescriptorDocument.h>
#include <Oxygen/Cooker/Tools/ImportTool/CookedContextRootOption.h>
#include <Oxygen/Cooker/Tools/ImportTool/ImportRunner.h>
#include <Oxygen/Cooker/Tools/ImportTool/InputCommand.h>
#include <Oxygen/Cooker/Tools/ImportTool/MessageWriter.h>

namespace oxygen::content::import::tool {

namespace {

  using oxygen::clap::CommandBuilder;
  using oxygen::clap::Option;

} // namespace

auto InputCommand::Name() const -> std::string_view { return "input"; }

auto InputCommand::BuildCommand() -> std::shared_ptr<clap::Command>
{
  auto source_path = Option::Positional("source")
                       .About("Path to the input source JSON file")
                       .Required()
                       .WithValue<std::string>()
                       .StoreTo(&options_.source_path)
                       .Build();

  auto virtual_path
    = Option::WithKey("virtual-path")
        .About("The source's identity (/Content/Input/Player.input); its "
               "actions and mapping contexts are named under it")
        .Long("virtual-path")
        .Required()
        .WithValue<std::string>()
        .StoreTo(&options_.virtual_path)
        .Build();

  auto cooked_root = Option::WithKey("output")
                       .About("Destination cooked root directory")
                       .Short("i")
                       .Long("output")
                       .WithValue<std::string>()
                       .StoreTo(&options_.cooked_root)
                       .Build();

  auto job_name = Option::WithKey("name")
                    .About("Optional job name")
                    .Long("name")
                    .WithValue<std::string>()
                    .StoreTo(&options_.job_name)
                    .Build();

  auto report
    = Option::WithKey("report")
        .About("Write a JSON report (absolute or relative to working dir)")
        .Long("report")
        .WithValue<std::string>()
        .StoreTo(&options_.report_path)
        .Build();

  return CommandBuilder("input")
    .WithOptions(BuildSourceMountOptions(mount_options_))
    .About("Import input authoring JSON")
    .WithPositionalArguments(source_path)
    .WithOption(std::move(virtual_path))
    .WithOption(std::move(cooked_root))
    .WithOption(BuildCookedContextRootOption(options_.cooked_context_roots))
    .WithOption(std::move(job_name))
    .WithOption(std::move(report));
}

auto InputCommand::Execute() -> std::expected<void, std::error_code>
{
  DCHECK_F(global_options_ != nullptr && global_options_->writer,
    "Global message writer must be set by main");
  auto writer = global_options_->writer;

  auto effective_cooked_root = options_.cooked_root;
  if (effective_cooked_root.empty() && global_options_ != nullptr) {
    effective_cooked_root = global_options_->cooked_root;
  }

  auto settings = InputImportSettings {
    .source_path = options_.source_path,
    .virtual_path = options_.virtual_path,
    .cooked_root = effective_cooked_root,
    .cooked_context_roots = options_.cooked_context_roots,
  };

  auto diagnostics = std::vector<ImportDiagnostic> {};
  const auto refuse = [&] -> std::unexpected<std::error_code> {
    return RefuseImportJob(
      {
        .report_path = options_.report_path,
        .command_line = global_options_->command_line,
        .job_type = "input",
        .source_path = settings.source_path,
        .cooked_root = settings.cooked_root,
        .diagnostics = diagnostics,
      },
      writer);
  };
  auto request = internal::BuildInputImportRequest(settings, diagnostics);
  if (!request.has_value()) {
    writer->Error(internal::FormatDiagnostics(diagnostics));
    return refuse();
  }

  if (!options_.job_name.empty()) {
    request->job_name = options_.job_name;
  }
  const auto mounts = ResolveSourceMounts(mount_options_, writer, diagnostics);
  if (!mounts.has_value()
    || !LocateRequestSource(*request, *mounts, writer, diagnostics)) {
    return refuse();
  }

  return RunImportJob(*request, writer, options_.report_path,
    global_options_->command_line, !global_options_->no_tui,
    global_options_->import_service);
}

} // namespace oxygen::content::import::tool
