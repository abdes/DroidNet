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
#include <Oxygen/Cooker/Import/Internal/Utils/DescriptorDocument.h>
#include <Oxygen/Cooker/Import/ScriptImportRequestBuilder.h>
#include <Oxygen/Cooker/Tools/ImportTool/ImportRunner.h>
#include <Oxygen/Cooker/Tools/ImportTool/MessageWriter.h>
#include <Oxygen/Cooker/Tools/ImportTool/ScriptCommand.h>

namespace oxygen::content::import::tool {

namespace {

  using oxygen::clap::CommandBuilder;
  using oxygen::clap::Option;

} // namespace

auto ScriptCommand::Name() const -> std::string_view { return "script"; }

auto ScriptCommand::BuildCommand() -> std::shared_ptr<clap::Command>
{
  auto source_path = Option::Positional("source")
                       .About("Path to the source script file")
                       .Required()
                       .WithValue<std::string>()
                       .StoreTo(&options_.source_path)
                       .Build();

  auto cooked_root = Option::WithKey("output")
                       .About("Destination cooked root directory")
                       .Short("i")
                       .Long("output")
                       .WithValue<std::string>()
                       .StoreTo(&options_.cooked_root)
                       .Build();

  auto virtual_path
    = Option::WithKey("virtual-path")
        .About("Identity of the cooked script: its descriptor is written at "
               "this virtual path")
        .Long("virtual-path")
        .Required()
        .WithValue<std::string>()
        .StoreTo(&options_.virtual_path)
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

  auto compile_scripts = Option::WithKey("compile")
                           .About("Compile script source during import")
                           .Long("compile")
                           .WithValue<bool>()
                           .StoreTo(&options_.compile_scripts)
                           .Build();

  auto compile_mode = Option::WithKey("compile-mode")
                        .About("Script compile mode (debug or optimized)")
                        .Long("compile-mode")
                        .WithValue<std::string>()
                        .DefaultValue(options_.compile_mode)
                        .StoreTo(&options_.compile_mode)
                        .Build();

  auto script_storage = Option::WithKey("script-storage")
                          .About("Script storage mode (embedded or external)")
                          .Long("script-storage")
                          .WithValue<std::string>()
                          .StoreTo(&options_.script_storage)
                          .Build();

  return CommandBuilder("script")
    .WithOptions(BuildSourceMountOptions(mount_options_))
    .About("Import a standalone script asset")
    .WithPositionalArguments(source_path)
    .WithOption(std::move(cooked_root))
    .WithOption(std::move(virtual_path))
    .WithOption(std::move(job_name))
    .WithOption(std::move(report))
    .WithOption(std::move(compile_scripts))
    .WithOption(std::move(compile_mode))
    .WithOption(std::move(script_storage));
}

auto ScriptCommand::Execute() -> std::expected<void, std::error_code>
{
  auto settings = options_;

  if (global_options_ != nullptr && settings.cooked_root.empty()) {
    settings.cooked_root = global_options_->cooked_root;
  }

  DCHECK_F(global_options_ != nullptr && global_options_->writer,
    "Global message writer must be set by main");
  auto writer = global_options_->writer;

  auto diagnostics = std::vector<ImportDiagnostic> {};
  const auto refuse = [&] -> std::unexpected<std::error_code> {
    return RefuseImportJob(
      {
        .report_path = settings.report_path,
        .command_line = global_options_->command_line,
        .job_type = "script",
        .source_path = settings.source_path,
        .cooked_root = settings.cooked_root,
        .diagnostics = diagnostics,
      },
      writer);
  };
  const auto mounts = ResolveSourceMounts(mount_options_, writer, diagnostics);
  if (!mounts.has_value()) {
    return refuse();
  }
  auto request = internal::BuildScriptAssetRequest(settings, diagnostics);
  if (!request.has_value()) {
    writer->Error(internal::FormatDiagnostics(diagnostics));
    return refuse();
  }
  if (!LocateRequestSource(*request, *mounts, writer, diagnostics)) {
    return refuse();
  }

  return RunImportJob(*request, writer, settings.report_path,
    global_options_->command_line, !global_options_->no_tui,
    global_options_->import_service);
}

} // namespace oxygen::content::import::tool
