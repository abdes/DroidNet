//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Uuid.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Core/Scripting/ScriptExecutable.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RuntimeScriptSlotId.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {
namespace internal {
  class IMutationCollector;
}

//! Scene component managing script slots and their runtime state.
/*!
  The `ScriptingComponent` allows multiple scripts to be attached to a single
  scene node. Each script is managed in a "slot", which contains the
  reference to the `ScriptAsset` and any runtime parameter overrides.
*/
class ScriptingComponent final : public Component {
  OXYGEN_COMPONENT(ScriptingComponent)

public:
  //! Represents a single script attachment slot.
  /*!
   A copy of a slot shares its values: it reads the present ones as long as the
   slot is on its node, and the last ones after that.
  */
  class Slot {
  public:
    enum class CompileState : uint8_t {
      kPendingCompilation = 0,
      kReady = 1,
      kCompilationFailed = 2,
    };

    struct Diagnostic {
      std::string message;
    };

    struct ParameterEntry {
      std::string_view key;
      std::reference_wrapper<const data::ScriptParam> value;
    };

    //! A value that the script shows to others.
    struct StateEntry {
      std::string name;
      data::ScriptParam value;
      //! For one that is a node.
      std::optional<NodeHandle> node;

      auto operator==(const StateEntry&) const -> bool = default;
    };

    class EffectiveParametersView
      : public std::ranges::view_interface<EffectiveParametersView> {
    public:
      EffectiveParametersView() = default;
      explicit EffectiveParametersView(const Slot* slot) noexcept
        : slot_(slot)
      {
      }

      class Iterator {
      public:
        using iterator_category = std::input_iterator_tag;
        using value_type = ParameterEntry;
        using difference_type = std::ptrdiff_t;

        Iterator() = default;
        explicit Iterator(const Slot* slot, bool is_end) noexcept
          : slot_(slot)
          , override_it_((slot != nullptr) ? slot->values_->overrides.begin()
                                           : OverrideIterator {})
          , override_end_((slot != nullptr) ? slot->values_->overrides.end()
                                            : OverrideIterator {})
          , in_overrides_(!is_end)
          , at_end_(is_end || slot == nullptr)
        {
          if (!at_end_) {
            AdvanceToVisible();
          }
        }

        auto operator*() const -> ParameterEntry
        {
          if (!in_overrides_ && default_it_) {
            const auto entry = **default_it_;
            return ParameterEntry { .key = entry.key, .value = entry.value };
          }
          return ParameterEntry {
            .key = override_it_->first,
            .value = std::cref(override_it_->second),
          };
        }

        auto operator++() -> Iterator&
        {
          if (at_end_) {
            return *this;
          }

          if (in_overrides_) {
            ++override_it_;
          } else if (default_it_) {
            ++(*default_it_);
          }
          AdvanceToVisible();
          return *this;
        }

        auto operator++(int) -> void { ++(*this); }

        friend auto operator==(
          const Iterator& it, std::default_sentinel_t /*sentinel*/) -> bool
        {
          return it.at_end_;
        }

      private:
        using OverrideIterator = std::vector<
          std::pair<std::string, data::ScriptParam>>::const_iterator;
        using DefaultRange
          = decltype(std::declval<const data::ScriptAsset&>().Parameters());
        using DefaultIterator = std::ranges::iterator_t<DefaultRange>;

        auto AdvanceToVisible() -> void
        {
          if (at_end_) {
            return;
          }

          if (in_overrides_ && override_it_ == override_end_) {
            EnterDefaults();
          }

          if (!in_overrides_) {
            SkipShadowedDefaults();
            if (default_it_ && default_end_ && *default_it_ == *default_end_) {
              at_end_ = true;
            }
          }
        }

        auto EnterDefaults() -> void
        {
          in_overrides_ = false;
          default_range_.reset();
          default_it_.reset();
          default_end_.reset();

          if (slot_ == nullptr || slot_->asset_ == nullptr) {
            at_end_ = true;
            return;
          }

          default_range_.emplace(slot_->asset_->Parameters());
          default_it_.emplace(std::ranges::begin(*default_range_));
          default_end_.emplace(std::ranges::end(*default_range_));
        }

        auto SkipShadowedDefaults() -> void
        {
          while (default_it_ && default_end_ && *default_it_ != *default_end_) {
            const auto entry = **default_it_;
            if (!slot_->HasOverrideParameter(entry.key)) {
              break;
            }
            ++(*default_it_);
          }
        }

        const Slot* slot_ { nullptr };
        OverrideIterator override_it_;
        OverrideIterator override_end_;
        std::optional<DefaultRange> default_range_;
        std::optional<DefaultIterator> default_it_;
        std::optional<DefaultIterator> default_end_;
        bool in_overrides_ { true };
        bool at_end_ { true };
      };

      [[nodiscard]] auto begin() const -> Iterator
      {
        return Iterator(slot_, false);
      }

      [[nodiscard]] auto end() const -> std::default_sentinel_t
      {
        return std::default_sentinel;
      }

    private:
      const Slot* slot_ { nullptr };
    };

    [[nodiscard]] auto Asset() const noexcept
      -> const std::shared_ptr<const data::ScriptAsset>&
    {
      return asset_;
    }

    [[nodiscard]] auto State() const noexcept -> CompileState
    {
      return compile_state_;
    }

    //! Position of this slot's instance among all script instances of a
    //! phase; lower runs earlier.
    [[nodiscard]] auto ExecutionOrder() const noexcept -> int32_t
    {
      return execution_order_;
    }

    [[nodiscard]] auto Diagnostics() const noexcept
      -> std::span<const Diagnostic>
    {
      return diagnostics_;
    }

    //! Names this slot within its component, for as long as it exists.
    [[nodiscard]] auto Id() const noexcept -> RuntimeScriptSlotId
    {
      return slot_id_;
    }

    //! Whether it has no code to run, and `Diagnostics` says why.
    [[nodiscard]] auto HasFailed() const noexcept -> bool
    {
      return compile_state_ == CompileState::kCompilationFailed;
    }

    //! Whether its instance gets hooks and events. One that is switched off
    //! keeps all that it knows, and goes on when it is switched on.
    [[nodiscard]] auto IsEnabled() const noexcept -> bool { return enabled_; }

    [[nodiscard]] auto Executable() const noexcept
      -> const std::shared_ptr<const scripting::ScriptExecutable>&
    {
      return executable_;
    }

    //! Whether its script runs: the code is there, and did not fail.
    [[nodiscard]] auto IsActive() const noexcept -> bool
    {
      return compile_state_ == CompileState::kReady && executable_ != nullptr;
    }

    auto Run() const noexcept -> void
    {
      if (executable_) {
        executable_->Run();
      }
    }

    [[nodiscard]] auto OverrideParameters() const
    {
      return values_->overrides
        | std::views::transform([](const auto& kv) -> auto {
            return ParameterEntry {
              .key = kv.first,
              .value = std::cref(kv.second),
            };
          });
    }

    //! Returns a view of effective parameters (overrides first, then defaults
    //! not shadowed by overrides).
    [[nodiscard]] auto Parameters() const -> EffectiveParametersView
    {
      return EffectiveParametersView(this);
    }

    [[nodiscard]] auto HasOverrideParameter(std::string_view key) const noexcept
      -> bool
    {
      return TryGetOverrideParameter(key).has_value();
    }

    [[nodiscard]] auto TryGetOverrideParameter(
      std::string_view key) const noexcept
      -> std::optional<std::reference_wrapper<const data::ScriptParam>>
    {
      const auto it = std::ranges::find_if(values_->overrides,
        [key](const auto& pair) -> auto { return pair.first == key; });
      if (it == values_->overrides.end()) {
        return std::nullopt;
      }
      return std::cref(it->second);
    }

    [[nodiscard]] auto GetOverrideParameter(std::string_view key) const
      -> const data::ScriptParam&;

    //! The scene node a node parameter refers to, once bound.
    [[nodiscard]] auto TryGetBoundNode(std::string_view key) const noexcept
      -> std::optional<NodeHandle>
    {
      const auto it = std::ranges::find_if(values_->node_bindings,
        [key](const auto& pair) -> bool { return pair.first == key; });
      if (it == values_->node_bindings.end()) {
        return std::nullopt;
      }
      return it->second;
    }

    //! What the script shows of itself. Empty when it has failed.
    [[nodiscard]] auto StateEntries() const noexcept
      -> std::span<const StateEntry>
    {
      return values_->state;
    }

    //! The state of this name, or null. Valid until it is set.
    [[nodiscard]] auto FindState(const std::string_view name) const noexcept
      -> observer_ptr<const StateEntry>
    {
      const auto& state = values_->state;
      const auto it = std::ranges::find(state, name, &StateEntry::name);
      return observer_ptr<const StateEntry> {
        it != state.end() ? std::to_address(it) : nullptr,
      };
    }

  private:
    friend class ScriptingComponent;

    struct Values {
      std::vector<StateEntry> state;
      std::vector<std::pair<std::string, data::ScriptParam>> overrides;
      //! Node parameters resolved to the nodes of the scene they attach to.
      std::vector<std::pair<std::string, NodeHandle>> node_bindings;
    };

    RuntimeScriptSlotId slot_id_ { 0 };
    int32_t execution_order_ { 0 };
    bool enabled_ { true };
    std::shared_ptr<const data::ScriptAsset> asset_;
    std::shared_ptr<Values> values_ { std::make_shared<Values>() };
    CompileState compile_state_ { CompileState::kPendingCompilation };
    std::vector<Diagnostic> diagnostics_;
    std::shared_ptr<const scripting::ScriptExecutable> executable_;
  };

  //! Default constructor.
  OXGN_SCN_API ScriptingComponent() = default;

  //! Virtual destructor.
  OXGN_SCN_API ~ScriptingComponent() override = default;

  //! The slots of a copy have values of their own, and start with the usual
  //! state.
  OXGN_SCN_API ScriptingComponent(const ScriptingComponent& other);
  ScriptingComponent(ScriptingComponent&&) = default;
  // To assign would change it without the scene knowing.
  auto operator=(const ScriptingComponent&) -> ScriptingComponent& = delete;
  auto operator=(ScriptingComponent&&) -> ScriptingComponent& = delete;

  //! What the scene notes when it comes to a node or goes from it. Its slots
  //! are noted one by one.
  using Change = detail::NotNoted;

  //! Runtime-only identity for this component incarnation; never serialized.
  //! Construction/copy/clone creates a new identity; storage moves preserve it.
  [[nodiscard]] auto IncarnationId() const noexcept -> Uuid
  {
    return incarnation_.value;
  }

  //! Adds a new script slot to this component, with the execution order of
  //! its instance (lower runs earlier).
  //! Invalidates previously obtained slot references and spans.
  OXGN_SCN_API auto AddSlot(detail::WriteKey key,
    std::shared_ptr<const data::ScriptAsset> asset, int32_t execution_order = 0)
    -> detail::WriteResult<detail::NotNoted>;

  //! Removes a script slot by reference.
  //! Invalidates previously obtained slot references and spans.
  OXGN_SCN_API auto RemoveSlot(detail::WriteKey key, const Slot& slot)
    -> detail::WriteResult<detail::SlotChange>;

  //! Switches a slot on or off. Its instance stays, also while it is off.
  OXGN_SCN_API auto SetSlotEnabled(detail::WriteKey key, const Slot& slot,
    bool enabled) -> detail::WriteResult<detail::NotNoted>;

  //! Returns the slot with this id, or null when it has been removed. Valid
  //! until a slot is added or removed.
  OXGN_SCN_NDAPI auto TryGetSlot(RuntimeScriptSlotId slot_id) const noexcept
    -> observer_ptr<const Slot>;

  //! Returns a read-only view of active script slots.
  [[nodiscard]] auto Slots() const noexcept -> std::span<const Slot>
  {
    return slots_;
  }

  //! Sets a runtime parameter override for a specific script slot.
  //! The slot reference must come from this component's current Slots() view.
  OXGN_SCN_API auto SetParameter(detail::WriteKey key, const Slot& slot,
    std::string_view name, data::ScriptParam value)
    -> detail::WriteResult<detail::NotNoted>;

  //! Removes a slot's override of a parameter, and its node binding; the
  //! declared default applies again. Refused when there was none.
  OXGN_SCN_API auto RemoveParameter(detail::WriteKey key, const Slot& slot,
    std::string_view name) -> detail::WriteResult<detail::NotNoted>;

  //! Gives a slot a new version of its script asset, such as one whose
  //! declarations were re-read from changed source. Overrides and node
  //! bindings are kept, and the state starts again; the executable is replaced
  //! separately.
  OXGN_SCN_API auto ReplaceSlotAsset(detail::WriteKey key, const Slot& slot,
    std::shared_ptr<const data::ScriptAsset> asset)
    -> detail::WriteResult<detail::NotNoted>;

  //! Changes what the script of a slot shows of itself.
  OXGN_SCN_API auto SetState(detail::WriteKey key, const Slot& slot,
    const Slot::StateEntry& entry) -> detail::WriteResult<detail::NotNoted>;

  //! Gives a slot the state that its script starts with. It has it from the
  //! moment when it is added.
  OXGN_SCN_API auto ResetState(detail::WriteKey key, const Slot& slot)
    -> detail::WriteResult<detail::NotNoted>;

  //! Takes the state of a slot away: its script has failed, and shows nothing.
  OXGN_SCN_API auto EndState(detail::WriteKey key, const Slot& slot)
    -> detail::WriteResult<detail::NotNoted>;

  //! Binds a node parameter of a slot to a scene node. A node parameter
  //! stores a node index of its scene asset; whoever creates the nodes binds
  //! it to the node created for that index.
  OXGN_SCN_API auto BindNodeParameter(detail::WriteKey key, const Slot& slot,
    std::string_view name, NodeHandle node)
    -> detail::WriteResult<detail::NotNoted>;

  //! Re-points the node bindings of a freshly cloned component. A binding whose
  //! target is a key of `clones` follows it to the clone. Any other binding is
  //! kept when the clone stays in the scene of its original
  //! (`same_scene`), and dropped otherwise, so a clone never points into
  //! another scene. Returns the number of bindings dropped.
  OXGN_SCN_API auto RemapNodeBindings(detail::WriteKey key,
    const std::unordered_map<NodeHandle, NodeHandle>& clones, bool same_scene)
    -> size_t;

  //! Tries to get a parameter value, checking overrides first, then falling
  //! back to defaults.
  //! The slot reference must come from this component's current Slots() view.
  OXGN_SCN_NDAPI auto TryGetParameter(
    const Slot& slot, std::string_view name) const
    -> std::optional<std::reference_wrapper<const data::ScriptParam>>;

  //! Gets a parameter value, checking overrides first, then falling back to
  //! defaults.
  //! Throws std::out_of_range when not found.
  OXGN_SCN_NDAPI auto GetParameter(
    const Slot& slot, std::string_view name) const -> const data::ScriptParam&;

  //! Returns effective parameters for the given slot.
  OXGN_SCN_NDAPI auto Parameters(const Slot& slot) const
    -> Slot::EffectiveParametersView;

  //! Marks a slot as ready and installs its executable implementation.
  OXGN_SCN_API auto MarkSlotReady(detail::WriteKey key, const Slot& slot,
    std::shared_ptr<const scripting::ScriptExecutable> executable)
    -> detail::WriteResult<detail::SlotChange>;

  //! Marks a slot as compilation-failed and disables execution.
  //! Failure is recorded only once per slot.
  OXGN_SCN_API auto MarkSlotCompilationFailed(
    detail::WriteKey key, const Slot& slot, std::string diagnostic_message)
    -> detail::WriteResult<detail::SlotChange>;

  //! Indicates that this component supports deep cloning.
  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }

  //! Creates a deep clone of this component.
  OXGN_SCN_NDAPI auto Clone() const -> std::unique_ptr<Component> override;

private:
  struct RuntimeIncarnation {
    Uuid value { Uuid::Generate() };

    RuntimeIncarnation() = default;
    ~RuntimeIncarnation() = default;
    RuntimeIncarnation(const RuntimeIncarnation& /*unused*/) { }
    auto operator=(const RuntimeIncarnation&) -> RuntimeIncarnation& = delete;
    RuntimeIncarnation(RuntimeIncarnation&& other) noexcept
      : value(std::exchange(other.value, Uuid {}))
    {
    }
    auto operator=(RuntimeIncarnation&&) -> RuntimeIncarnation& = delete;
  };

  [[nodiscard]] auto FindSlotById(RuntimeScriptSlotId slot_id) noexcept
    -> std::vector<Slot>::iterator;
  [[nodiscard]] auto FindSlotById(RuntimeScriptSlotId slot_id) const noexcept
    -> std::vector<Slot>::const_iterator;

  std::vector<Slot> slots_;
  uint64_t next_slot_id_ { 1 };
  RuntimeIncarnation incarnation_;
};

} // namespace oxygen::scene
