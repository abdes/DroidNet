//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <string_view>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Host/Internal/ISnapshotSource.h>
#include <Oxygen/Host/api_export.h>
#include <Oxygen/OxCo/Co.h>

namespace oxygen {
class Platform;
namespace commands {
  class CommandRegistry;
} // namespace commands
} // namespace oxygen

namespace oxygen::host {

//! The command `host.snapshot`: saves an image of a view as a PNG file.
/*!
 Its parameters are `mode`, `path` and `view`, all optional. It replies when the
 file is written, with the full path and what the image shows.

 A plain file name is a file in the captures of the workspace. Without a name,
 every image gets a new file there. An existing file with the name is replaced.
 A path that is neither a plain name nor a full path is refused before an image
 is taken.
*/
class SnapshotCommand final {
public:
  static constexpr std::string_view kName = "host.snapshot";

  //! `source` must outlive the command. Files are written on the thread pool of
  //! `platform`.
  OXGN_HOST_API SnapshotCommand(Workspace workspace,
    std::shared_ptr<Platform> platform, observer_ptr<ISnapshotSource> source);
  OXGN_HOST_API ~SnapshotCommand();

  OXYGEN_MAKE_NON_COPYABLE(SnapshotCommand)
  OXYGEN_MAKE_NON_MOVABLE(SnapshotCommand)

  //! Adds the command to `registry`, which must not run it after this object is
  //! gone.
  OXGN_HOST_API auto Register(commands::CommandRegistry& registry) -> void;

private:
  auto Run(commands::CommandArgs args) -> co::Co<commands::CommandResult>;

  Workspace workspace_;
  std::shared_ptr<Platform> platform_;
  observer_ptr<ISnapshotSource> source_;
};

} // namespace oxygen::host
