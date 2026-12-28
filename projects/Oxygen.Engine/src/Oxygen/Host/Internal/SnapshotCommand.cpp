//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Host/Internal/ISnapshotSource.h>
#include <Oxygen/Host/Internal/MainViewOptions.h>
#include <Oxygen/Host/Internal/PngEncoder.h>
#include <Oxygen/Host/Internal/SnapshotCommand.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Serio/AtomicFile.h>

namespace oxygen::host {

using commands::CommandArgs;
using commands::CommandContext;
using commands::CommandDefinition;
using commands::CommandParam;
using commands::CommandResult;
using commands::ExecutionStatus;
using commands::ParamType;
using commands::ParamValue;

namespace {

  //! What follows the time in the name of a file that nobody has named.
  auto NameEnding(const Snapshot& snapshot, const std::string_view mode)
    -> std::string
  {
    auto view = snapshot.view;
    std::ranges::replace_if(
      view, [](const unsigned char c) -> bool { return std::isalnum(c) == 0; },
      '_');
    return fmt::format("-{}-frame{}-{}.png", view, snapshot.frame, mode);
  }

  //! Writes the image, with the folder it goes to.
  auto WritePng(const std::vector<std::byte>& png,
    const std::filesystem::path& path) -> Result<void, std::string>
  {
    auto error = std::error_code {};
    std::filesystem::create_directories(path.parent_path(), error);
    if (const auto written = serio::WriteFileAtomically(path, png); !written) {
      return Err(fmt::format("cannot write '{}': {}", path.string(),
        (error ? error : written.error()).message()));
    }
    return {};
  }

  //! Saves the image as `file`, or as a new file when there is no name. Returns
  //! where it is.
  auto SavePng(const Snapshot& snapshot, const std::string_view mode,
    std::filesystem::path file, const Workspace& workspace)
    -> Result<std::filesystem::path, std::string>
  {
    const auto png = EncodePng(snapshot.image);
    if (!png) {
      return Err(png.error());
    }
    const auto is_new = file.empty();
    if (is_new) {
      auto made = workspace.NewFile(
        WorkspaceFolder::kCaptures, NameEnding(snapshot, mode));
      if (!made) {
        return Err(std::move(made).error());
      }
      file = *std::move(made);
    }
    if (const auto written = WritePng(*png, file); !written) {
      if (is_new) {
        auto ignored = std::error_code {};
        std::filesystem::remove(file, ignored);
      }
      return Err(written.error());
    }
    return Ok(std::move(file));
  }

  auto Definition() -> CommandDefinition
  {
    auto modes = SelectableViewModes();
    modes.insert(modes.begin(), std::string(kShownMode));
    return {
      .name = std::string(SnapshotCommand::kName),
      .label = "Snapshot",
      .help = "Save an image of a view as a PNG file: its own image as it is "
              "shown, or the same frame rendered in another view mode",
      .params = {
        CommandParam {
          .name = "mode",
          .type = ParamType::kEnum,
          .help = "shown, or a view mode",
          .default_value = ParamValue { std::string(kShownMode) },
          .allowed_values = std::move(modes),
        },
        CommandParam {
          .name = "path",
          .type = ParamType::kPath,
          .help = "The file to write: a plain name in the captures of the work "
                  "area, or a full path; a new file when empty",
          .default_value = ParamValue { std::string {} },
        },
        CommandParam {
          .name = "view",
          .type = ParamType::kString,
          .help = "The name of the view; the main view when empty",
          .default_value = ParamValue { std::string {} },
        },
      },
      .result_schema = nlohmann::json {
        { "type", "object" },
        { "properties",
          {
            { "path", { { "type", "string" } } },
            { "view", { { "type", "string" } } },
            { "mode", { { "type", "string" } } },
            { "frame", { { "type", "integer" } } },
            { "width", { { "type", "integer" } } },
            { "height", { { "type", "integer" } } },
          }, },
      },
    };
  }

} // namespace

SnapshotCommand::SnapshotCommand(Workspace workspace,
  std::shared_ptr<Platform> platform,
  const observer_ptr<ISnapshotSource> source)
  : workspace_(std::move(workspace))
  , platform_(std::move(platform))
  , source_(source)
{
  CHECK_NOTNULL_F(platform_);
  CHECK_NOTNULL_F(source_.get());
}

SnapshotCommand::~SnapshotCommand() = default;

auto SnapshotCommand::Register(commands::CommandRegistry& registry) -> void
{
  auto definition = Definition();
  definition.async_handler
    = [this](CommandArgs args, const CommandContext&) -> co::Co<CommandResult> {
    return Run(std::move(args));
  };
  static_cast<void>(registry.Register(std::move(definition)));
}

auto SnapshotCommand::Run(const CommandArgs args) -> co::Co<CommandResult>
{
  const auto& mode = args.GetString("mode");
  auto file = std::filesystem::path(args.GetString("path"));
  if (!file.empty()) {
    auto path = workspace_.PathOf(WorkspaceFolder::kCaptures, file);
    if (!path) {
      co_return CommandResult::Failure(
        ExecutionStatus::kInvalidArguments, path.error());
    }
    file = *std::move(path);
  }
  const auto workspace = workspace_;
  const auto platform = platform_;
  const auto snapshot
    = source_->Take({ .view = args.GetString("view"), .mode = mode });

  // From here on, this object may be gone.
  co_await snapshot->done;
  if (!snapshot->failure.empty()) {
    co_return CommandResult::Failure(
      ExecutionStatus::kError, snapshot->failure);
  }
  const auto saved = co_await platform->Threads().Run(
    [snapshot, mode, file,
      workspace] -> Result<std::filesystem::path, std::string> {
      return SavePng(*snapshot, mode, file, workspace);
    });
  if (!saved) {
    co_return CommandResult::Failure(ExecutionStatus::kError, saved.error());
  }
  co_return CommandResult::Success(saved->string(),
    nlohmann::json {
      { "path", saved->string() },
      { "view", snapshot->view },
      { "mode", mode },
      { "frame", snapshot->frame.get() },
      { "width", snapshot->image.width },
      { "height", snapshot->image.height },
    });
}

} // namespace oxygen::host
