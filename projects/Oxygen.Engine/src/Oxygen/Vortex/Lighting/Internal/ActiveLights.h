//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Passes/CompactList.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::lighting::internal {

//! A place in the list of active lights.
using ActiveLightSlot
  = NamedType<std::uint32_t, struct ActiveLightSlotTag, Comparable>;

//! The lights of a scene that shine now. Each view sorts them into its grid.
/*!
 To switch one on or off changes one entry, however many there are. The order
 says nothing.
*/
class ActiveLights {
public:
  using List = CompactList<LocalLightIndex, ActiveLightSlot>;

  OXGN_VRTX_API explicit ActiveLights(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~ActiveLights();

  OXYGEN_MAKE_NON_COPYABLE(ActiveLights)
  OXYGEN_MAKE_NON_MOVABLE(ActiveLights)

  //! Does nothing when it is so already.
  OXGN_VRTX_API auto Set(LocalLightIndex light, bool is_active) -> void;

  [[nodiscard]] auto All() const noexcept -> std::span<const LocalLightIndex>
  {
    return list_.Entries();
  }
  [[nodiscard]] auto OnGpu() const noexcept -> const List::Buffer&
  {
    return on_gpu_;
  }

  //! Adds a batch with the entries that the GPU does not have yet, if any.
  /*!
   \return False when there is no memory for them.
  */
  [[nodiscard]] auto AddBatches(
    RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
  {
    return list_.AddBatches(on_gpu_, row_write_pass, batches);
  }
  //! Entries of the last `AddBatches`.
  [[nodiscard]] auto UnsentCount() const noexcept -> std::size_t
  {
    return list_.UnsentCount();
  }
  //! The GPU has all entries now.
  auto OnSent() noexcept -> void { list_.OnSent(); }

private:
  static constexpr auto kNoSlot = ActiveLightSlot { ~0U };

  List list_;
  std::vector<ActiveLightSlot> slots_; //!< At the `LocalLightIndex`.
  List::Buffer on_gpu_;
};

} // namespace oxygen::vortex::lighting::internal
