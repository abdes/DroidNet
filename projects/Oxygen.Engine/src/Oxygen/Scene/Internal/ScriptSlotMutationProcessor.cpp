//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scene/Internal/MutationTypes.h>
#include <Oxygen/Scene/Internal/ScriptSlotMutationProcessor.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>

namespace oxygen::scene::internal {

namespace {

  [[nodiscard]] auto IsScriptSlotActive(const ScriptingComponent::Slot& slot)
    -> bool
  {
    return slot.State() == ScriptingComponent::Slot::CompileState::kReady
      && !slot.IsDisabled() && slot.Executable() != nullptr;
  }

  class ScriptSlotMutationProcessor final
    : public IScriptSlotMutationProcessor {
  public:
    auto Process(const ScriptSlotMutation& mutation,
      const ResolveScriptSlotFn& resolve_slot,
      const NotifyObserversFn& notify_observers) -> void override
    {
      const auto notify
        = [&](const SceneMutationMask event,
            const observer_ptr<const ScriptingComponent::Slot> slot) -> void {
        notify_observers(event, mutation.node_handle, mutation.slot_id, slot);
      };
      if (mutation.type == ScriptSlotMutationType::kDeactivated) {
        // Observers hear of it even when they were never told that the slot
        // was active: one that began to observe later has read that from the
        // scene, and must learn that it is over.
        notify(SceneMutationMask::kScriptSlotDeactivated, nullptr);
        return;
      }
      const auto slot = resolve_slot(mutation.node_handle, mutation.slot_id);
      if (slot == nullptr || !IsScriptSlotActive(*slot)) {
        // It has stopped since. Its deactivation follows in this drain.
        return;
      }
      notify(mutation.type == ScriptSlotMutationType::kActivated
          ? SceneMutationMask::kScriptSlotActivated
          : SceneMutationMask::kScriptSlotChanged,
        slot);
    }
  };

} // namespace

auto CreateScriptSlotMutationProcessor()
  -> std::unique_ptr<IScriptSlotMutationProcessor>
{
  return std::make_unique<ScriptSlotMutationProcessor>();
}

} // namespace oxygen::scene::internal
