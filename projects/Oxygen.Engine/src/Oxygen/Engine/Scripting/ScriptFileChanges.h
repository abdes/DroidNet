//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include <Oxygen/Engine/api_export.h>

namespace oxygen::scripting {

//! Finds the scripts in some folders that were saved since the last look.
/*!
 Folders and files come and go while it looks, as when another version is
 checked out. What is gone is left out, and what a look has missed is found by
 the next one. It never throws for that.
*/
class ScriptFileChanges final {
public:
  OXGN_NGIN_API explicit ScriptFileChanges(
    std::vector<std::filesystem::path> folders);

  //! The scripts whose time is another one than at the last look. One that is
  //! seen for the first time is only remembered.
  OXGN_NGIN_NDAPI auto Look() -> std::vector<std::filesystem::path>;

private:
  auto LookInto(const std::filesystem::path& folder,
    std::vector<std::filesystem::path>& changed) -> void;

  std::vector<std::filesystem::path> folders_;
  std::unordered_map<std::string, std::filesystem::file_time_type> times_;
};

} // namespace oxygen::scripting
