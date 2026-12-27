//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <span>
#include <stdexcept>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Nexus/IndexReuse.h>

namespace oxygen::nexus {

struct IndexPoolTestAccess;

//! Gives out indices into a table, and lets an index be used again when no
//! frame on its way can still read what it stood for.
/*!
 New indices come without a gap, from zero, so an owner can keep its table in
 arrays of `IndexCount()` elements.

 The slot of an index that nobody uses says which one comes next in the list
 where it is. So the lists need no memory of their own: to release an index
 takes none and cannot fail, and all that waited for a frame is free at once.

 All functions can be called from any thread. The calls with a span take the
 lock once for all of it.

 @see IndexReuse, for an index that waits for a piece of work on the GPU.
*/
template <IndexLike IndexType> class IndexPool {
public:
  using Handle = VersionedIndex<IndexType>;

  IndexPool() = default;
  ~IndexPool() = default;
  OXYGEN_MAKE_NON_COPYABLE(IndexPool)
  OXYGEN_MAKE_NON_MOVABLE(IndexPool)

  [[nodiscard]] auto Allocate() -> Handle
  {
    auto handle = Handle {};
    Allocate(std::span { &handle, 1U });
    return handle;
  }

  //! Fills all of `handles`, or throws and gives out none.
  auto Allocate(const std::span<Handle> handles) -> void
  {
    const std::scoped_lock lock(mutex_);
    if (handles.size() > free_count_) {
      ReserveNewSlots(handles.size() - free_count_);
    }
    for (auto& handle : handles) {
      handle = StartLife();
    }
  }

  //! Ends the life of `handle` now. Its index can be used again when the
  //! current frame slot begins anew. False when the handle was not current.
  auto Release(const Handle handle) noexcept -> bool
  {
    return Release(std::span { &handle, 1U }) == 1U;
  }

  //! Returns how many of `handles` were current.
  auto Release(const std::span<const Handle> handles) noexcept -> std::size_t
  {
    const std::scoped_lock lock(mutex_);
    auto released = std::size_t { 0U };
    for (const auto& handle : handles) {
      const auto end = EndLife(handle);
      if (end == LifeEnd::kReusable) {
        AppendToWaiting(IndexValue(handle));
      }
      released += end != LifeEnd::kRefused ? 1U : 0U;
    }
    return released;
  }

  //! As `Release`, for an index that the GPU never saw: it can be used again at
  //! once.
  auto ReleaseNow(const Handle handle) noexcept -> bool
  {
    const std::scoped_lock lock(mutex_);
    const auto end = EndLife(handle);
    if (end == LifeEnd::kReusable) {
      const auto index = IndexValue(handle);
      slots_[index].link = first_free_;
      first_free_ = index;
      ++free_count_;
      ++telemetry_.reclaimed_count;
    }
    return end != LifeEnd::kRefused;
  }

  [[nodiscard]] auto IsHandleCurrent(const Handle handle) const noexcept -> bool
  {
    const std::scoped_lock lock(mutex_);
    return IsCurrent(handle);
  }

  //! How many indices there are, whether in use or not.
  [[nodiscard]] auto IndexCount() const noexcept -> std::size_t
  {
    const std::scoped_lock lock(mutex_);
    return slots_.size();
  }

  [[nodiscard]] auto GetTelemetrySnapshot() const noexcept
    -> IndexReuseTelemetry
  {
    const std::scoped_lock lock(mutex_);
    return telemetry_;
  }

  //! To be called once in a frame, when the GPU has finished the last frame
  //! that had this slot.
  auto OnBeginFrame(const frame::Slot slot) noexcept -> void
  {
    CHECK_LT_F(slot, frame::kMaxSlot, "Frame slot out of bounds");
    const std::scoped_lock lock(mutex_);
    current_slot_ = slot.get();
    auto& done = waiting_[current_slot_];
    if (done.count == 0U) {
      return;
    }
    slots_[done.last].link = first_free_;
    first_free_ = done.first;
    free_count_ += done.count;
    telemetry_.reclaimed_count += done.count;
    telemetry_.pending_count -= done.count;
    done = {};
  }

private:
  friend struct IndexPoolTestAccess;

  //! Two values of a link that are no index.
  static constexpr auto kEndOfList = std::numeric_limits<std::uint32_t>::max();
  static constexpr auto kLives = kEndOfList - 1U;
  static constexpr auto kMaxIndexCount = std::size_t { kLives };
  static constexpr auto kLastGeneration
    = std::numeric_limits<std::uint32_t>::max();

  struct Slot {
    //! Of the life that the index has, or will have next.
    std::uint32_t generation { 1U };
    //! `kLives`, or the next index in the list where this one is.
    std::uint32_t link { kEndOfList };
  };

  //! The indices that wait until a frame slot begins anew.
  struct WaitingList {
    std::uint32_t first { kEndOfList };
    std::uint32_t last { kEndOfList };
    std::size_t count { 0U };
  };

  enum class LifeEnd : std::uint8_t {
    kRefused, //!< The handle was not current.
    kReusable,
    kExhausted, //!< It was the last life that this index can have.
  };

  static auto IndexValue(const Handle& handle) noexcept -> std::uint32_t
  {
    return static_cast<std::uint32_t>(detail::GetIndexValue(handle.index));
  }

  [[nodiscard]] auto IsCurrent(const Handle& handle) const noexcept -> bool
  {
    const auto index = detail::GetIndexValue(handle.index);
    return index < slots_.size() && slots_[index].link == kLives
      && slots_[index].generation == handle.generation.get();
  }

  //! Makes room, so that `StartLife` never has to.
  auto ReserveNewSlots(const std::size_t count) -> void
  {
    if (count > kMaxIndexCount - slots_.size()) {
      throw std::length_error("No index is left in the pool");
    }
    const auto needed = slots_.size() + count;
    if (needed > slots_.capacity()) {
      slots_.reserve((std::max)(needed, slots_.capacity() * 2U));
    }
  }

  auto StartLife() noexcept -> Handle
  {
    auto index = first_free_;
    if (index == kEndOfList) {
      index = static_cast<std::uint32_t>(slots_.size());
      slots_.emplace_back();
    } else {
      first_free_ = slots_[index].link;
      --free_count_;
    }
    slots_[index].link = kLives;
    ++telemetry_.allocate_calls;
    return {
      .index = static_cast<IndexType>(index),
      .generation = bindless::Generation { slots_[index].generation },
    };
  }

  //! Leaves the slot in no list.
  auto EndLife(const Handle& handle) noexcept -> LifeEnd
  {
    ++telemetry_.release_calls;
    if (!IsCurrent(handle)) {
      ++(IsLastLife(handle) ? telemetry_.duplicate_reject_count
                            : telemetry_.stale_reject_count);
      return LifeEnd::kRefused;
    }
    auto& slot = slots_[IndexValue(handle)];
    slot.link = kEndOfList;
    if (slot.generation == kLastGeneration) {
      ++telemetry_.exhausted_slots;
      return LifeEnd::kExhausted;
    }
    ++slot.generation;
    return LifeEnd::kReusable;
  }

  //! Whether nobody had the index after `handle`, which was released already.
  [[nodiscard]] auto IsLastLife(const Handle& handle) const noexcept -> bool
  {
    const auto index = detail::GetIndexValue(handle.index);
    if (index >= slots_.size() || slots_[index].link == kLives) {
      return false;
    }
    const auto u_generation = handle.generation.get();
    return u_generation == kLastGeneration
      ? slots_[index].generation == kLastGeneration
      : slots_[index].generation == u_generation + 1U;
  }

  auto AppendToWaiting(const std::uint32_t index) noexcept -> void
  {
    auto& list = waiting_[current_slot_];
    if (list.count == 0U) {
      list.first = index;
    } else {
      slots_[list.last].link = index;
    }
    list.last = index;
    ++list.count;
    ++telemetry_.pending_count;
  }

  mutable std::mutex mutex_;
  std::vector<Slot> slots_;
  std::uint32_t first_free_ { kEndOfList };
  std::size_t free_count_ { 0U };
  std::array<WaitingList, frame::kFramesInFlight.get()> waiting_;
  std::size_t current_slot_ { 0U };
  IndexReuseTelemetry telemetry_;
};

} // namespace oxygen::nexus
