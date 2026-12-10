//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <system_error>
#include <utility>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Serio/AnyDevice.h>
#include <Oxygen/Serio/IoDriver.h>
#include <Oxygen/Serio/Types.h>

namespace oxygen::cooker::testing {

//! A storage that refuses the publications a test names, as a full disk or a
//! file another process holds open refuses them.
/*!
 Every other operation, and the publications `Refuse` does not name, go to
 the storage it wraps. A test sets what to refuse between imports, never
 while one runs.

 ```cpp
 RefusingStorage storage(RealCookerStorage());
 storage.Refuse([](const auto& path) { return path.filename() == "x.data"; });
 ```
*/
class RefusingStorage final : public content::cooked::ImportStorage {
public:
  //! Decides which publications are refused.
  using Filter = std::function<bool(const std::filesystem::path&)>;

  explicit RefusingStorage(content::cooked::ImportStorage& inner)
    : inner_(make_observer(&inner))
  {
  }

  ~RefusingStorage() override = default;

  OXYGEN_MAKE_NON_COPYABLE(RefusingStorage)
  OXYGEN_MAKE_NON_MOVABLE(RefusingStorage)

  //! Refuses from now on the publications `filter` names; none when empty.
  auto Refuse(Filter filter) -> void { filter_ = std::move(filter); }

  [[nodiscard]] auto KindOf(const std::filesystem::path& path) const
    -> content::cooked::PathKind override
  {
    return inner_->KindOf(path);
  }

  [[nodiscard]] auto Open(const std::filesystem::path& path) const
    -> Result<serio::AnyDevice> override
  {
    return inner_->Open(path);
  }

  [[nodiscard]] auto List(const std::filesystem::path& path) const
    -> Result<std::vector<content::lc::RootEntry>> override
  {
    return inner_->List(path);
  }

  [[nodiscard]] auto Publish(const std::filesystem::path& path)
    -> Result<std::unique_ptr<content::cooked::Publication>> override
  {
    if (Refuses(path)) {
      return ::oxygen::Err(std::errc::io_error);
    }
    return inner_->Publish(path);
  }

  [[nodiscard]] auto PublishAsync(serio::IoDriver& driver,
    std::filesystem::path path, const std::span<const std::byte> bytes)
    -> co::Co<Result<void>> override
  {
    if (Refuses(path)) {
      co_return ::oxygen::Err(std::errc::io_error);
    }
    co_return co_await inner_->PublishAsync(driver, std::move(path), bytes);
  }

  [[nodiscard]] auto OpenData(serio::IoDriver& driver,
    const std::filesystem::path& path) -> Result<serio::AnyAsyncDevice> override
  {
    return inner_->OpenData(driver, path);
  }

  [[nodiscard]] auto Remove(const std::filesystem::path& path)
    -> Result<void> override
  {
    return inner_->Remove(path);
  }

  [[nodiscard]] auto RemoveEmptyFolder(const std::filesystem::path& path)
    -> Result<bool> override
  {
    return inner_->RemoveEmptyFolder(path);
  }

  [[nodiscard]] auto Move(const std::filesystem::path& from,
    const std::filesystem::path& to) -> Result<void> override
  {
    return inner_->Move(from, to);
  }

  [[nodiscard]] auto SizeOf(const std::filesystem::path& path) const
    -> std::optional<serio::ByteCount> override
  {
    return inner_->SizeOf(path);
  }

  [[nodiscard]] auto TryLock(
    const std::filesystem::path& path, const serio::FileLockMode mode) const
    -> Result<std::unique_ptr<content::cooked::StorageLock>> override
  {
    return inner_->TryLock(path, mode);
  }

  [[nodiscard]] auto Truncate(const std::filesystem::path& path,
    const serio::ByteCount size) -> Result<void> override
  {
    return inner_->Truncate(path, size);
  }

private:
  [[nodiscard]] auto Refuses(const std::filesystem::path& path) const -> bool
  {
    return filter_ && filter_(path);
  }

  observer_ptr<content::cooked::ImportStorage> inner_;
  Filter filter_;
};

} // namespace oxygen::cooker::testing
