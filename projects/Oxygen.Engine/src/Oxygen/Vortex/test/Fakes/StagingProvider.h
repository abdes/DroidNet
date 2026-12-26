//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <expected>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Vortex/Upload/Errors.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/Upload/Types.h>
#include <Oxygen/Vortex/Upload/UploaderTag.h>

namespace oxygen::vortex::testing {

//! Gives the memory of another provider. A test can have it fail, and read what
//! was written there.
class FakeStagingProvider final : public upload::StagingProvider {
public:
  FakeStagingProvider(const upload::UploaderTag tag,
    std::shared_ptr<upload::StagingProvider> provider)
    : StagingProvider(tag)
    , provider_(std::move(provider))
  {
  }

  auto SetFails(const bool fails) -> void { fails_ = fails; }

  //! What each upload wrote, from the start or since `ForgetUploads`.
  [[nodiscard]] auto Uploads() const noexcept
    -> std::span<const std::span<const std::byte>>
  {
    return uploads_;
  }
  auto ForgetUploads() -> void { uploads_.clear(); }

  //! What the last upload wrote.
  [[nodiscard]] auto LastBytes() const -> std::span<const std::byte>
  {
    return uploads_.empty() ? std::span<const std::byte> {} : uploads_.back();
  }

  auto Allocate(const SizeBytes size, const std::string_view debug_name)
    -> std::expected<Allocation, upload::UploadError> override
  {
    if (fails_) {
      return std::unexpected(upload::UploadError::kStagingAllocFailed);
    }
    auto allocation = provider_->Allocate(size, debug_name);
    if (allocation) {
      uploads_.emplace_back(allocation->Ptr(), size.get());
    }
    return allocation;
  }

  auto RetireCompleted(const upload::UploaderTag tag,
    const upload::FenceValue completed) -> void override
  {
    provider_->RetireCompleted(tag, completed);
  }

private:
  std::shared_ptr<upload::StagingProvider> provider_;
  std::vector<std::span<const std::byte>> uploads_;
  bool fails_ { false };
};

} // namespace oxygen::vortex::testing
