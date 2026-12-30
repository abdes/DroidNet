//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scene/Internal/MutationTypes.h>

namespace oxygen::scene::internal {

template <SceneMutation T> struct MutationTraits;

template <> struct MutationTraits<ScriptSlotMutation> {
  static constexpr bool kCoalescible = false;
};

template <> struct MutationTraits<LightMutation> {
  static constexpr bool kCoalescible = true;
  using KeyType = NodeHandle;

  [[nodiscard]] static auto Key(const LightMutation& mutation) -> KeyType
  {
    return mutation.node_handle;
  }

  static auto Merge(LightMutation& existing, const LightMutation& next) -> void
  {
    existing = next;
  }
};

template <> struct MutationTraits<TransformMutation> {
  // Transform notifications are coalesced by node per sync.
  static constexpr bool kCoalescible = true;
  using KeyType = NodeHandle;

  [[nodiscard]] static auto Key(const TransformMutation& mutation) -> KeyType
  {
    return mutation.node_handle;
  }

  //! What was moved before a teleport does not count any more, and what is
  //! moved after it belongs to the new start. When two have moved the node,
  //! both are told.
  static auto Merge(TransformMutation& existing, const TransformMutation& next)
    -> void
  {
    if (next.type == TransformMutationType::kTeleported) {
      existing.type = TransformMutationType::kTeleported;
    }
    if (existing.writer != next.writer) {
      existing.writer = nullptr;
    }
  }
};

template <> struct MutationTraits<ParentMutation> {
  static constexpr bool kCoalescible = true;
  using KeyType = NodeHandle;

  [[nodiscard]] static auto Key(const ParentMutation& mutation) -> KeyType
  {
    return mutation.node_handle;
  }

  static auto Merge(ParentMutation& existing, const ParentMutation& next)
    -> void
  {
    existing = next;
  }
};

template <> struct MutationTraits<NodeDestroyedMutation> {
  // Destruction notifications are not coalesced; each record is significant.
  static constexpr bool kCoalescible = false;
};

} // namespace oxygen::scene::internal
