//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Nodes.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Nodes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

template <> struct Fields<oxygen::scripting::api::scene::SceneNodeRuntimeId> {
  using Settings = oxygen::scripting::api::scene::SceneNodeRuntimeId;
  static constexpr const char* kName = "SceneNodeRuntimeId";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::scene_id> { "scene_id",
      "The scene that the node belongs to." },
    Field<&Settings::node_index> { "node_index",
      "Its place in the scene." },
  };
};

inline constexpr auto kSceneSceneNodeIsAlive
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::IsAlive)> {
      .name = "is_alive",
      .full_name = "SceneNode:is_alive",
      .parameters = { "self" },
      .comment = "Whether the node is still in its scene.",
    };

inline constexpr auto kSceneSceneNodeGetRuntimeId
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetRuntimeId)> {
      .name = "runtime_id",
      .full_name = "SceneNode.runtime_id",
      .parameters = { "self" },
      .comment = "Two numbers that tell nodes apart in a log.",
    };

inline constexpr auto kSceneSceneNodeGetName
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetName)> {
      .name = "name",
      .full_name = "SceneNode.name",
      .parameters = { "self" },
      .comment = "The name of the node. Several nodes can have the same.",
    };

inline constexpr auto kSceneSceneNodeSetName
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetName)> {
      .name = "name",
      .full_name = "SceneNode.name",
      .parameters = { "self", "name" },
      .comment = "Gives the node another name.",
    };

inline constexpr auto kSceneSceneNodeGetParent
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetParent)> {
      .name = "parent",
      .full_name = "SceneNode.parent",
      .parameters = { "self" },
      .comment = "The node that it hangs on, or nil for a root of the scene. `set_parent` changes it. To find what hangs on a node, use a query with a scope.",
    };

inline constexpr auto kSceneSceneNodeSetParent
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetParent)> {
      .name = "set_parent",
      .full_name = "SceneNode:set_parent",
      .parameters = { "self", "parent", "keep_place" },
      .comment = "Hangs the node, with all below it, on `parent`, or makes it a root of the scene when `parent` is nil. It stays where it is in the world, unless `keep_place` is false: then it keeps its local place. Refused when `parent` hangs below the node.",
    };

inline constexpr auto kSceneSceneNodeGetLocalPosition
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetLocalPosition)> {
      .name = "local_position",
      .full_name = "SceneNode.local_position",
      .parameters = { "self" },
      .comment = "The position, seen from the parent.",
    };

inline constexpr auto kSceneSceneNodeSetLocalPosition
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetLocalPosition)> {
      .name = "local_position",
      .full_name = "SceneNode.local_position",
      .parameters = { "self", "position" },
      .comment = "Moves the node to a position, seen from the parent.",
    };

inline constexpr auto kSceneSceneNodeGetLocalRotation
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetLocalRotation)> {
      .name = "local_rotation",
      .full_name = "SceneNode.local_rotation",
      .parameters = { "self" },
      .comment = "The rotation, seen from the parent.",
    };

inline constexpr auto kSceneSceneNodeSetLocalRotation
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetLocalRotation)> {
      .name = "local_rotation",
      .full_name = "SceneNode.local_rotation",
      .parameters = { "self", "rotation" },
      .comment = "Turns the node to a rotation, seen from the parent.",
    };

inline constexpr auto kSceneSceneNodeGetLocalScale
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetLocalScale)> {
      .name = "local_scale",
      .full_name = "SceneNode.local_scale",
      .parameters = { "self" },
      .comment = "The scale, seen from the parent.",
    };

inline constexpr auto kSceneSceneNodeSetLocalScale
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetLocalScale)> {
      .name = "local_scale",
      .full_name = "SceneNode.local_scale",
      .parameters = { "self", "scale" },
      .comment = "Gives the node a scale, seen from the parent.",
    };

inline constexpr auto kSceneSceneNodeSetLocalTransform
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetLocalTransform)> {
      .name = "set_local_transform",
      .full_name = "SceneNode:set_local_transform",
      .parameters = { "self", "position", "rotation", "scale" },
      .comment = "Sets position, rotation and scale together.",
    };

inline constexpr auto kSceneSceneNodeTeleport
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::Teleport)> {
      .name = "teleport",
      .full_name = "SceneNode:teleport",
      .parameters = { "self", "position", "rotation" },
      .comment = "Puts the node somewhere without a way there: it pushes nothing in between, and is at rest. Without `rotation` it keeps its own.",
    };

inline constexpr auto kSceneSceneNodeTranslate
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::Translate)> {
      .name = "translate",
      .full_name = "SceneNode:translate",
      .parameters = { "self", "offset", "local_space" },
      .comment = "Moves the node along its own axes, or along those of its parent when `local_space` is false.",
    };

inline constexpr auto kSceneSceneNodeRotate
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::Rotate)> {
      .name = "rotate",
      .full_name = "SceneNode:rotate",
      .parameters = { "self", "delta", "local_space" },
      .comment = "Turns the node around its own axes, or around those of its parent when `local_space` is false.",
    };

inline constexpr auto kSceneSceneNodeScaleBy
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::ScaleBy)> {
      .name = "scale_by",
      .full_name = "SceneNode:scale_by",
      .parameters = { "self", "factor" },
      .comment = "Multiplies the scale of the node.",
    };

inline constexpr auto kSceneSceneNodeLookAt
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::LookAt)> {
      .name = "look_at",
      .full_name = "SceneNode:look_at",
      .parameters = { "self", "target", "up" },
      .comment = "Turns the node to a point in the world, as seen from its place in the last update. False when it has none yet.",
    };

inline constexpr auto kSceneSceneNodeGetWorldPosition
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetWorldPosition)> {
      .name = "world_position",
      .full_name = "SceneNode.world_position",
      .parameters = { "self" },
      .comment = "The position in the world, as of the last update. Nil for a node that no update has seen yet.",
    };

inline constexpr auto kSceneSceneNodeGetWorldRotation
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetWorldRotation)> {
      .name = "world_rotation",
      .full_name = "SceneNode.world_rotation",
      .parameters = { "self" },
      .comment = "The rotation in the world, as of the last update. Nil for a node that no update has seen yet.",
    };

inline constexpr auto kSceneSceneNodeGetWorldScale
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetWorldScale)> {
      .name = "world_scale",
      .full_name = "SceneNode.world_scale",
      .parameters = { "self" },
      .comment = "The scale in the world, as of the last update. Nil for a node that no update has seen yet.",
    };

//! What `Nodes.h` declares.
struct SceneNodes {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Function<kSceneSceneNodeIsAlive> {},
    Property<kSceneSceneNodeGetRuntimeId> {},
    Property<kSceneSceneNodeGetName, kSceneSceneNodeSetName> {},
    Property<kSceneSceneNodeGetParent> {},
    Function<kSceneSceneNodeSetParent> {},
    Property<kSceneSceneNodeGetLocalPosition, kSceneSceneNodeSetLocalPosition> {},
    Property<kSceneSceneNodeGetLocalRotation, kSceneSceneNodeSetLocalRotation> {},
    Property<kSceneSceneNodeGetLocalScale, kSceneSceneNodeSetLocalScale> {},
    Function<kSceneSceneNodeSetLocalTransform> {},
    Function<kSceneSceneNodeTeleport> {},
    Function<kSceneSceneNodeTranslate> {},
    Function<kSceneSceneNodeRotate> {},
    Function<kSceneSceneNodeScaleBy> {},
    Function<kSceneSceneNodeLookAt> {},
    Property<kSceneSceneNodeGetWorldPosition> {},
    Property<kSceneSceneNodeGetWorldRotation> {},
    Property<kSceneSceneNodeGetWorldScale> {},
  };
};

} // namespace oxygen::scripting::api
