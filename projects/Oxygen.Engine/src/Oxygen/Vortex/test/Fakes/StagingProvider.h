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

  //! What the last upload wrote.
  [[nodiscard]] auto LastBytes() const noexcept -> std::span<const std::byte>
  {
    return last_;
  }

  auto Allocate(const SizeBytes size, const std::string_view debug_name)
    -> std::expected<Allocation, upload::UploadError> override
  {
    if (fails_) {
      return std::unexpected(upload::UploadError::kStagingAllocFailed);
    }
    auto allocation = provider_->Allocate(size, debug_name);
    if (allocation) {
      last_ = { allocation->Ptr(), size.get() };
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
  std::span<const std::byte> last_;
  bool fails_ { false };
};

} // namespace oxygen::vortex::testing
