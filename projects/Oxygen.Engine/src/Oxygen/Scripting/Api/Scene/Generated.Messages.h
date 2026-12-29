//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Messages.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Messages.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kSceneSceneNodeTell
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::Tell)> {
      .name = "tell",
      .full_name = "SceneNode:tell",
      .parameters = { "self", "message", "values", "options" },
      .comment = "Tells the thing something, such as `bot:tell(\"hit\", { harm = 3 })`. Its script has a function for it, `on_hit`, which is called after the hooks. The nearest node upwards hears it whose script declares the message, so a hit at the head is told to the bot. False when there is none.",
    };

inline constexpr auto kSceneSceneNodeOn
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::On)> {
      .name = "on",
      .full_name = "SceneNode:on",
      .parameters = { "self", "message", "callback", "options" },
      .comment = "Calls `callback` when the thing says this, or anything below it. It gets the values of the message, and the node that has said it.",
    };

inline constexpr auto kSceneSceneNodeOnce
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::Once)> {
      .name = "once",
      .full_name = "SceneNode:once",
      .parameters = { "self", "message", "callback", "options" },
      .comment = "Calls `callback` the next time that the thing says this, and never again.",
    };

inline constexpr auto kSceneSceneNodeOnChange
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::OnChange)> {
      .name = "on_change",
      .full_name = "SceneNode:on_change",
      .parameters = { "self", "state", "callback", "options" },
      .comment = "Calls `callback` when a state of the node has changed, with the new value. Several changes in one phase are told once.",
    };

inline constexpr auto kSceneSceneNodeGetState
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetState)> {
      .name = "state",
      .full_name = "SceneNode.state",
      .parameters = { "self" },
      .comment = "What the scripts of the node show of themselves, such as `bot.state.health`. A state that they do not have is nil. Only the script itself can change it. `for name, value in bot.state` goes over all.",
    };

inline constexpr auto kSceneSceneNodeNearestWith
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::NearestWith)> {
      .name = "nearest_with",
      .full_name = "SceneNode:nearest_with",
      .parameters = { "self", "state" },
      .comment = "The nearest node upwards that has this state, or nil. It begins with the node itself.",
    };

//! What `Messages.h` declares.
struct SceneMessages {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Function<kSceneSceneNodeTell> {},
    Function<kSceneSceneNodeOn> {},
    Function<kSceneSceneNodeOnce> {},
    Function<kSceneSceneNodeOnChange> {},
    Property<kSceneSceneNodeGetState> {},
    Function<kSceneSceneNodeNearestWith> {},
  };
};

} // namespace oxygen::scripting::api
