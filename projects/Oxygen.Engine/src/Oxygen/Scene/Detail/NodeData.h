//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <bitset>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/SceneFlags.h>
#include <Oxygen/Scene/Types/Flags.h>

namespace oxygen::scene::detail {

//! The flags whose value came out differently.
class DifferentFlags {
public:
  auto Add(const SceneNodeFlags flag) noexcept -> void
  {
    flags_.set(static_cast<std::size_t>(flag));
  }
  [[nodiscard]] auto HasAny() const noexcept -> bool { return flags_.any(); }
  template <typename... Flags>
  [[nodiscard]] auto HasAnyOf(const Flags... flags) const noexcept -> bool
  {
    return (flags_[static_cast<std::size_t>(flags)] || ...);
  }

private:
  std::bitset<static_cast<std::size_t>(SceneNodeFlags::kCount)> flags_;
};

class NodeData final : public Component {
  OXYGEN_COMPONENT(NodeData)
public:
  using Flags = SceneFlags<SceneNodeFlags>;
  static_assert(std::is_trivially_copyable_v<Flags>);
  //! What the scene notes when it comes to a node or goes from it.
  using Change = FlagsChange;

  explicit NodeData(const Flags& flags)
    : flags_(flags)
    , flags_of_last_update_(flags)
  {
  }

  ~NodeData() override = default;

  NodeData(const NodeData&) = default;
  // To assign would change it without the scene knowing.
  auto operator=(const NodeData&) -> NodeData& = delete;
  auto operator=(NodeData&&) -> NodeData& = delete;

  //! Leaves \p other with flags that say nothing.
  NodeData(NodeData&& other) noexcept
    : Component(std::move(static_cast<Component&>(other)))
    , flags_(std::exchange(other.flags_, kMovedFlags))
    , flags_of_last_update_(other.flags_of_last_update_)
  {
  }

  [[nodiscard]] auto GetFlags() const noexcept -> const Flags&
  {
    return flags_;
  }

  //! Gives the node its own value, whatever the parent has.
  auto SetLocalValue(WriteKey /*key*/, const SceneNodeFlags flag,
    const bool value) noexcept -> WriteResult<FlagsChange>
  {
    const bool next = flags_.IsDirty(flag) ? flags_.GetPendingValue(flag)
                                           : flags_.GetEffectiveValue(flag);
    if (!flags_.IsInherited(flag) && next == value) {
      return WriteResult<FlagsChange>::Same();
    }
    flags_.SetLocalValue(flag, value);
    return WriteResult<FlagsChange>::Changed();
  }

  //! Makes the flag follow the parent, or no longer.
  auto SetInherited(WriteKey /*key*/, const SceneNodeFlags flag,
    const bool inherited) noexcept -> WriteResult<FlagsChange>
  {
    if (flags_.IsInherited(flag) == inherited) {
      return WriteResult<FlagsChange>::Same();
    }
    flags_.SetInherited(flag, inherited);
    return WriteResult<FlagsChange>::Changed();
  }

  auto Replace(WriteKey /*key*/, const Flags& flags) noexcept
    -> WriteResult<FlagsChange>
  {
    if (flags == flags_) {
      return WriteResult<FlagsChange>::Same();
    }
    flags_ = flags;
    return WriteResult<FlagsChange>::Changed();
  }

  //! For the update of the scene, which works out what is inherited.
  auto EffectiveFlags(WriteKey /*key*/) noexcept -> Flags& { return flags_; }

  //! Makes the flags that wait effective, and says which are others than after
  //! the last update.
  auto ApplyPending(WriteKey /*key*/) noexcept -> DifferentFlags
  {
    for (const auto flag : flags_.dirty_flags()) {
      flags_.ProcessDirtyFlag(flag);
    }
    auto different = DifferentFlags {};
    for (const auto& [flag, value] : flags_) {
      if (value.GetEffectiveValue()
        != flags_of_last_update_.GetEffectiveValue(flag)) {
        different.Add(flag);
      }
    }
    flags_of_last_update_ = flags_;
    return different;
  }

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<NodeData>(this->flags_);
  }

private:
  static constexpr auto kMovedFlags = Flags {}.SetInheritedAll(false).SetFlag(
    SceneNodeFlags::kVisible, SceneFlag {}.SetEffectiveValueBit(false));

  Flags flags_;
  Flags flags_of_last_update_;
};

} // namespace oxygen::scene::detail
