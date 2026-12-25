//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <concepts>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scene/Internal/IMutationCollector.h>
#include <Oxygen/Scene/Internal/MutationDispatcher.h>
#include <Oxygen/Scene/Internal/MutationTraits.h>
#include <Oxygen/Scene/Internal/MutationTypes.h>
#include <Oxygen/Scene/Internal/ScriptSlotMutationProcessor.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RuntimeScriptSlotId.h>

namespace oxygen::scene::internal {

namespace {
  template <typename> inline constexpr bool kAlwaysFalse = false;

  static_assert(std::variant_size_v<MutationPayload> == 6,
    "MutationPayload changed: update MutationDispatcher visitor and tests.");

  template <SceneMutation MutationT> struct CoalescedState final {
    using KeyType = typename MutationTraits<MutationT>::KeyType;

    struct Entry {
      MutationT mutation {};
      uint64_t sequence { 0 };
    };
    std::unordered_map<KeyType, Entry> by_key {};
    std::vector<KeyType> first_seen_order {};
  };

  class MutationDispatcher final : public IMutationDispatcher {
  public:
    explicit MutationDispatcher(
      observer_ptr<IScriptSlotMutationProcessor> script_slot_processor)
      : script_slot_processor_(script_slot_processor)
    {
    }

    auto Dispatch(IMutationCollector& mutation_collector,
      const DispatchContext& context) -> void override
    {
      ++counters_.sync_calls;

      auto mutations = mutation_collector.DrainMutations();
      if (mutations.empty()) {
        return;
      }

      ++counters_.frames_with_mutations;
      counters_.drained_records += mutations.size();

      for (const auto& record : mutations) {
        std::visit(
          [this, &context, &record](const auto& mutation) {
            using MutationT = std::decay_t<decltype(mutation)>;
            if constexpr (std::same_as<MutationT, ScriptSlotMutation>) {
              HandleScriptMutation(mutation, record.sequence, context);
            } else if constexpr (std::same_as<MutationT, LightMutation>) {
              HandleLightMutation(mutation, record.sequence);
            } else if constexpr (std::same_as<MutationT, CameraMutation>) {
              HandleCameraMutation(mutation, record.sequence);
            } else if constexpr (std::same_as<MutationT, TransformMutation>) {
              HandleTransformMutation(mutation, record.sequence);
            } else if constexpr (std::same_as<MutationT, ParentMutation>) {
              HandleParentMutation(mutation, record.sequence);
            } else if constexpr (std::same_as<MutationT,
                                   NodeDestroyedMutation>) {
              HandleNodeDestroyedMutation(mutation, record.sequence, context);
            } else {
              static_assert(kAlwaysFalse<MutationT>,
                "Unhandled MutationPayload alternative in dispatcher.");
            }
          },
          record.payload);
      }

      FlushCoalesced(context);
    }

    [[nodiscard]] auto GetCounters() const noexcept -> Counters override
    {
      return counters_;
    }

  private:
    auto HandleScriptMutation(const ScriptSlotMutation& mutation,
      const uint64_t sequence, const DispatchContext& context) -> void
    {
      DCHECK_NOTNULL_F(script_slot_processor_.get());
      ++counters_.script_records_dispatched;
      script_slot_processor_->Process(mutation, context.resolve_script_slot,
        [&context, sequence](const SceneMutationMask type,
          const NodeHandle& node, const RuntimeScriptSlotId slot_id,
          const ScriptingComponent::Slot* slot) {
          if (context.notify_script_observers) {
            context.notify_script_observers(
              type, node, slot_id, slot, sequence);
          }
        });
    }

    auto HandleLightMutation(
      const LightMutation& mutation, const uint64_t sequence) -> void
    {
      ++counters_.light_records_coalesced_in;
      CoalesceMutation(mutation, sequence);
    }

    auto HandleCameraMutation(
      const CameraMutation& mutation, const uint64_t sequence) -> void
    {
      ++counters_.camera_records_coalesced_in;
      CoalesceMutation(mutation, sequence);
    }

    auto HandleTransformMutation(
      const TransformMutation& mutation, const uint64_t sequence) -> void
    {
      ++counters_.transform_records_coalesced_in;
      CoalesceMutation(mutation, sequence);
    }

    auto HandleParentMutation(
      const ParentMutation& mutation, const uint64_t sequence) -> void
    {
      ++counters_.parent_records_coalesced_in;
      CoalesceMutation(mutation, sequence);
    }

    auto HandleNodeDestroyedMutation(const NodeDestroyedMutation& mutation,
      const uint64_t sequence, const DispatchContext& context) -> void
    {
      ++counters_.node_destroyed_records_dispatched;
      if (context.notify_node_destroyed_mutation) {
        context.notify_node_destroyed_mutation(mutation, sequence);
      }
    }

    template <SceneMutation MutationT>
      requires MutationTraits<MutationT>::kCoalescible
    auto CoalesceMutation(const MutationT& mutation, const uint64_t sequence)
      -> void
    {
      auto& state = Coalesced<MutationT>();
      const auto key = MutationTraits<MutationT>::Key(mutation);
      const auto [it, inserted]
        = state.by_key.try_emplace(key, mutation, sequence);
      if (!inserted) {
        MutationTraits<MutationT>::Merge(it->second.mutation, mutation);
        it->second.sequence = sequence;
        return;
      }
      state.first_seen_order.push_back(key);
    }

    template <SceneMutation MutationT>
      requires MutationTraits<MutationT>::kCoalescible
    [[nodiscard]] auto Coalesced() -> CoalescedState<MutationT>&
    {
      if constexpr (std::same_as<MutationT, LightMutation>) {
        return coalesced_light_;
      } else if constexpr (std::same_as<MutationT, CameraMutation>) {
        return coalesced_camera_;
      } else if constexpr (std::same_as<MutationT, ParentMutation>) {
        return coalesced_parent_;
      } else {
        static_assert(std::same_as<MutationT, TransformMutation>);
        return coalesced_transform_;
      }
    }

    auto FlushParentMutations(const DispatchContext& context) -> void
    {
      for (const auto& key : coalesced_parent_.first_seen_order) {
        const auto it = coalesced_parent_.by_key.find(key);
        DCHECK_F(it != coalesced_parent_.by_key.end());
        ++counters_.parent_records_dispatched;
        if (context.notify_parent_mutation) {
          context.notify_parent_mutation(
            it->second.mutation, it->second.sequence);
        }
      }
      coalesced_parent_.by_key.clear();
      coalesced_parent_.first_seen_order.clear();
    }

    auto FlushTransformMutations(const DispatchContext& context) -> void
    {
      for (const auto& key : coalesced_transform_.first_seen_order) {
        const auto it = coalesced_transform_.by_key.find(key);
        DCHECK_F(it != coalesced_transform_.by_key.end());
        ++counters_.transform_records_dispatched;
        if (context.notify_transform_mutation) {
          context.notify_transform_mutation(
            it->second.mutation, it->second.sequence);
        }
      }
      coalesced_transform_.by_key.clear();
      coalesced_transform_.first_seen_order.clear();
    }

    auto FlushLightMutations(const DispatchContext& context) -> void
    {
      for (const auto& key : coalesced_light_.first_seen_order) {
        const auto it = coalesced_light_.by_key.find(key);
        DCHECK_F(it != coalesced_light_.by_key.end());
        ++counters_.light_records_dispatched;
        if (context.notify_light_mutation) {
          context.notify_light_mutation(
            it->second.mutation, it->second.sequence);
        }
      }
      coalesced_light_.by_key.clear();
      coalesced_light_.first_seen_order.clear();
    }

    auto FlushCameraMutations(const DispatchContext& context) -> void
    {
      for (const auto& key : coalesced_camera_.first_seen_order) {
        const auto it = coalesced_camera_.by_key.find(key);
        DCHECK_F(it != coalesced_camera_.by_key.end());
        ++counters_.camera_records_dispatched;
        if (context.notify_camera_mutation) {
          context.notify_camera_mutation(
            it->second.mutation, it->second.sequence);
        }
      }
      coalesced_camera_.by_key.clear();
      coalesced_camera_.first_seen_order.clear();
    }

    auto FlushCoalesced(const DispatchContext& context) -> void
    {
      FlushParentMutations(context);
      FlushTransformMutations(context);
      FlushLightMutations(context);
      FlushCameraMutations(context);
    }

    observer_ptr<IScriptSlotMutationProcessor> script_slot_processor_;
    CoalescedState<ParentMutation> coalesced_parent_ {};
    CoalescedState<LightMutation> coalesced_light_ {};
    CoalescedState<CameraMutation> coalesced_camera_ {};
    CoalescedState<TransformMutation> coalesced_transform_ {};
    Counters counters_ {};
  };

} // namespace

auto CreateMutationDispatcher(
  observer_ptr<IScriptSlotMutationProcessor> script_slot_processor)
  -> std::unique_ptr<IMutationDispatcher>
{
  DCHECK_NOTNULL_F(script_slot_processor.get());
  return std::make_unique<MutationDispatcher>(script_slot_processor);
}

} // namespace oxygen::scene::internal
