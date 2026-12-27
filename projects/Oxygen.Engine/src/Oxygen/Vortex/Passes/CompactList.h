//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>

namespace oxygen::vortex {

//! A list of indices without gaps, that the GPU has too.
/*!
 Its order says nothing. To add an entry or to take one out changes one entry on
 the GPU, however many there are.
*/
template <typename Index, typename Slot> class CompactList {
public:
  using Buffer = upload::PersistentStructuredBuffer<Index, Slot>;

  [[nodiscard]] auto Entries() const noexcept -> std::span<const Index>
  {
    return entries_;
  }

  //! \return Where it is now.
  auto Add(const Index entry) -> Slot
  {
    const auto slot = Slot { static_cast<std::uint32_t>(entries_.size()) };
    entries_.push_back(entry);
    unsent_.push_back(slot);
    return slot;
  }

  //! Takes out the entry at `slot`. The last one comes in its place.
  /*!
   \return The entry that is there now. None when it was the last one itself.
  */
  auto Remove(const Slot slot) -> std::optional<Index>
  {
    const auto last = entries_.back();
    entries_.pop_back();
    if (slot.get() == entries_.size()) {
      return std::nullopt;
    }
    entries_.at(slot.get()) = last;
    unsent_.push_back(slot);
    return last;
  }

  //! Adds a batch with the entries that the GPU does not have yet, if any.
  /*!
   \return False when there is no memory for them.
  */
  [[nodiscard]] auto AddBatches(Buffer& on_gpu, RowWritePass& row_write_pass,
    std::vector<RowBatch>& batches) -> bool
  {
    std::ranges::sort(unsent_);
    const auto repeated = std::ranges::unique(unsent_);
    unsent_.erase(repeated.begin(), repeated.end());
    std::erase_if(unsent_, [this](const Slot slot) -> bool {
      return slot.get() >= entries_.size();
    });
    if (unsent_.empty()) {
      return true;
    }
    const auto batch = row_write_pass.MakeBatch(on_gpu, unsent_,
      [this](const Slot slot) -> Index { return entries_.at(slot.get()); });
    if (!batch) {
      return false;
    }
    batches.push_back(*batch);
    return true;
  }

  //! Entries of the last `AddBatches`.
  [[nodiscard]] auto UnsentCount() const noexcept -> std::size_t
  {
    return unsent_.size();
  }
  //! The GPU has all entries now.
  auto OnSent() noexcept -> void { unsent_.clear(); }

private:
  std::vector<Index> entries_;
  //! Some more than once, and some behind the end.
  std::vector<Slot> unsent_;
};

} // namespace oxygen::vortex
