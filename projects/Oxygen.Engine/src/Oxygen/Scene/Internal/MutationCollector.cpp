//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include <Oxygen/Scene/Internal/IMutationCollector.h>
#include <Oxygen/Scene/Internal/MutationCollector.h>
#include <Oxygen/Scene/Internal/MutationTypes.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RuntimeScriptSlotId.h>

namespace oxygen::scene::internal {

namespace {

  class MutationCollector final : public IMutationCollector {
  public:
    auto SetEnabled(const bool enabled) -> void override { enabled_ = enabled; }

    [[nodiscard]] auto IsEnabled() const noexcept -> bool override
    {
      return enabled_;
    }

    [[nodiscard]] auto NextSequence() const noexcept -> uint64_t override
    {
      return next_sequence_;
    }

    auto ClearMutations() -> void override { mutations_.clear(); }

    auto CollectScriptSlotActivated(const NodeHandle& node_handle,
      const RuntimeScriptSlotId slot_id) -> void override
    {
      if (!enabled_) {
        return;
      }
      mutations_.push_back(MutationRecord {
        .sequence = next_sequence_++,
        .payload = ScriptSlotMutation {
          .type = ScriptSlotMutationType::kActivated,
          .node_handle = node_handle,
          .slot_id = slot_id,
        },
      });
    }

    auto CollectScriptSlotChanged(const NodeHandle& node_handle,
      const RuntimeScriptSlotId slot_id) -> void override
    {
      if (!enabled_) {
        return;
      }
      mutations_.push_back(MutationRecord {
        .sequence = next_sequence_++,
        .payload = ScriptSlotMutation {
          .type = ScriptSlotMutationType::kChanged,
          .node_handle = node_handle,
          .slot_id = slot_id,
        },
      });
    }

    auto CollectScriptSlotDeactivated(const NodeHandle& node_handle,
      const RuntimeScriptSlotId slot_id) -> void override
    {
      if (!enabled_) {
        return;
      }
      mutations_.push_back(MutationRecord {
        .sequence = next_sequence_++,
        .payload = ScriptSlotMutation {
          .type = ScriptSlotMutationType::kDeactivated,
          .node_handle = node_handle,
          .slot_id = slot_id,
        },
      });
    }

    auto CollectLightChanged(const NodeHandle& node_handle) -> void override
    {
      if (!enabled_) {
        return;
      }
      mutations_.push_back(MutationRecord {
        .sequence = next_sequence_++,
        .payload = LightMutation { .type = LightMutationType::kChanged,
          .node_handle = node_handle, },
      });
    }

    auto CollectTransformChanged(const NodeHandle& node_handle,
      const observer_ptr<const ISceneObserver> writer) -> void override
    {
      if (!enabled_) {
        return;
      }
      mutations_.push_back(MutationRecord {
        .sequence = next_sequence_++,
        .payload = TransformMutation { .type = TransformMutationType::kChanged,
          .node_handle = node_handle, .writer = writer, },
      });
    }

    auto CollectTeleported(const NodeHandle& node_handle) -> void override
    {
      if (!enabled_) {
        return;
      }
      mutations_.push_back(MutationRecord {
        .sequence = next_sequence_++,
        .payload = TransformMutation { .type = TransformMutationType::kTeleported,
          .node_handle = node_handle, },
      });
    }

    auto CollectParentChanged(const NodeHandle& node_handle) -> void override
    {
      if (!enabled_) {
        return;
      }
      mutations_.push_back(MutationRecord {
        .sequence = next_sequence_++,
        .payload = ParentMutation { .type = ParentMutationType::kChanged,
          .node_handle = node_handle, },
      });
    }

    auto CollectNodeDestroyed(const NodeHandle& node_handle) -> void override
    {
      if (!enabled_) {
        return;
      }
      mutations_.push_back(MutationRecord {
        .sequence = next_sequence_++,
        .payload
        = NodeDestroyedMutation { .type = NodeDestroyedMutationType::kDestroyed,
          .node_handle = node_handle, },
      });
    }

    auto DrainMutations() -> std::vector<MutationRecord> override
    {
      auto out = std::move(mutations_);
      mutations_.clear();
      return out;
    }

  private:
    bool enabled_ { true };
    uint64_t next_sequence_ { 0 };
    std::vector<MutationRecord> mutations_;
  };

} // namespace

auto CreateMutationCollector() -> std::unique_ptr<IMutationCollector>
{
  return std::make_unique<MutationCollector>();
}

} // namespace oxygen::scene::internal
