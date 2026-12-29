//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Scripts.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Scripts.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

template <> struct Fields<oxygen::scripting::api::scene::NodeScriptSettings> {
  using Settings = oxygen::scripting::api::scene::NodeScriptSettings;
  static constexpr const char* kName = "NodeScriptSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::params> { "params",
      "The values of its parameters, by name. One that is not named has its usual value." },
    Field<&Settings::execution_order> { "execution_order",
      "When it runs among all scripts: a lower number is earlier. It is 0 when nobody says otherwise." },
    Field<&Settings::enabled> { "enabled",
      "Whether it runs. One that is off starts when it is switched on." },
  };
};

inline constexpr auto kSceneSceneNodeScripts
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::Scripts)> {
      .name = "scripts",
      .full_name = "SceneNode:scripts",
      .parameters = { "self", "asset" },
      .comment = "The scripts on the node, in the order in which they were added. What is below the node has its own. With an asset, only those that run this one.",
    };

inline constexpr auto kSceneSceneNodeAddScript
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::AddScript)> {
      .name = "add_script",
      .full_name = "SceneNode:add_script",
      .parameters = { "self", "asset", "settings" },
      .comment = "Puts another script on the node. It starts in the next frame, or as soon as its code is there. Refused when the script is not loaded: one that is a parameter is loaded with the scene.",
    };

inline constexpr auto kSceneNodeScriptRemove
  = FunctionNames<For<oxygen::scripting::api::scene::NodeScript &>(&oxygen::scripting::api::scene::Remove)> {
      .name = "remove",
      .full_name = "NodeScript:remove",
      .parameters = { "self" },
      .comment = "Takes the script off its node. A hook that runs is finished first, and then `on_destroy` is called. False when it was gone already.",
    };

inline constexpr auto kSceneNodeScriptIsAlive
  = FunctionNames<For<const oxygen::scripting::api::scene::NodeScript &>(&oxygen::scripting::api::scene::IsAlive)> {
      .name = "is_alive",
      .full_name = "NodeScript:is_alive",
      .parameters = { "self" },
      .comment = "Whether the script is still on its node.",
    };

inline constexpr auto kSceneNodeScriptGetNode
  = FunctionNames<For<const oxygen::scripting::api::scene::NodeScript &>(&oxygen::scripting::api::scene::GetNode)> {
      .name = "node",
      .full_name = "NodeScript.node",
      .parameters = { "self" },
      .comment = "The node that it is on.",
    };

inline constexpr auto kSceneNodeScriptGetAsset
  = FunctionNames<For<const oxygen::scripting::api::scene::NodeScript &>(&oxygen::scripting::api::scene::GetAsset)> {
      .name = "asset",
      .full_name = "NodeScript.asset",
      .parameters = { "self" },
      .comment = "The reference of the script that it runs, as a parameter has it.",
    };

inline constexpr auto kSceneNodeScriptGetExecutionOrder
  = FunctionNames<For<const oxygen::scripting::api::scene::NodeScript &>(&oxygen::scripting::api::scene::GetExecutionOrder)> {
      .name = "execution_order",
      .full_name = "NodeScript.execution_order",
      .parameters = { "self" },
      .comment = "When it runs among all scripts: a lower number is earlier.",
    };

inline constexpr auto kSceneNodeScriptGetEnabled
  = FunctionNames<For<const oxygen::scripting::api::scene::NodeScript &>(&oxygen::scripting::api::scene::GetEnabled)> {
      .name = "enabled",
      .full_name = "NodeScript.enabled",
      .parameters = { "self" },
      .comment = "Whether it runs. While it is off, none of its hooks is called and it hears nothing. It forgets nothing, and goes on where it was.",
    };

inline constexpr auto kSceneNodeScriptSetEnabled
  = FunctionNames<For<oxygen::scripting::api::scene::NodeScript &>(&oxygen::scripting::api::scene::SetEnabled)> {
      .name = "enabled",
      .full_name = "NodeScript.enabled",
      .parameters = { "self", "enabled" },
      .comment = "Switches it on or off.",
    };

inline constexpr auto kSceneNodeScriptGetParams
  = FunctionNames<For<const oxygen::scripting::api::scene::NodeScript &>(&oxygen::scripting::api::scene::GetParams)> {
      .name = "params",
      .full_name = "NodeScript.params",
      .parameters = { "self" },
      .comment = "The values of its parameters. `script.params.speed = 4` changes one, and the script reads the new value the next time. With `nil`, the usual value counts again. `for name, value in script.params` goes over all.",
    };

//! What `Scripts.h` declares.
struct SceneScripts {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Function<kSceneSceneNodeScripts> {},
    Function<kSceneSceneNodeAddScript> {},
    Function<kSceneNodeScriptRemove> {},
    Function<kSceneNodeScriptIsAlive> {},
    Property<kSceneNodeScriptGetNode> {},
    Property<kSceneNodeScriptGetAsset> {},
    Property<kSceneNodeScriptGetExecutionOrder> {},
    Property<kSceneNodeScriptGetEnabled, kSceneNodeScriptSetEnabled> {},
    Property<kSceneNodeScriptGetParams> {},
  };
};

} // namespace oxygen::scripting::api
