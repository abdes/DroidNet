//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string>
#include <utility>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Callback.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNode;

//! What the scripts of a node show of themselves.
class NodeState {
public:
  explicit NodeState(SceneNode node)
    : node_(std::move(node))
  {
  }

  [[nodiscard]] auto Node() const -> const SceneNode& { return node_; }

private:
  SceneNode node_;
};

//=== Speaking to a thing ===----------------------------------------------//

//! Tells the thing something, such as `bot:tell("hit", { harm = 3 })`. Its
//! script has a function for it, `on_hit`, which is called after the hooks. The
//! nearest node upwards hears it whose script declares the message, so a hit at
//! the head is told to the bot. False when there is none.
auto Tell(const Asking& now, const SceneNode& self, const std::string& message,
  const std::optional<GivenParams>& values,
  const std::optional<SendOptions>& options) -> Result<bool, Mistake>;

//=== Listening to a thing ===---------------------------------------------//

//! Calls `callback` when the thing says this, or anything below it. It gets the
//! values of the message, and the node that has said it.
auto On(const Asking& now, const SceneNode& self, const std::string& message,
  const MessageCallback& callback, const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>;

//! Calls `callback` the next time that the thing says this, and never again.
auto Once(const Asking& now, const SceneNode& self, const std::string& message,
  const MessageCallback& callback, const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>;

//! Calls `callback` when a state of the node has changed, with the new value.
//! Several changes in one phase are told once.
auto OnChange(const Asking& now, const SceneNode& self,
  const std::string& state, const ChangeCallback& callback,
  const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>;

//=== Seeing how a thing is ===--------------------------------------------//

//! What the scripts of the node show of themselves, such as
//! `bot.state.health`. A state that they do not have is nil. Only the script
//! itself can change it. `for name, value in bot.state` goes over all.
auto GetState(const Asking& now, const SceneNode& self) -> NodeState;

//! The nearest node upwards that has this state, or nil. It begins with the
//! node itself.
auto NearestWith(const Asking& now, const SceneNode& self,
  const std::string& state) -> std::optional<SceneNode>;

} // namespace oxygen::scripting::api::scene
