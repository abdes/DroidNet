//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <lua.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Api/Scene/DeclaredNames.h>
#include <Oxygen/Scripting/Api/Scene/ListeningTo.h>
#include <Oxygen/Scripting/Api/Scene/MessageBindings.h>
#include <Oxygen/Scripting/Api/Scene/Messages.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Callback.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Module/DeclaredName.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>

namespace oxygen::scripting::api::scene {

namespace {

  using bindings::EventKind;

  //! The nearest node upwards for which this is so.
  template <typename Fits>
  auto FindUpwards(SceneNode node, const Fits& fits) -> std::optional<SceneNode>
  {
    while (node.IsAlive()) {
      if (fits(node)) {
        return node;
      }
      auto parent = node.GetParent();
      if (!parent) {
        break;
      }
      node = *std::move(parent);
    }
    return std::nullopt;
  }

} // namespace

auto Tell(const Asking& now, const SceneNode& self, const std::string& message,
  const std::optional<GivenParams>& values,
  const std::optional<SendOptions>& options) -> Result<bool, Mistake>
{
  const auto hearer
    = FindUpwards(self, [&message](const SceneNode& node) -> bool {
        return !FindHeard(node, message).empty();
      });
  if (!hearer) {
    WarnIfUnknown(now, DeclaredName::kHeard, message);
    return Ok(false);
  }
  // With several scripts, the message has to be right for each of them.
  auto told = MessageValues {};
  auto is_first = true;
  for (const auto& declared : FindHeard(*hearer, message)) {
    auto fitting
      = ToMessageValues(*declared, values.value_or(GivenParams {}), *hearer);
    if (!fitting) {
      return Err(std::move(fitting).error());
    }
    if (std::exchange(is_first, false)) {
      told = *std::move(fitting);
    }
  }
  // While the engine ends, scripts say goodbye, and the module is gone already.
  // Then nobody hears it, and nothing has to wait.
  auto is_awaited = std::function<bool()> {};
  if (const auto module = now.Engine().GetModule<ScriptingModule>()) {
    is_awaited = [module = &module->get(), node = *hearer, message] -> bool {
      return module->WillHear(node, message);
    };
  }
  now.Listeners().Queue({
    .kind = EventKind::kTold,
    .name = message,
    .things = { bindings::NumberOf(*hearer) },
    .phase = bindings::PhaseToHear(now.Listeners(), options),
    .push_values = [values = std::move(told), at = self](lua_State* state)
      -> void { bindings::PushMessage(state, values, at); },
    .is_awaited = std::move(is_awaited),
  });
  return Ok(true);
}

auto On(const Asking& now, const SceneNode& self, const std::string& message,
  const MessageCallback& callback, const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>
{
  return Listen(
    now, { .name = message, .node = self }, callback.Index(), options, false);
}

auto Once(const Asking& now, const SceneNode& self, const std::string& message,
  const MessageCallback& callback, const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>
{
  return Listen(
    now, { .name = message, .node = self }, callback.Index(), options, true);
}

auto OnChange(const Asking& now, const SceneNode& self,
  const std::string& state, const ChangeCallback& callback,
  const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>
{
  return Listen(now,
    { .kind = EventKind::kChanged, .name = state, .node = self },
    callback.Index(), options, false);
}

auto GetState(const Asking& /*now*/, const SceneNode& self) -> NodeState
{
  return NodeState { self };
}

auto NearestWith(const Asking& now, const SceneNode& self,
  const std::string& state) -> std::optional<SceneNode>
{
  auto found = FindUpwards(self, [&state](const SceneNode& node) -> bool {
    return DeclaresState(node, state);
  });
  if (!found) {
    WarnIfUnknown(now, DeclaredName::kState, state);
  }
  return found;
}

} // namespace oxygen::scripting::api::scene
