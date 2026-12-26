//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scene/Internal/MutationTypes.h>
#include <Oxygen/Scene/Scene.h>

namespace oxygen::scene::internal {

class IMutationCollector;

class IScriptSlotMutationProcessor {
public:
  IScriptSlotMutationProcessor() = default;
  virtual ~IScriptSlotMutationProcessor() = default;

  OXYGEN_MAKE_NON_COPYABLE(IScriptSlotMutationProcessor)
  OXYGEN_MAKE_NON_MOVABLE(IScriptSlotMutationProcessor)

  using ResolveScriptSlotFn
    = std::function<observer_ptr<const ScriptingComponent::Slot>(
      const NodeHandle& node_handle, RuntimeScriptSlotId slot_id)>;
  using NotifyObserversFn = std::function<void(SceneMutationMask mutation_type,
    const NodeHandle& node_handle, RuntimeScriptSlotId slot_id,
    observer_ptr<const ScriptingComponent::Slot> slot)>;

  virtual auto Process(const ScriptSlotMutation& mutation,
    const ResolveScriptSlotFn& resolve_slot,
    const NotifyObserversFn& notify_observers) -> void = 0;
};

[[nodiscard]] auto CreateScriptSlotMutationProcessor()
  -> std::unique_ptr<IScriptSlotMutationProcessor>;

} // namespace oxygen::scene::internal
