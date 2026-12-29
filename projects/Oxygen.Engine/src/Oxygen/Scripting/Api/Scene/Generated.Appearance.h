//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Appearance.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Appearance.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

template <> struct Fields<oxygen::scripting::api::scene::WorldBounds> {
  using Settings = oxygen::scripting::api::scene::WorldBounds;
  static constexpr const char* kName = "WorldBounds";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::min> { "min",
      "The corner with the least coordinates." },
    Field<&Settings::max> { "max",
      "The corner with the largest coordinates." },
    Field<&Settings::center> { "center",
      "The middle of the box." },
  };
};

template <> struct Words<oxygen::scripting::api::scene::LodPolicyKind> {
  using Choice = oxygen::scripting::api::scene::LodPolicyKind;
  static constexpr const char* kName = "LodPolicyKind";
  static constexpr auto kAll = std::array {
    Word { "fixed", Choice::kFixed },
    Word { "distance", Choice::kDistance },
    Word { "screen_space_error", Choice::kScreenSpaceError },
  };
};

template <> struct Fields<oxygen::scripting::api::scene::LodPolicy> {
  using Settings = oxygen::scripting::api::scene::LodPolicy;
  static constexpr const char* kName = "LodPolicy";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::kind> { "kind",
      "`fixed` always draws one level. `distance` goes by the distance to the camera, and `screen_space_error` by the size in the picture." },
    Field<&Settings::index> { "index",
      "For `fixed`: the level. It is 1 when it is left out." },
    Field<&Settings::thresholds> { "thresholds",
      "For `distance`: where each level ends, in radii of the geometry. The numbers rise." },
    Field<&Settings::hysteresis_ratio> { "hysteresis_ratio",
      "For `distance`: how far around a border both levels are right, as a part of the distance. It keeps a node at a border from changing in each frame." },
    Field<&Settings::enter_finer_sse> { "enter_finer_sse",
      "For `screen_space_error`: from which radius on, in pixels, the finer level comes back. The numbers fall." },
    Field<&Settings::exit_coarser_sse> { "exit_coarser_sse",
      "For `screen_space_error`: down to which radius, in pixels, a level stays. The numbers fall." },
  };
};

inline constexpr auto kSceneSceneNodeGetGeometry
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetGeometry)> {
      .name = "geometry",
      .full_name = "SceneNode.geometry",
      .parameters = { "self" },
      .comment = "What the node shows, or nil when it shows nothing.",
    };

inline constexpr auto kSceneSceneNodeSetGeometry
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetGeometry)> {
      .name = "geometry",
      .full_name = "SceneNode.geometry",
      .parameters = { "self", "geometry" },
      .comment = "Shows a simple form such as \"sphere\", or a geometry that is loaded. Nil shows nothing any more.",
    };

inline constexpr auto kSceneSceneNodeGetWorldBounds
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetWorldBounds)> {
      .name = "world_bounds",
      .full_name = "SceneNode.world_bounds",
      .parameters = { "self" },
      .comment = "The room that the node takes in the world with all below it, as of the last update. Nil when nothing of it shows a geometry, or no update has seen it yet.",
    };

inline constexpr auto kSceneSceneNodeGetVisible
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetVisible)> {
      .name = "visible",
      .full_name = "SceneNode.visible",
      .parameters = { "self" },
      .comment = "Whether the node is drawn. `true` or `false` is for the node, and for all below it that has nothing set itself. `nil` sets nothing: the node follows its parent. What is hidden still moves, collides and runs its scripts.",
    };

inline constexpr auto kSceneSceneNodeSetVisible
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetVisible)> {
      .name = "visible",
      .full_name = "SceneNode.visible",
      .parameters = { "self", "visible" },
      .comment = "Shows or hides the node, or has it follow its parent.",
    };

inline constexpr auto kSceneSceneNodeGetCastsShadows
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetCastsShadows)> {
      .name = "casts_shadows",
      .full_name = "SceneNode.casts_shadows",
      .parameters = { "self" },
      .comment = "Whether the node throws shadows. `true` or `false` is for the node, and for all below it that has nothing set itself. `nil` sets nothing: the node follows its parent.",
    };

inline constexpr auto kSceneSceneNodeSetCastsShadows
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetCastsShadows)> {
      .name = "casts_shadows",
      .full_name = "SceneNode.casts_shadows",
      .parameters = { "self", "casts_shadows" },
      .comment = "Lets the node throw shadows, or not, or has it follow its parent.",
    };

inline constexpr auto kSceneSceneNodeGetReceivesShadows
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetReceivesShadows)> {
      .name = "receives_shadows",
      .full_name = "SceneNode.receives_shadows",
      .parameters = { "self" },
      .comment = "Whether shadows fall on the node. `true` or `false` is for the node, and for all below it that has nothing set itself. `nil` sets nothing: the node follows its parent.",
    };

inline constexpr auto kSceneSceneNodeSetReceivesShadows
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetReceivesShadows)> {
      .name = "receives_shadows",
      .full_name = "SceneNode.receives_shadows",
      .parameters = { "self", "receives_shadows" },
      .comment = "Lets shadows fall on the node, or not, or has it follow its parent.",
    };

inline constexpr auto kSceneSceneNodeGetOutline
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetOutline)> {
      .name = "outline",
      .full_name = "SceneNode.outline",
      .parameters = { "self" },
      .comment = "The color of a line around the node and all below it, or `nil` for none. Each part is from 0 to 1. The line is dimmed where something else is in front. One that has nothing set itself belongs to the line of the node above it, so one line goes around the whole thing.",
    };

inline constexpr auto kSceneSceneNodeSetOutline
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetOutline)> {
      .name = "outline",
      .full_name = "SceneNode.outline",
      .parameters = { "self", "color" },
      .comment = "Draws a line around the node, or takes it away with `nil`.",
    };

inline constexpr auto kSceneSceneNodeGetSilhouette
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetSilhouette)> {
      .name = "silhouette",
      .full_name = "SceneNode.silhouette",
      .parameters = { "self" },
      .comment = "The color in which the node and all below it are seen through what hides them, or `nil` for not at all. Each part is from 0 to 1. In the open, nothing is seen of it. One that has nothing set itself belongs to the silhouette of the node above it.",
    };

inline constexpr auto kSceneSceneNodeSetSilhouette
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetSilhouette)> {
      .name = "silhouette",
      .full_name = "SceneNode.silhouette",
      .parameters = { "self", "color" },
      .comment = "Shows the node through what hides it, or no longer with `nil`.",
    };

inline constexpr auto kSceneSceneNodeGetLodCount
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetLodCount)> {
      .name = "lod_count",
      .full_name = "SceneNode.lod_count",
      .parameters = { "self" },
      .comment = "How many levels of detail the geometry has. Zero when there is none.",
    };

inline constexpr auto kSceneSceneNodeGetLodPolicy
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetLodPolicy)> {
      .name = "lod_policy",
      .full_name = "SceneNode.lod_policy",
      .parameters = { "self" },
      .comment = "How the level of detail is chosen. It begins as the scene has set it, or as the geometry says. It is `nil` when the node shows nothing, and cannot be set to `nil`.",
    };

inline constexpr auto kSceneSceneNodeSetLodPolicy
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::SetLodPolicy)> {
      .name = "lod_policy",
      .full_name = "SceneNode.lod_policy",
      .parameters = { "self", "policy" },
      .comment = "Chooses the level of detail in another way.",
    };

//! What `Appearance.h` declares.
struct SceneAppearance {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Property<kSceneSceneNodeGetGeometry, kSceneSceneNodeSetGeometry> {},
    Property<kSceneSceneNodeGetWorldBounds> {},
    Property<kSceneSceneNodeGetVisible, kSceneSceneNodeSetVisible> {},
    Property<kSceneSceneNodeGetCastsShadows, kSceneSceneNodeSetCastsShadows> {},
    Property<kSceneSceneNodeGetReceivesShadows, kSceneSceneNodeSetReceivesShadows> {},
    Property<kSceneSceneNodeGetOutline, kSceneSceneNodeSetOutline> {},
    Property<kSceneSceneNodeGetSilhouette, kSceneSceneNodeSetSilhouette> {},
    Property<kSceneSceneNodeGetLodCount> {},
    Property<kSceneSceneNodeGetLodPolicy, kSceneSceneNodeSetLodPolicy> {},
  };
};

} // namespace oxygen::scripting::api
