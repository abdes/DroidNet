//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <type_traits>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/SceneFlags.h>
#include <Oxygen/Scene/Types/Flags.h>

namespace oxygen::scene::detail {

class NodeData final : public Component {
  OXYGEN_COMPONENT(NodeData)
public:
  using Flags = SceneFlags<SceneNodeFlags>;
  static_assert(std::is_trivially_copyable_v<Flags>);
  //! What the scene notes when it comes to a node or goes from it.
  using Change = FlagsChange;

  explicit NodeData(const Flags& flags)
    : flags_(flags)
  {
  }

  ~NodeData() override = default;

  NodeData(const NodeData&) = default;
  // To assign would change it without the scene knowing.
  auto operator=(const NodeData&) -> NodeData& = delete;
  auto operator=(NodeData&&) -> NodeData& = delete;

  //! Move constructor.
  /*!
   Although, classes in the class hierarchy may be well written, and do not
   touch the fields of the derived classes, we opt for a safer move that
   silences warnings with minimum risks and (theoretically) no performance
   impact. The lambda helper functions will safely move and rest the \p other
   fields, and ensure that it is left in a well-defined state. Compilers will
   optimize out the boilerplate and it won't make a difference in release
   builds, but the code is much more reliable this way.
  */
  NodeData(NodeData&& other) noexcept
    : Component(std::move(other))
    , flags_(
        [](auto& src) { return std::exchange(src.flags_, kMovedFlags); }(other))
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

  //! Takes the inherited flags from the parent again, with the next update.
  // NOLINTNEXTLINE(*-convert-member-functions-to-static)
  auto InheritAnew(WriteKey /*key*/) noexcept -> WriteResult<FlagsChange>
  {
    return WriteResult<FlagsChange>::Changed();
  }

  //! For the update of the scene, which works out what the flags come to.
  auto EffectiveFlags(WriteKey /*key*/) noexcept -> Flags& { return flags_; }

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
};

} // namespace oxygen::scene::detail
