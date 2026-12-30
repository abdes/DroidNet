//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>

struct lua_State;

namespace oxygen::scripting::api::scene {
class NodeScript;
class NodeState;
} // namespace oxygen::scripting::api::scene

//! \file
//! What of messages and state depends on the declaration of a script. The
//! bridge cannot know it.

namespace oxygen::scripting::bindings {

//! What only this node has, as `EventListenerOptions::thing`.
auto NumberOf(const scene::SceneNode& node) -> std::uint64_t;

//! In which phase a message is heard.
auto PhaseToHear(const EventListeners& listeners,
  const std::optional<api::SendOptions>& options) -> std::string_view;

//! Pushes what the listeners of a message get: a table that cannot be changed,
//! and a node.
auto PushMessage(lua_State* state, const api::scene::MessageValues& values,
  const scene::SceneNode& node) -> void;

//! Pushes the state of a node, for others to read.
auto PushStateOf(lua_State* state, const api::scene::NodeState& node) -> void;

//! Pushes the state of a script, for itself to read and to set.
auto PushOwnState(lua_State* state, const api::scene::NodeScript& script)
  -> void;

//! Pushes the function `self:say(message, values, options)` of a script.
auto PushSay(lua_State* state, const api::scene::NodeScript& script) -> void;

//! Has the script called when its node is told what it hears. `self` is at
//! \p self_index. The scripts of a node hear a message in the order in which
//! they run.
auto ListenToWhatItHears(lua_State* state, const api::scene::NodeScript& script,
  int self_index) -> void;

} // namespace oxygen::scripting::bindings
