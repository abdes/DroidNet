//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::upload {

//! Simple ring/linear staging allocator over a single mapped upload buffer.
/*! Allocations are sub-ranges within one CPU-visible buffer. The allocator
    linearly bumps an offset for each Allocate() and grows the buffer with a
    slack factor when capacity is insufficient. On RetireCompleted(), the
    allocator resets the bump pointer so the entire buffer is reused in the next
    epoch. This avoids per-allocation fence tracking and works with the
    coordinator's retire cycle.

    Must be created via UploadCoordinator::CreateRingBufferStaging.

    Notes
    - The buffer is persistently mapped; unmapping happens only when resizing or
      explicitly on RetireCompleted() if desired in future revisions.
    - Offsets are aligned to the configured boundary (e.g. 16 or 256 bytes).
    - **Structured Buffers**: If using this provider for Structured Buffers (via
      TransientStructuredBuffer), ensure that the structure stride is a multiple
      of the alignment. Otherwise, the SRV offset (which must be stride-aligned)
      may not match the byte offset returned by Allocate().
*/
class RingBufferStaging final : public StagingProvider {
  friend class UploadCoordinator;

public:
  static constexpr auto kDefaultInitialPartitionBytes
    = SizeBytes { 10ULL * 1024ULL * 1024ULL };
  explicit RingBufferStaging(UploaderTag tag, observer_ptr<Graphics> gfx,
    frame::SlotCount partitions, std::uint32_t alignment, float slack)
    : StagingProvider(tag)
    , gfx_(gfx)
    , partitions_count_(partitions)
    , alignment_(alignment)
    , slack_(slack)
    , debug_name_("RingBufferStaging")
  {
    DCHECK_F(alignment_ > 0, "RingBufferStaging requires non-zero alignment");
    DCHECK_F((alignment_ & (alignment_ - 1)) == 0,
      "RingBufferStaging alignment must be power-of-two, got %u", alignment_);
    heads_.assign(partitions_count_.get(), 0ULL);
  }

  explicit RingBufferStaging(UploaderTag tag, observer_ptr<Graphics> gfx,
    frame::SlotCount partitions, std::uint32_t alignment, float slack,
    std::string_view debug_name, graphics::AllocationBudgetTag budget = {},
    SizeBytes initial_partition_bytes = kDefaultInitialPartitionBytes)
    : StagingProvider(tag)
    , gfx_(gfx)
    , partitions_count_(partitions)
    , alignment_(alignment)
    , slack_(slack)
    , debug_name_(
        debug_name.empty() ? "RingBufferStaging" : std::string(debug_name))
    , budget_(std::move(budget))
    , initial_partition_bytes_(initial_partition_bytes)
  {
    DCHECK_F(alignment_ > 0, "RingBufferStaging requires non-zero alignment");
    DCHECK_F((alignment_ & (alignment_ - 1)) == 0,
      "RingBufferStaging alignment must be power-of-two, got %u", alignment_);
    heads_.assign(partitions_count_.get(), 0ULL);
  }
  ~RingBufferStaging() override;

  OXYGEN_MAKE_NON_COPYABLE(RingBufferStaging)
  OXYGEN_MAKE_NON_MOVABLE(RingBufferStaging)

  auto Allocate(SizeBytes size, std::string_view debug_name)
    -> std::expected<Allocation, UploadError> override;

  auto RetireCompleted(UploaderTag /*tag*/, FenceValue completed)
    -> void override;

  // Notify of frame slot change without RTTI
  OXGN_VRTX_API auto OnFrameStart(UploaderTag /*tag*/, frame::Slot slot)
    -> void override;

  // Notify of frame slot change without RTTI
  OXGN_VRTX_API auto OnFrameStart(
    InlineCoordinatorTag /*tag*/, frame::Slot slot) -> void override;

  OXGN_VRTX_API auto TrimExcessCapacity(std::string_view debug_name)
    -> bool override;

protected:
  auto FinalizeStats() -> void override;

private:
  auto OnFrameStartInternal(frame::Slot slot) -> void;

  //! Gives memory back when the last frames needed only a small part of it.
  auto ShrinkAfterQuietFrames() -> void;
  auto ForgetQuietFrames() noexcept -> void;
  auto ShrinkTo(std::uint64_t bytes_per_partition, std::string_view debug_name)
    -> bool;

  auto RecreateBuffer(std::uint64_t aligned_per_partition,
    std::string_view debug_name) -> std::expected<void, UploadError>;

  // Select active partition (frame slot) and reset its bump pointer.
  auto SetActivePartition(frame::Slot slot) noexcept -> void;

  auto EnsureCapacity(std::uint64_t required, std::string_view debug_name)
    -> std::expected<void, UploadError>;
  auto UnMap() noexcept -> void;

  observer_ptr<Graphics> gfx_;
  std::shared_ptr<graphics::Buffer> buffer_;
  std::byte* mapped_ptr_ { nullptr };
  // Partitioning
  frame::SlotCount partitions_count_ { 1 };
  frame::Slot active_partition_ { 0 };
  std::uint64_t capacity_per_partition_ { 0 }; // bytes per partition
  std::vector<std::uint64_t> heads_; // bump per partition
  std::uint64_t capacity_ { 0 }; // total bytes
  std::uint32_t alignment_;
  float slack_ { 0.0 };

  // Retirement observation: incremented on RetireCompleted(); at Allocate()
  // we record the current value per active partition. On reuse, if no new
  // retirement was observed, we log a warning before overwriting.
  std::uint64_t retire_count_ { 0ULL };
  std::vector<std::uint64_t> partition_last_seen_retire_count_;
  FenceValue last_completed_fence_ { 0 };

  // Frames in a row that used only a small part of a large partition, and the
  // most that one of them used.
  std::uint32_t quiet_frames_ { 0U };
  std::uint64_t most_used_ { 0U };

  // Stable scenario-based name used for the underlying upload buffer resource
  // (e.g. for PIX). Per-allocation debug labels are still accepted by
  // Allocate() for logging and telemetry.
  std::string debug_name_;
  graphics::AllocationBudgetTag budget_;
  SizeBytes initial_partition_bytes_ { kDefaultInitialPartitionBytes };
};

} // namespace oxygen::vortex::upload
