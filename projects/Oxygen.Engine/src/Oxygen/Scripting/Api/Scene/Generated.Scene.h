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

inline constexpr auto kOxygenScene
  = ConstantNames<&oxygen::scripting::api::kScene> {
      .name = "scene",
      .comment = "The scene that runs.",
    };

inline constexpr auto kSceneCreate
  = FunctionNames<For<const oxygen::scripting::api::Scene &>(&oxygen::scripting::api::Create)> {
      .name = "create",
      .full_name = "Scene:create",
      .parameters = { "self", "name", "parent" },
      .comment = "Makes a node with nothing on it, below `parent`, or as a root when there is none. Nil when the parent is gone.",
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
    Function<kSceneDestroy> {},
    Function<kSceneQuery> {},
    Property<kSceneGetActiveCamera> {},
    Function<kSceneSetActiveCamera> {},
    Property<kSceneGetEnvironment> {},
  };
};

} // namespace oxygen::scripting::api
