//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::upload {

class InlineTransfersCoordinator;

//! Wrapper around StagingProvider for per-frame transient structured buffers.
/*!
 Wrapper around StagingProvider (e.g. RingBuffer) for per-frame transient
 structured buffers.

 ### Design Philosophy
 This class implements a "Direct Write" strategy for dynamic data, as opposed to
 the copies in video memory of `PersistentStructuredBuffer`.

 - **Mechanism**: Allocates CPU-visible memory (Upload Heap) that is directly
   readable by the GPU over PCIe.
 - **Usage**: Call `Allocate()`, write data via `GetMappedPtr()`, and bind.
 - **Performance**:
   - **Pros**: Zero copy overhead (no CopyBufferRegion commands), low latency,
     simple synchronization (N-buffering handled by RingBuffer).
   - **Cons**: Slower GPU read access (PCIe vs VRAM).
 - **Best For**: High-frequency data updated every frame (Transforms, Particles,
   Draw Commands) where the cost of managing copies outweighs the read latency.

 ### Transparent Features from RingBufferStaging
 By wrapping `RingBufferStaging`, this class inherits critical features without
 implementing them:
 - **N-Buffering**: The underlying ring buffer automatically cycles through
   memory partitions (Frame 0, Frame 1, ...), ensuring we never write to memory
   the GPU is currently reading.
 - **Synchronization**: `RingBufferStaging` handles fence tracking. If the ring
   wraps around to a partition that is still in use, it waits or grows
   automatically.
 - **Memory Management**: No manual deallocation is needed. The memory is
   "released" by simply advancing the ring head.

 Warning:
   The `stride` of the structured buffer must be a multiple of the `staging`
   provider's alignment. D3D12 requires the SRV FirstElement offset to be
   `ByteOffset / Stride`. If the allocator returns an offset that is not a
   multiple of `stride`, the SRV will point to the wrong location.

 Usage:
 1. Call Allocate(count) at start of frame/view.
 2. Write data through TransientAllocation::TryWriteObject or TryWriteRange.
 3. Bind the returned allocation's SRV.
 4. Advance to a different sequence only after its frame slot is safe to reuse.
*/
class TransientStructuredBuffer {
public:
  struct Binding {
    ShaderVisibleIndex srv { kInvalidShaderVisibleIndex };
    std::uint32_t stride { 0 };
  };

  OXGN_VRTX_API TransientStructuredBuffer(observer_ptr<Graphics> gfx,
    StagingProvider& staging, std::uint32_t stride,
    observer_ptr<InlineTransfersCoordinator> inline_transfers = nullptr,
    std::string debug_label = {},
    bindless::DomainToken domain = bindless::generated::kGlobalSrvDomain);

  OXYGEN_MAKE_NON_COPYABLE(TransientStructuredBuffer)
  OXGN_VRTX_API TransientStructuredBuffer(
    TransientStructuredBuffer&& other) noexcept;
  OXGN_VRTX_API auto operator=(TransientStructuredBuffer&& other) noexcept
    -> TransientStructuredBuffer&;

  OXGN_VRTX_API ~TransientStructuredBuffer();

  //! Set the active frame slot for upcoming allocations and the frame
  //! sequence number which uniquely identifies this frame across slots.
  //! Repeating the same sequence and slot preserves all earlier allocations.
  OXGN_VRTX_API auto OnFrameStart(
    frame::SequenceNumber sequence, frame::Slot slot) -> void;

  //! Allocate memory and create a transient SRV. Returns a handle describing
  //! the allocation. The returned TransientAllocation stays valid for the
  //! duration of the frame (until OnFrameStart advances the corresponding slot
  //! to a different sequence). Callers should check IsValid(sequence) to assert
  //! the allocation is for the expected frame sequence.
  struct TransientAllocation {
    ShaderVisibleIndex srv { kInvalidShaderVisibleIndex };
    void* mapped_ptr { nullptr };
    std::uint64_t size_bytes { 0 };
    frame::SequenceNumber sequence { frame::SequenceNumber { 0 } };
    frame::Slot slot { frame::kInvalidSlot };

    //! Check that this allocation was created in the provided frame
    //! sequence and therefore is still valid for consumption.
    [[nodiscard]] auto IsValid(frame::SequenceNumber seq) const noexcept -> bool
    {
      return sequence == seq && srv.IsValid() && mapped_ptr != nullptr;
    }

    template <typename T>
    [[nodiscard]] auto TryWriteObject(const T& value) const noexcept -> bool
    {
      static_assert(std::is_trivially_copyable_v<T>,
        "TransientAllocation::TryWriteObject requires a trivially copyable "
        "payload");
      if (mapped_ptr == nullptr || size_bytes < sizeof(T)) {
        return false;
      }

      std::memcpy(mapped_ptr, &value, sizeof(T));
      return true;
    }

    template <typename T, std::size_t Extent>
    [[nodiscard]] auto TryWriteRange(std::span<T, Extent> values) const noexcept
      -> bool
    {
      using ValueT = std::remove_const_t<T>;
      static_assert(std::is_trivially_copyable_v<ValueT>,
        "TransientAllocation::TryWriteRange requires trivially copyable "
        "elements");
      const auto required_bytes = values.size_bytes();
      if (mapped_ptr == nullptr || size_bytes < required_bytes) {
        return false;
      }
      if (required_bytes == 0U) {
        return true;
      }

      std::memcpy(mapped_ptr, values.data(), required_bytes);
      return true;
    }
  };

  OXGN_VRTX_API auto Allocate(std::uint32_t element_count)
    -> std::expected<TransientAllocation, std::error_code>;

  OXGN_VRTX_NDAPI auto GetActiveBuffer() const noexcept
    -> const graphics::Buffer*;

private:
  //! Release the SRV descriptor. Memory is recycled by StagingProvider
  //! automatically.
  OXGN_VRTX_API auto Reset() -> void;
  struct SlotAlloc {
    std::optional<StagingProvider::Allocation> allocation;
    ShaderVisibleIndex srv_index { kInvalidShaderVisibleIndex };
    oxygen::graphics::NativeView native_view;
    frame::SequenceNumber sequence { frame::SequenceNumber { 0 } };
  };

  struct SlotData {
    // Multi-allocation per frame slot: keep all allocations until slot reset
    std::vector<SlotAlloc> allocs;
  };

  //! Receives the provider's frame start for whichever object currently owns
  //! this buffer's state; moves re-point it, destruction detaches it.
  class FrameAnchor final : public StagingProvider::FrameListener {
  public:
    explicit FrameAnchor(TransientStructuredBuffer* owner) noexcept
      : owner_(owner)
    {
    }
    auto Retarget(TransientStructuredBuffer* owner) noexcept -> void
    {
      owner_ = owner;
    }
    auto OnStagingFrameStart(frame::SequenceNumber sequence, frame::Slot slot)
      -> void override
    {
      if (owner_ != nullptr) {
        owner_->OnFrameStart(sequence, slot);
      }
    }

  private:
    TransientStructuredBuffer* owner_;
  };

  observer_ptr<Graphics> gfx_;
  StagingProvider* staging_; // stored as pointer for assignability
  std::uint32_t stride_;
  observer_ptr<InlineTransfersCoordinator> inline_transfers_;
  std::string debug_label_;
  bindless::DomainToken domain_ { bindless::generated::kGlobalSrvDomain };
  frame::Slot current_slot_ { frame::kInvalidSlot };
  // Sequence number for the current frame; stored so returned allocations
  // include the frame sequence they were created in.
  frame::SequenceNumber current_frame_ { frame::SequenceNumber { 0 } };
  //! The last frame whose budget rejection was logged; one warning per frame.
  frame::SequenceNumber budget_warning_frame_ { frame::kInvalidSequenceNumber };
  std::array<SlotData, frame::kFramesInFlight.get()> slots_ {};
  std::shared_ptr<FrameAnchor> frame_anchor_;

  auto ResetSlot(std::uint32_t slot_index) -> void;
  auto ReleaseAllocView(SlotAlloc& slot) -> void;
  [[nodiscard]] auto ActiveSlot() const noexcept -> SlotData const*;
  [[nodiscard]] auto ActiveSlot() noexcept -> SlotData*;
};

} // namespace oxygen::vortex::upload
