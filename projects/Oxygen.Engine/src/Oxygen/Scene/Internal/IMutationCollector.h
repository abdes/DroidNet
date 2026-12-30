//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Scene/Internal/MutationTypes.h>

namespace oxygen::scene::internal {

class IMutationCollector {
public:
  IMutationCollector() = default;
  virtual ~IMutationCollector() = default;

  OXYGEN_MAKE_NON_COPYABLE(IMutationCollector)
  OXYGEN_MAKE_NON_MOVABLE(IMutationCollector)

  virtual auto SetEnabled(bool enabled) -> void = 0;
  [[nodiscard]] virtual auto IsEnabled() const noexcept -> bool = 0;
  [[nodiscard]] virtual auto NextSequence() const noexcept -> uint64_t = 0;
  virtual auto ClearMutations() -> void = 0;

  virtual auto CollectScriptSlotActivated(
    const NodeHandle& node_handle, RuntimeScriptSlotId slot_id) -> void = 0;
  virtual auto CollectScriptSlotChanged(
    const NodeHandle& node_handle, RuntimeScriptSlotId slot_id) -> void = 0;
  virtual auto CollectScriptSlotDeactivated(
    const NodeHandle& node_handle, RuntimeScriptSlotId slot_id) -> void = 0;

  virtual auto CollectLightChanged(const NodeHandle& node_handle) -> void = 0;
  //! @param writer Who did it, when it need not be told; may be null.
  virtual auto CollectTransformChanged(const NodeHandle& node_handle,
    observer_ptr<const ISceneObserver> writer) -> void = 0;
  virtual auto CollectTeleported(const NodeHandle& node_handle) -> void = 0;
  virtual auto CollectParentChanged(const NodeHandle& node_handle) -> void = 0;
  virtual auto CollectNodeDestroyed(const NodeHandle& node_handle) -> void = 0;

  virtual auto DrainMutations() -> std::vector<MutationRecord> = 0;
};

} // namespace oxygen::scene::internal
