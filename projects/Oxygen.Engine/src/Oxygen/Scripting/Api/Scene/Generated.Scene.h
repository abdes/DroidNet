//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Scene.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Scene.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

template <> struct Fields<oxygen::scripting::api::scene::NodeSettings> {
  using Settings = oxygen::scripting::api::scene::NodeSettings;
  static constexpr const char* kName = "NodeSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::parent> { "parent",
      "The node that it hangs on." },
    Field<&Settings::local_position> { "local_position",
      "The position, seen from the parent." },
    Field<&Settings::local_rotation> { "local_rotation",
      "The rotation, seen from the parent." },
    Field<&Settings::local_scale> { "local_scale",
      "The scale, seen from the parent." },
    Field<&Settings::geometry> { "geometry",
      "What it shows: a simple form such as \"sphere\", or a geometry that is loaded." },
    Field<&Settings::material> { "material",
      "What all its surfaces wear." },
    Field<&Settings::visible> { "visible",
      "Whether it is drawn." },
  };
};

template <> struct Fields<oxygen::scripting::api::scene::CopySettings> {
  using Settings = oxygen::scripting::api::scene::CopySettings;
  static constexpr const char* kName = "CopySettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::name> { "name",
      "The name of the copy." },
    Field<&Settings::node> { "node", "" },
  };
};

inline constexpr auto kOxygenScene
  = ConstantNames<&oxygen::scripting::api::kScene> {
      .name = "scene",
      .comment = "The scene that runs.",
    };

inline constexpr auto kSceneCreate
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::Create)> {
      .name = "create",
      .full_name = "Scene:create",
      .parameters = { "self", "name", "settings" },
      .comment = "Makes a node, with all that `settings` names. Without a parent it is a root of the scene. Nil when the parent is gone, and then nothing is made.",
    };

inline constexpr auto kSceneCopy
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::Copy)> {
      .name = "copy",
      .full_name = "Scene:copy",
      .parameters = { "self", "node", "settings" },
      .comment = "Makes another one of a node, with all below it: what they show, their lights, cameras and scripts, which start anew. It hangs beside the original, at the same place, unless `settings` says otherwise. A material is for all its surfaces. Nil when the node or the parent is gone.",
    };

inline constexpr auto kSceneDestroy
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::Destroy)> {
      .name = "destroy",
      .full_name = "Scene:destroy",
      .parameters = { "self", "node" },
      .comment = "Removes a node with all below it. To keep something, hang it elsewhere first. False when the node was gone already.",
    };

inline constexpr auto kSceneQuery
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::Query)> {
      .name = "query",
      .full_name = "Scene:query",
      .parameters = { "self", "pattern" },
      .comment = "The nodes whose path fits a pattern: `Quay/Lamp`, `Quay/*/Lamp` for one name in between, or `**/Crate` for any depth. Nothing is searched until the query is asked.",
    };

inline constexpr auto kSceneGetActiveCamera
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::GetActiveCamera)> {
      .name = "active_camera",
      .full_name = "Scene.active_camera",
      .parameters = { "self" },
      .comment = "The node through which the scene is seen, or nil when there is none. `set_active_camera` changes it.",
    };

inline constexpr auto kSceneSetActiveCamera
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::SetActiveCamera)> {
      .name = "set_active_camera",
      .full_name = "Scene:set_active_camera",
      .parameters = { "self", "node" },
      .comment = "Shows the scene through the camera of a node. Refused when it has none.",
    };

inline constexpr auto kSceneOn
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::On)> {
      .name = "on",
      .full_name = "Scene:on",
      .parameters = { "self", "message", "callback", "options" },
      .comment = "Calls `callback` when anything in the scene says this. It gets the values of the message, and the node that has said it.",
    };

inline constexpr auto kSceneOnce
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::Once)> {
      .name = "once",
      .full_name = "Scene:once",
      .parameters = { "self", "message", "callback", "options" },
      .comment = "Calls `callback` the next time that anything in the scene says this, and never again.",
    };

inline constexpr auto kSceneGetEnvironment
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::GetEnvironment)> {
      .name = "environment",
      .full_name = "Scene.environment",
      .parameters = { "self" },
      .comment = "What makes the sky and the air, such as the fog.",
    };

//! What `Scene.h` declares.
struct SceneScene {
  static constexpr const char* kPath = "";
  static constexpr auto kMembers = std::tuple {
    Constant<kOxygenScene> {},
    Function<kSceneCreate> {},
    Function<kSceneCopy> {},
    Function<kSceneDestroy> {},
    Function<kSceneQuery> {},
    Property<kSceneGetActiveCamera> {},
    Function<kSceneSetActiveCamera> {},
    Function<kSceneOn> {},
    Function<kSceneOnce> {},
    Property<kSceneGetEnvironment> {},
  };
};

} // namespace oxygen::scripting::api
