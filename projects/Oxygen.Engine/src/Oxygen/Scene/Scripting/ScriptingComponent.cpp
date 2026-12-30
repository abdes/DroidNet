//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Core/Scripting/ScriptExecutable.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RuntimeScriptSlotId.h>

namespace oxygen::scene {

namespace {
  using detail::NotNoted;
  using detail::SlotChange;
  using detail::WriteResult;

  auto NoSuchSlot() -> EditError
  {
    return { .field = "slot", .message = "The node has no such script slot" };
  }

  auto HasName(const std::string_view name) -> auto
  {
    return [name](const auto& entry) -> bool { return entry.first == name; };
  }

  //! Gives the entry of this name another value, or adds one.
  template <typename Value>
  auto Assign(std::vector<std::pair<std::string, Value>>& entries,
    const std::string_view name, Value value) -> void
  {
    if (const auto it = std::ranges::find_if(entries, HasName(name));
      it != entries.end()) {
      it->second = std::move(value);
    } else {
      entries.emplace_back(name, std::move(value));
    }
  }

  //! What a script shows of itself when it starts.
  auto StartState(const data::ScriptAsset* const asset)
    -> std::vector<ScriptingComponent::Slot::StateEntry>
  {
    auto state = std::vector<ScriptingComponent::Slot::StateEntry> {};
    if (asset != nullptr) {
      for (const auto& [name, value] : asset->Declarations().state) {
        state.push_back({ .name = name, .value = value, .node = {} });
      }
    }
    return state;
  }
} // namespace

ScriptingComponent::ScriptingComponent(const ScriptingComponent& other)
  : Component(other)
  , slots_(other.slots_)
  , next_slot_id_(other.next_slot_id_)
  , incarnation_(other.incarnation_)
{
  for (auto& slot : slots_) {
    slot.values_ = std::make_shared<Slot::Values>(*slot.values_);
    slot.values_->state = StartState(slot.asset_.get());
  }
}

auto ScriptingComponent::AddSlot(detail::WriteKey /*key*/,
  std::shared_ptr<const data::ScriptAsset> asset, const int32_t execution_order)
  -> WriteResult<NotNoted>
{
  slots_.emplace_back();
  auto& slot = slots_.back();
  slot.slot_id_ = RuntimeScriptSlotId { next_slot_id_++ };
  slot.execution_order_ = execution_order;
  slot.asset_ = std::move(asset);
  slot.values_->state = StartState(slot.asset_.get());
  return WriteResult<NotNoted>::Changed();
}

auto ScriptingComponent::RemoveSlot(detail::WriteKey /*key*/, const Slot& slot)
  -> WriteResult<SlotChange>
{
  const auto it = FindSlotById(slot.slot_id_);
  if (it == slots_.end()) {
    return WriteResult<SlotChange>::Refused(NoSuchSlot());
  }
  const auto stopped
    = SlotChange { .slot = it->slot_id_, .kind = SlotChange::Kind::kStopped };
  const bool was_active = it->IsActive();
  slots_.erase(it);
  return was_active ? WriteResult<SlotChange>::Changed(stopped)
                    : WriteResult<SlotChange>::Same();
}

auto ScriptingComponent::SetSlotEnabled(detail::WriteKey /*key*/,
  const Slot& slot, const bool enabled) -> WriteResult<NotNoted>
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return WriteResult<NotNoted>::Refused(NoSuchSlot());
  }
  if (slot_it->enabled_ == enabled) {
    return WriteResult<NotNoted>::Same();
  }
  slot_it->enabled_ = enabled;
  return WriteResult<NotNoted>::Changed();
}

auto ScriptingComponent::TryGetSlot(
  const RuntimeScriptSlotId slot_id) const noexcept -> observer_ptr<const Slot>
{
  const auto it = FindSlotById(slot_id);
  return observer_ptr<const Slot> {
    it != slots_.end() ? std::to_address(it) : nullptr,
  };
}

auto ScriptingComponent::SetParameter(detail::WriteKey /*key*/,
  const Slot& slot, std::string_view name, data::ScriptParam value)
  -> WriteResult<NotNoted>
{
  auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return WriteResult<NotNoted>::Refused(NoSuchSlot());
  }

  Assign(slot_it->values_->overrides, name, std::move(value));
  return WriteResult<NotNoted>::Changed();
}

auto ScriptingComponent::RemoveParameter(detail::WriteKey /*key*/,
  const Slot& slot, const std::string_view name) -> WriteResult<NotNoted>
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return WriteResult<NotNoted>::Refused(NoSuchSlot());
  }
  std::erase_if(slot_it->values_->node_bindings, HasName(name));
  const auto removed
    = std::erase_if(slot_it->values_->overrides, HasName(name));
  if (removed == 0) {
    return WriteResult<NotNoted>::Refused(
      { .field = "name", .message = "The slot has no such value" });
  }
  return WriteResult<NotNoted>::Changed();
}

auto ScriptingComponent::ReplaceSlotAsset(detail::WriteKey /*key*/,
  const Slot& slot, std::shared_ptr<const data::ScriptAsset> asset)
  -> WriteResult<NotNoted>
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end() || asset == nullptr) {
    return WriteResult<NotNoted>::Refused(NoSuchSlot());
  }
  slot_it->asset_ = std::move(asset);
  slot_it->values_->state = StartState(slot_it->asset_.get());
  return WriteResult<NotNoted>::Changed();
}

auto ScriptingComponent::SetState(detail::WriteKey /*key*/, const Slot& slot,
  const Slot::StateEntry& entry) -> WriteResult<NotNoted>
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return WriteResult<NotNoted>::Refused(NoSuchSlot());
  }
  auto& state = slot_it->values_->state;
  const auto it = std::ranges::find(state, entry.name, &Slot::StateEntry::name);
  if (it == state.end()) {
    return WriteResult<NotNoted>::Refused(
      { .field = "name", .message = "The script declares no such state" });
  }
  if (*it == entry) {
    return WriteResult<NotNoted>::Same();
  }
  *it = entry;
  return WriteResult<NotNoted>::Changed();
}

auto ScriptingComponent::ResetState(detail::WriteKey /*key*/, const Slot& slot)
  -> WriteResult<NotNoted>
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return WriteResult<NotNoted>::Refused(NoSuchSlot());
  }
  slot_it->values_->state = StartState(slot_it->asset_.get());
  return WriteResult<NotNoted>::Changed();
}

auto ScriptingComponent::EndState(detail::WriteKey /*key*/, const Slot& slot)
  -> WriteResult<NotNoted>
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return WriteResult<NotNoted>::Refused(NoSuchSlot());
  }
  slot_it->values_->state.clear();
  return WriteResult<NotNoted>::Changed();
}

auto ScriptingComponent::BindNodeParameter(detail::WriteKey /*key*/,
  const Slot& slot, const std::string_view name, NodeHandle node)
  -> WriteResult<NotNoted>
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return WriteResult<NotNoted>::Refused(NoSuchSlot());
  }
  Assign(slot_it->values_->node_bindings, name, std::move(node));
  return WriteResult<NotNoted>::Changed();
}

auto ScriptingComponent::RemapNodeBindings(detail::WriteKey /*key*/,
  const std::unordered_map<NodeHandle, NodeHandle>& clones,
  const bool same_scene) -> size_t
{
  size_t dropped = 0;
  for (auto& slot : slots_) {
    for (auto& binding : slot.values_->node_bindings) {
      if (const auto it = clones.find(binding.second); it != clones.end()) {
        binding.second = it->second;
      } else if (!same_scene) {
        binding.second = NodeHandle {};
        ++dropped;
      }
    }
    if (!same_scene) {
      std::erase_if(slot.values_->node_bindings,
        [](const auto& pair) -> bool { return !pair.second.IsValid(); });
    }
  }
  return dropped;
}

auto ScriptingComponent::TryGetParameter(
  const Slot& slot, std::string_view name) const
  -> std::optional<std::reference_wrapper<const data::ScriptParam>>
{
  auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return std::nullopt;
  }

  // 1. Check runtime overrides
  auto it = std::ranges::find_if(slot_it->values_->overrides, HasName(name));

  if (it != slot_it->values_->overrides.end()) {
    return std::cref(it->second);
  }

  // 2. Fallback to asset defaults
  if (slot_it->asset_) {
    if (const auto value = slot_it->asset_->TryGetParameter(name)) {
      return value;
    }
  }

  return std::nullopt;
}

auto ScriptingComponent::GetParameter(
  const Slot& slot, std::string_view name) const -> const data::ScriptParam&
{
  if (const auto value = TryGetParameter(slot, name)) {
    return value->get();
  }
  throw std::out_of_range(
    "ScriptingComponent parameter '" + std::string(name) + "' was not found");
}

auto ScriptingComponent::Parameters(const Slot& slot) const
  -> Slot::EffectiveParametersView
{
  auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return {};
  }
  return slot_it->Parameters();
}

auto ScriptingComponent::Slot::GetOverrideParameter(std::string_view key) const
  -> const data::ScriptParam&
{
  if (const auto value = TryGetOverrideParameter(key)) {
    return value->get();
  }
  throw std::out_of_range(
    "Override parameter '" + std::string(key) + "' was not found");
}

auto ScriptingComponent::MarkSlotReady(detail::WriteKey /*key*/,
  const Slot& slot,
  std::shared_ptr<const scripting::ScriptExecutable> executable)
  -> WriteResult<SlotChange>
{
  if (!executable) {
    return WriteResult<SlotChange>::Refused(
      { .field = "executable", .message = "The slot needs code to run" });
  }

  auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return WriteResult<SlotChange>::Refused(NoSuchSlot());
  }

  const bool was_active = slot_it->IsActive();
  const bool same_code = was_active
    && slot_it->Executable()->ContentHash() == executable->ContentHash();

  slot_it->compile_state_ = Slot::CompileState::kReady;
  slot_it->diagnostics_.clear();
  slot_it->executable_ = std::move(executable);
  DLOG_F(2, "slot state set to ready");

  if (same_code) {
    return WriteResult<SlotChange>::Same();
  }
  return WriteResult<SlotChange>::Changed({
    .slot = slot_it->slot_id_,
    .kind
    = was_active ? SlotChange::Kind::kChanged : SlotChange::Kind::kStarted,
  });
}

auto ScriptingComponent::MarkSlotCompilationFailed(detail::WriteKey /*key*/,
  const Slot& slot, std::string diagnostic_message) -> WriteResult<SlotChange>
{
  auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return WriteResult<SlotChange>::Refused(NoSuchSlot());
  }
  if (slot_it->compile_state_ == Slot::CompileState::kCompilationFailed) {
    return WriteResult<SlotChange>::Same();
  }

  const bool was_active = slot_it->IsActive();
  slot_it->compile_state_ = Slot::CompileState::kCompilationFailed;
  slot_it->executable_.reset();
  slot_it->diagnostics_.push_back(
    Slot::Diagnostic { .message = std::move(diagnostic_message) });
  LOG_F(WARNING, "slot state set to compilation failed: {}",
    slot_it->diagnostics_.back().message);
  if (!was_active) {
    return WriteResult<SlotChange>::Same();
  }
  return WriteResult<SlotChange>::Changed(
    { .slot = slot_it->slot_id_, .kind = SlotChange::Kind::kStopped });
}

auto ScriptingComponent::Clone() const -> std::unique_ptr<Component>
{
  return std::make_unique<ScriptingComponent>(*this);
}

auto ScriptingComponent::FindSlotById(
  const RuntimeScriptSlotId slot_id) noexcept -> std::vector<Slot>::iterator
{
  return std::ranges::find_if(slots_, [slot_id](const Slot& candidate) -> bool {
    return candidate.slot_id_ == slot_id;
  });
}

auto ScriptingComponent::FindSlotById(
  const RuntimeScriptSlotId slot_id) const noexcept
  -> std::vector<Slot>::const_iterator
{
  return std::ranges::find_if(slots_, [slot_id](const Slot& candidate) -> bool {
    return candidate.slot_id_ == slot_id;
  });
}

} // namespace oxygen::scene
