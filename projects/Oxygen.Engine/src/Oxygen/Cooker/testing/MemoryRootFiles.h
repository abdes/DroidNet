//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/LooseCookedIndex.h>
#include <Oxygen/Cooker/testing/CookedBytes.h>
#include <Oxygen/Serio/AnyDevice.h>
#include <Oxygen/Serio/MemoryFile.h>

namespace oxygen::cooker::testing {

//! The files of a loose cooked root held in memory, as an integrity check
//! reads them.
/*!
 A test damages what `LooseCookedRoot::Files` returned and checks it, with no
 folder on disk:

 ```cpp
 auto files = root.Files();
 files.erase(root.StoredPath("Materials/Red.omat"));
 index.CheckContent(MemoryRootFiles(files), IntegrityCheck::kMetadata);
 ```
*/
class MemoryRootFiles final : public content::lc::RootFiles {
public:
  explicit MemoryRootFiles(LooseCookedFiles files)
    : files_(std::move(files))
  {
  }

  //! Every file; the folders that hold them are not listed.
  [[nodiscard]] auto List() const
    -> std::vector<content::lc::RootEntry> override
  {
    auto entries = std::vector<content::lc::RootEntry> {};
    for (const auto& [path, bytes] : files_) {
      entries.push_back({
        .relative_path = path,
        .kind = content::lc::RootEntryKind::kFile,
        .size = bytes.size(),
      });
    }
    return entries;
  }

  [[nodiscard]] auto Open(const std::string_view relative_path) const
    -> Result<serio::AnyDevice> override
  {
    const auto it = files_.find(std::string(relative_path));
    if (it == files_.end()) {
      return ::oxygen::Err(
        std::make_error_code(std::errc::no_such_file_or_directory));
    }
    auto file = serio::MemoryFile::FromBytes(it->second);
    if (!file) {
      return ::oxygen::Err(file.error());
    }
    return ::oxygen::Ok(serio::AnyDevice(std::move(file).value()));
  }

private:
  LooseCookedFiles files_;
};

} // namespace oxygen::cooker::testing
