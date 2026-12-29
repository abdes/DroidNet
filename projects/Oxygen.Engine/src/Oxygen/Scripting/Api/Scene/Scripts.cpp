//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/Uuid.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Api/Scene/Scripts.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/MayLeaveOut.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::ScriptingComponent;

namespace {

  //! The component that a node has for its scripts, or null.
  auto FindComponent(const SceneNode& node)
    -> observer_ptr<const ScriptingComponent>
  {
    if (!node.HasScripting()) {
      return nullptr;
    }
    const auto impl = node.GetImpl();
    return impl ? observer_ptr {
      &impl->get().GetComponent<ScriptingComponent>(),
    } : nullptr;
  }

  //! Whether the script means this one.
  auto Runs(const NodeScript::Slot& slot, const data::AssetKey& asset) -> bool
  {
    return slot.Asset() != nullptr && slot.Asset()->GetAssetKey() == asset;
  }

  //! What a slot gets for each value that a script gives.
  using Values = std::vector<std::pair<std::string, SlotValue>>;

  //! All of them, or what is wrong with the first that does not fit.
  auto Fit(const data::ScriptAsset& script, const GivenParams& given,
    const SceneNode& node) -> Result<Values, Mistake>
  {
    auto values = Values {};
    values.reserve(given.Entries().size());
    for (const auto& [name, value] : given.Entries()) {
      auto fitting = ToSlotValue(script, name, value, node);
      if (!fitting) {
        auto mistake = std::move(fitting).error();
        mistake.subject = "params." + name;
        return Err(std::move(mistake));
      }
      values.emplace_back(name, *std::move(fitting));
    }
    return Ok(std::move(values));
  }

} // namespace

NodeScript::NodeScript(SceneNode node, const Slot& slot)
  : node_(std::move(node))
  , slot_id_(slot.Id())
{
  if (const auto component = FindComponent(node_)) {
    component_ = component->IncarnationId();
  }
}

auto NodeScript::Find() const -> observer_ptr<const Slot>
{
  const auto component = FindComponent(node_);
  return component != nullptr && component->IncarnationId() == component_
    ? component->TryGetSlot(slot_id_)
    : nullptr;
}

//=== On a node ===---------------------------------------------------------//

auto Scripts(const Asking& /*now*/, const SceneNode& self,
  const MayLeaveOut<ScriptChoice>& asset)
  -> Result<std::vector<NodeScript>, Mistake>
{
  auto wanted = std::optional<data::AssetKey> {};
  if (asset.value) {
    const auto key = KeyOf(*asset.value);
    if (!key) {
      auto mistake = key.error();
      mistake.subject = "asset";
      return Err(std::move(mistake));
    }
    wanted = *key;
  }
  auto found = std::vector<NodeScript> {};
  for (const auto& slot : self.GetScripting().Slots()) {
    if (!wanted || Runs(slot, *wanted)) {
      found.emplace_back(self, slot);
    }
  }
  return Ok(std::move(found));
}

auto AddScript(const Changing& now, SceneNode& self, const ScriptChoice& asset,
  const std::optional<NodeScriptSettings>& settings)
  -> Result<NodeScript, Failure>
{
  const auto key = KeyOf(asset);
  if (!key) {
    auto mistake = key.error();
    mistake.subject = "asset";
    return Err(Failure { std::move(mistake) });
  }
  if (!self.IsAlive()) {
    return Err(Failure { Refusal { .why = "the node is gone" } });
  }
  const auto script = FindScript(now, asset);
  if (script == nullptr) {
    return Err(Failure { Refusal { .why = "the script is not loaded" } });
  }
  const auto wanted = settings.value_or(NodeScriptSettings {});
  auto values = Fit(*script, wanted.params.value_or(GivenParams {}), self);
  if (!values) {
    return Err(Failure { std::move(values).error() });
  }

  if (!self.HasScripting()) {
    self.AttachScripting();
  }
  auto scripting = self.GetScripting();
  scripting.AddSlot(script, wanted.execution_order.value_or(0));
  const auto& slot = scripting.Slots().back();
  for (const auto& [name, value] : *values) {
    Assign(self, slot, name, value);
  }
  scripting.SetSlotEnabled(slot, wanted.enabled.value_or(true));
  auto added = NodeScript { self, slot };
  const auto module = now.Engine().GetModule<ScriptingModule>();
  CHECK_F(module.has_value(), "a script runs without the module of scripts");
  module->get().ProvideCode(self, slot);
  return Ok(std::move(added));
}

//=== On a script ===-------------------------------------------------------//

auto Remove(const Changing& /*now*/, NodeScript& self) -> bool
{
  const auto slot = self.Find();
  return slot != nullptr && self.Node().GetScripting().RemoveSlot(*slot);
}

auto IsAlive(const Asking& /*now*/, const NodeScript& self) -> bool
{
  return self.Find() != nullptr;
}

auto GetNode(const Asking& /*now*/, const NodeScript& self)
  -> WhileThere<SceneNode>
{
  return self.Find() != nullptr ? std::optional { self.Node() } : std::nullopt;
}

auto GetAsset(const Asking& /*now*/, const NodeScript& self)
  -> WhileThere<std::string>
{
  const auto slot = self.Find();
  return slot != nullptr && slot->Asset() != nullptr
    ? std::optional { data::to_string(slot->Asset()->GetAssetKey()) }
    : std::nullopt;
}

auto GetExecutionOrder(const Asking& /*now*/, const NodeScript& self)
  -> WhileThere<std::int32_t>
{
  const auto slot = self.Find();
  return slot != nullptr ? std::optional { slot->ExecutionOrder() }
                         : std::nullopt;
}

auto GetEnabled(const Asking& /*now*/, const NodeScript& self)
  -> WhileThere<bool>
{
  const auto slot = self.Find();
  return slot != nullptr ? std::optional { slot->IsEnabled() } : std::nullopt;
}

auto SetEnabled(const Changing& /*now*/, NodeScript& self, const bool enabled)
  -> bool
{
  const auto slot = self.Find();
  return slot != nullptr
    && self.Node().GetScripting().SetSlotEnabled(*slot, enabled);
}

auto GetParams(const Asking& /*now*/, const NodeScript& self)
  -> WhileThere<NodeScriptParams>
{
  return self.Find() != nullptr ? std::optional { NodeScriptParams { self } }
                                : std::nullopt;
}

} // namespace oxygen::scripting::api::scene
