//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <filesystem>
#include <string>
#include <system_error>

#include <Oxygen/Base/api_export.h>

namespace oxygen::base {

//! Convert a logical path at a physical filesystem boundary.
//! Windows paths become absolute, normalized extended-length paths; explicit
//! device/extended paths are preserved. Empty and non-Windows paths are
//! unchanged. Keep the original path for identities, persisted records and
//! diagnostics.
OXGN_BASE_NDAPI auto ToNativePath(const std::filesystem::path& path)
  -> std::filesystem::path;

//! Remove Windows drive/UNC extended-length prefixes from filesystem results.
//! Device paths without a normal drive/UNC spelling remain unchanged.
OXGN_BASE_NDAPI auto ToLogicalPath(const std::filesystem::path& path)
  -> std::filesystem::path;

//! Return an absolute, lexically normalized UTF-8 key for application path
//! maps. Windows keys use invariant uppercase; POSIX keys preserve case. This
//! is for ordinary case-insensitive Windows paths, not opted-in case-sensitive
//! trees. Does not resolve symlinks or query filesystem metadata. The key is
//! not a path to persist or pass to filesystem operations.
OXGN_BASE_NDAPI auto PathIdentityKey(const std::filesystem::path& path)
  -> std::string;

//! Returns the folder where applications keep data for the current user.
//! That is `%LOCALAPPDATA%` on Windows, and `$XDG_DATA_HOME` or
//! `~/.local/share` elsewhere. Falls back to the temporary folder when the
//! environment names none.
OXGN_BASE_NDAPI auto UserDataFolder() -> std::filesystem::path;

//! Returns the folder for files that live as long as the user's session, such
//! as those that announce a running process. That is `$XDG_RUNTIME_DIR` where
//! it exists, and otherwise `UserDataFolder()`.
OXGN_BASE_NDAPI auto UserRuntimeFolder() -> std::filesystem::path;

//! Creates an empty file. It is an error when there is one already
//! (`std::errc::file_exists`), so of several who ask for the same file, one
//! gets it.
OXGN_BASE_NDAPI auto CreateNewFile(const std::filesystem::path& path)
  -> std::error_code;

} // namespace oxygen::base
