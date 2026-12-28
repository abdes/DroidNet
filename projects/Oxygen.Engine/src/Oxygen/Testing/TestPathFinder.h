//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <filesystem>

#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>

namespace oxygen::testing {

//! Returns a path finder whose engine root, user data folder and workspace are
//! all `folder`.
[[nodiscard]] inline auto MakeTestPathFinder(
  const std::filesystem::path& folder) -> PathFinder
{
  return PathFinder {
    PathFinderConfig::Create()
      .WithEngineRoot(folder)
      .WithUserDataFolder(folder)
      .WithWorkspace(folder)
      .BuildShared(),
    folder,
  };
}

//! Returns a path finder for tests that read and write no files.
/*!
 Its paths are in the temporary folder, so a file that is written by accident
 does not end up in the sources or in the user's profile. Tests that use files
 pass a folder of their own.
*/
[[nodiscard]] inline auto MakeTestPathFinder() -> PathFinder
{
  return MakeTestPathFinder(
    std::filesystem::temp_directory_path() / "oxygen-tests" / "path-finder");
}

} // namespace oxygen::testing
