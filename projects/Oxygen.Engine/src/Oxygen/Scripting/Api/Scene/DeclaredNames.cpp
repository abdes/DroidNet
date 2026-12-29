//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <string_view>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/DeclaredNames.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Module/DeclaredName.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>

namespace oxygen::scripting::api::scene {

auto FindHeard(const SceneNode& node, const std::string_view message)
  -> std::vector<observer_ptr<const data::ScriptMessage>>
{
  auto found = std::vector<observer_ptr<const data::ScriptMessage>> {};
  for (const auto& slot : node.GetScripting().Slots()) {
    if (slot.Asset() == nullptr) {
      continue;
    }
    const auto& heard = slot.Asset()->Declarations().hears;
    const auto declared
      = std::ranges::find(heard, message, &data::ScriptMessage::name);
    if (declared != heard.end()) {
      found.emplace_back(&*declared);
    }
  }
  return found;
}

auto DeclaresState(const SceneNode& node, const std::string_view name) -> bool
{
  return std::ranges::any_of(
    node.GetScripting().Slots(), [name](const auto& slot) -> bool {
      return slot.Asset() != nullptr
        && std::ranges::contains(slot.Asset()->Declarations().state, name,
          [](const auto& entry) -> std::string_view { return entry.first; });
    });
}

auto WarnIfUnknown(const EngineAccess& engine, const DeclaredName kind,
  const std::string_view name) -> void
{
  // While the engine ends, scripts say goodbye, and the module is gone already.
  if (const auto module = engine.Engine().GetModule<ScriptingModule>()) {
    module->get().WarnIfUnknown(kind, name);
  }
}

} // namespace oxygen::scripting::api::scene
