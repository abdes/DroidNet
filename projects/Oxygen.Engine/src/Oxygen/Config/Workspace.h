//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <fmt/format.h>

#include <Oxygen/Base/Filesystem.h>
#include <Oxygen/Base/Result.h>

namespace oxygen {

//! The folders of a workspace, one for each kind of file.
enum class WorkspaceFolder : uint8_t {
  //! Console variables, console history and the program's own settings.
  kSettings,
  //! Log files.
  kLogs,
  //! Files that people run in the game, such as with the `exec` command.
  kScripts,
  //! Snapshots and GPU captures.
  kCaptures,
  //! Sessions that the engine has recorded by itself. It deletes the oldest
  //! ones when they need too much room.
  kRecordings,
  //! Those that somebody has kept. Only people delete them.
  kKeptRecordings,
};

//! Returns the name of the subfolder on disk.
[[nodiscard]] constexpr auto to_string(const WorkspaceFolder folder) noexcept
  -> std::string_view
{
  switch (folder) {
  case WorkspaceFolder::kSettings:
    return "settings";
  case WorkspaceFolder::kLogs:
    return "logs";
  case WorkspaceFolder::kScripts:
    return "scripts";
  case WorkspaceFolder::kCaptures:
    return "captures";
  case WorkspaceFolder::kRecordings:
    return "recordings";
  case WorkspaceFolder::kKeptRecordings:
    return "kept-recordings";
  }
  return "__NotSupported__";
}

//! The folder in which a running program keeps its files. All paths in it come
//! from here.
/*!
 It has a folder for each kind of file. Only `NewFile` writes on the disk:
 asking for a path makes neither a file nor a folder.

 The workspace of a program that has none has an empty root, and no folders.
*/
class Workspace final {
public:
  explicit Workspace(std::filesystem::path root)
    : root_(std::move(root))
  {
  }

  [[nodiscard]] auto Root() const noexcept -> const std::filesystem::path&
  {
    return root_;
  }

  //! Returns the folder for a kind of file. It may not exist yet.
  [[nodiscard]] auto Folder(const WorkspaceFolder folder) const
    -> std::filesystem::path
  {
    return root_.empty() ? root_ : root_ / to_string(folder);
  }

  //! Returns the path for a name that somebody has typed.
  /*!
   - A plain name, such as `try.txt`, is a file in `folder`.
   - A full path is returned unchanged.
   - A relative path with folders, such as `../try.txt`, is an error.

   Without a workspace, every path is returned unchanged.

   \return The path of the file, which may not exist, or a message for the user.
  */
  [[nodiscard]] auto PathOf(
    const WorkspaceFolder folder, const std::filesystem::path& name) const
    -> Result<std::filesystem::path, std::string>
  {
    if (root_.empty() || name.is_absolute()) {
      return Ok(name);
    }
    const bool is_plain_name
      = !name.empty() && name == name.filename() && name != "." && name != "..";
    if (!is_plain_name) {
      return Err("'" + name.string()
        + "' is neither a plain name nor a full path; a plain name is a file "
          "in '"
        + Folder(folder).string() + "'");
    }
    return Ok(Folder(folder) / name);
  }

  //! Returns a path in `folder` with the present time and then `ending` in its
  //! name, for a file that somebody else makes.
  [[nodiscard]] auto NewPath(const WorkspaceFolder folder,
    const std::string_view ending) const -> std::filesystem::path
  {
    return Folder(folder) / (PresentTime() + std::string(ending));
  }

  //! Makes an empty file with the name of `NewPath`, and its folder. No two
  //! callers get the same one, in whichever program they are.
  /*!
   \return The path of the file, or why it cannot be made.
  */
  [[nodiscard]] auto NewFile(
    const WorkspaceFolder folder, const std::string_view ending) const
    -> Result<std::filesystem::path, std::string>
  {
    if (root_.empty()) {
      return Err(std::string("the program has no workspace"));
    }
    auto path = NewPath(folder, ending);
    auto folder_error = std::error_code {};
    std::filesystem::create_directories(path.parent_path(), folder_error);
    auto error = base::CreateNewFile(path);
    for (auto number = 2; error == std::errc::file_exists; ++number) {
      path = NewPath(folder, fmt::format("-{}{}", number, ending));
      error = base::CreateNewFile(path);
    }
    if (error) {
      return Err(fmt::format("cannot write '{}': {}", path.string(),
        (folder_error ? folder_error : error).message()));
    }
    return Ok(std::move(path));
  }

private:
  //! The local time as `20261228-143012`.
  [[nodiscard]] static auto PresentTime() -> std::string
  {
    using std::chrono::days;
    using std::chrono::floor;
    using std::chrono::seconds;
    const auto now = floor<seconds>(
      std::chrono::current_zone()->to_local(std::chrono::system_clock::now()));
    const auto today = floor<days>(now);
    const auto date = std::chrono::year_month_day { today };
    const auto time = std::chrono::hh_mm_ss { now - today };
    return fmt::format("{:04}{:02}{:02}-{:02}{:02}{:02}",
      static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
      static_cast<unsigned>(date.day()), time.hours().count(),
      time.minutes().count(), time.seconds().count());
  }

  std::filesystem::path root_;
};

} // namespace oxygen
