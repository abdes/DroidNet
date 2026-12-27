//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

#include <Oxygen/Engine/Scripting/ScriptFileChanges.h>

namespace oxygen::scripting {

namespace {

  auto IsScript(const std::filesystem::path& path) -> bool
  {
    const auto extension = path.extension();
    return extension == ".luau" || extension == ".lua";
  }

} // namespace

ScriptFileChanges::ScriptFileChanges(std::vector<std::filesystem::path> folders)
  : folders_(std::move(folders))
{
}

auto ScriptFileChanges::Look() -> std::vector<std::filesystem::path>
{
  auto changed = std::vector<std::filesystem::path> {};
  for (const auto& folder : folders_) {
    LookInto(folder, changed);
  }
  return changed;
}

auto ScriptFileChanges::LookInto(const std::filesystem::path& folder,
  std::vector<std::filesystem::path>& changed) -> void
{
  // An error ends the walk, and the rest waits for the next look.
  auto walk_error = std::error_code {};
  auto entry = std::filesystem::recursive_directory_iterator {
    folder,
    std::filesystem::directory_options::skip_permission_denied,
    walk_error,
  };
  const auto end = std::filesystem::recursive_directory_iterator {};
  for (; !walk_error && entry != end; entry.increment(walk_error)) {
    auto file_error = std::error_code {};
    if (!IsScript(entry->path()) || !entry->is_regular_file(file_error)) {
      continue;
    }
    const auto time = entry->last_write_time(file_error);
    if (file_error) {
      continue;
    }
    const auto [known, is_new]
      = times_.try_emplace(entry->path().generic_string(), time);
    if (!is_new && known->second != time) {
      known->second = time;
      changed.push_back(entry->path());
    }
  }
}

} // namespace oxygen::scripting
