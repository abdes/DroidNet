//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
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
#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Core/Scripting/ScriptExecutable.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/Internal/IMutationCollector.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/ScriptSlotIndex.h>

namespace oxygen::scene {

namespace {
  auto IsActive(const ScriptingComponent::Slot& slot) noexcept -> bool
  {
    return slot.State() == ScriptingComponent::Slot::CompileState::kReady
      && !slot.IsDisabled() && slot.Executable() != nullptr;
  }
} // namespace

auto ScriptingComponent::AddSlot(std::shared_ptr<const data::ScriptAsset> asset,
  const int32_t execution_order) -> void
{
  slots_.emplace_back();
  auto& slot = slots_.back();
  slot.slot_id_ = next_slot_id_++;
  slot.execution_order_ = execution_order;
  slot.asset_ = std::move(asset);
  slot.compile_state_ = Slot::CompileState::kPendingCompilation;
  slot.diagnostics_.clear();
  slot.executable_.reset();
}

auto ScriptingComponent::RemoveSlot(const Slot& slot) -> bool
{
  const auto it = FindSlotById(slot.slot_id_);
  if (it == slots_.end()) {
    return false;
  }
  const auto slot_index
    = ScriptSlotIndex(static_cast<uint32_t>(std::distance(slots_.begin(), it)));
  const bool was_active = IsActive(*it);
  slots_.erase(it);
  if (was_active && mutation_collector_) {
    mutation_collector_->CollectScriptSlotDeactivated(owner_node_, slot_index);
  }
  return true;
}

auto ScriptingComponent::TryGetSlotIndex(const Slot& slot) const noexcept
  -> std::optional<ScriptSlotIndex>
{
  const auto it = FindSlotById(slot.slot_id_);
  if (it == slots_.end()) {
    return std::nullopt;
  }
  return ScriptSlotIndex(
    static_cast<uint32_t>(std::distance(slots_.begin(), it)));
}

auto ScriptingComponent::SetParameter(
  const Slot& slot, std::string_view name, data::ScriptParam value) -> bool
{
  auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return false;
  }

  auto& overrides = slot_it->overrides_;
  auto it = std::ranges::find_if(
    overrides, [name](const auto& pair) -> auto { return pair.first == name; });

  if (it != overrides.end()) {
    it->second = std::move(value);
  } else {
    overrides.emplace_back(std::string(name), std::move(value));
  }
  return true;
}

auto ScriptingComponent::RemoveParameter(
  const Slot& slot, const std::string_view name) -> bool
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return false;
  }
  std::erase_if(slot_it->node_bindings_,
    [name](const auto& pair) -> bool { return pair.first == name; });
  return std::erase_if(slot_it->overrides_, [name](const auto& pair) -> bool {
    return pair.first == name;
  }) > 0;
}

auto ScriptingComponent::ReplaceSlotAsset(
  const Slot& slot, std::shared_ptr<const data::ScriptAsset> asset) -> bool
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end() || asset == nullptr) {
    return false;
  }
  slot_it->asset_ = std::move(asset);
  return true;
}

auto ScriptingComponent::BindNodeParameter(
  const Slot& slot, const std::string_view name, NodeHandle node) -> bool
{
  const auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return false;
  }
  auto& bindings = slot_it->node_bindings_;
  const auto it = std::ranges::find_if(
    bindings, [name](const auto& pair) -> bool { return pair.first == name; });
  if (it != bindings.end()) {
    it->second = std::move(node);
  } else {
    bindings.emplace_back(std::string(name), std::move(node));
  }
  return true;
}

auto ScriptingComponent::RemapNodeBindings(
  const std::unordered_map<NodeHandle, NodeHandle>& clones,
  const bool same_scene) -> size_t
{
  size_t dropped = 0;
  for (auto& slot : slots_) {
    for (auto& binding : slot.node_bindings_) {
      if (const auto it = clones.find(binding.second); it != clones.end()) {
        binding.second = it->second;
      } else if (!same_scene) {
        binding.second = NodeHandle {};
        ++dropped;
      }
    }
    if (!same_scene) {
      std::erase_if(slot.node_bindings_,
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
  auto it = std::ranges::find_if(slot_it->overrides_,
    [name](const auto& pair) -> auto { return pair.first == name; });

  if (it != slot_it->overrides_.end()) {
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

auto ScriptingComponent::MarkSlotReady(const Slot& slot,
  std::shared_ptr<const scripting::ScriptExecutable> executable) -> bool
{
  if (!executable) {
    return false;
  }

  auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return false;
  }

  const auto slot_index = ScriptSlotIndex(
    static_cast<uint32_t>(std::distance(slots_.begin(), slot_it)));
  const bool was_active = IsActive(*slot_it);
  const auto prev_hash
    = was_active ? slot_it->Executable()->ContentHash() : base::Sha256Digest {};

  slot_it->compile_state_ = Slot::CompileState::kReady;
  slot_it->diagnostics_.clear();
  slot_it->executable_ = std::move(executable);
  DLOG_F(2, "slot state set to ready");

  if (mutation_collector_) {
    if (!was_active) {
      mutation_collector_->CollectScriptSlotActivated(owner_node_, slot_index);
    } else if (slot_it->Executable()->ContentHash() != prev_hash) {
      mutation_collector_->CollectScriptSlotChanged(owner_node_, slot_index);
    }
  }
  return true;
}

auto ScriptingComponent::MarkSlotCompilationFailed(
  const Slot& slot, std::string diagnostic_message) -> bool
{
  auto slot_it = FindSlotById(slot.slot_id_);
  if (slot_it == slots_.end()) {
    return false;
  }

  const auto slot_index = ScriptSlotIndex(
    static_cast<uint32_t>(std::distance(slots_.begin(), slot_it)));
  const bool was_active = IsActive(*slot_it);

  if (slot_it->compile_state_ == Slot::CompileState::kCompilationFailed) {
    return true;
  }

  slot_it->compile_state_ = Slot::CompileState::kCompilationFailed;
  slot_it->executable_.reset();
  slot_it->diagnostics_.push_back(
    Slot::Diagnostic { .message = std::move(diagnostic_message) });
  LOG_F(WARNING, "slot state set to compilation failed: {}",
    slot_it->diagnostics_.back().message);
  if (was_active && mutation_collector_) {
    mutation_collector_->CollectScriptSlotDeactivated(owner_node_, slot_index);
  }
  return true;
}

auto ScriptingComponent::EmitActiveSlotDeactivations() const -> void
{
  if (!mutation_collector_) {
    return;
  }
  for (size_t i = 0; i < slots_.size(); ++i) {
    if (IsActive(slots_.at(i))) {
      mutation_collector_->CollectScriptSlotDeactivated(
        owner_node_, ScriptSlotIndex(static_cast<uint32_t>(i)));
    }
  }
}

auto ScriptingComponent::BindToOwner(NodeHandle owner_node,
  const observer_ptr<internal::IMutationCollector> collector) -> void
{
  owner_node_ = std::move(owner_node);
  mutation_collector_ = collector;
  if (!mutation_collector_) {
    return;
  }
  for (size_t i = 0; i < slots_.size(); ++i) {
    if (IsActive(slots_.at(i))) {
      mutation_collector_->CollectScriptSlotActivated(
        owner_node_, ScriptSlotIndex(static_cast<uint32_t>(i)));
    }
  }
}

auto ScriptingComponent::Clone() const -> std::unique_ptr<Component>
{
  auto clone = std::make_unique<ScriptingComponent>();
  clone->slots_ = this->slots_;
  clone->next_slot_id_ = this->next_slot_id_;
  return clone;
}

auto ScriptingComponent::FindSlotById(const uint64_t slot_id) noexcept
  -> std::vector<Slot>::iterator
{
  return std::ranges::find_if(slots_, [slot_id](const Slot& candidate) -> bool {
    return candidate.slot_id_ == slot_id;
  });
}

auto ScriptingComponent::FindSlotById(const uint64_t slot_id) const noexcept
  -> std::vector<Slot>::const_iterator
{
  return std::ranges::find_if(slots_, [slot_id](const Slot& candidate) -> bool {
    return candidate.slot_id_ == slot_id;
  });
}

} // namespace oxygen::scene
