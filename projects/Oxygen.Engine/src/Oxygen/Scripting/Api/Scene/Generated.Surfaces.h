//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Surfaces.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Surfaces.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kSceneSceneNodeSurfaces
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::Surfaces)> {
      .name = "surfaces",
      .full_name = "SceneNode:surfaces",
      .parameters = { "self", "material" },
      .comment = "The surfaces of the node and of all below it. With a material, only those that wear it now. What is set on them holds for all.",
    };

inline constexpr auto kSceneSurfaceSelectionAll
  = FunctionNames<For<const oxygen::scripting::api::scene::SurfaceSelection &>(&oxygen::scripting::api::scene::All)> {
      .name = "all",
      .full_name = "SurfaceSelection:all",
      .parameters = { "self" },
      .comment = "Each surface, to look at it or to treat it differently from the others.",
    };

inline constexpr auto kSceneSurfaceSelectionSetMaterial
  = FunctionNames<For<oxygen::scripting::api::scene::SurfaceSelection &>(&oxygen::scripting::api::scene::SetMaterial)> {
      .name = "material",
      .full_name = "SurfaceSelection.material",
      .parameters = { "self", "material" },
      .comment = "Puts a material on the surfaces. It cannot be `nil`: a surface always wears one. To put back what they wear now, read it from each of `all()` first.",
    };

inline constexpr auto kSceneSurfaceSelectionSetVisible
  = FunctionNames<For<oxygen::scripting::api::scene::SurfaceSelection &>(&oxygen::scripting::api::scene::SetVisible)> {
      .name = "visible",
      .full_name = "SurfaceSelection.visible",
      .parameters = { "self", "visible" },
      .comment = "Shows or hides the surfaces, with `true` or `false`.",
    };

inline constexpr auto kSceneSurfaceSelectionSetCastsShadows
  = FunctionNames<For<oxygen::scripting::api::scene::SurfaceSelection &>(&oxygen::scripting::api::scene::SetCastsShadows)> {
      .name = "casts_shadows",
      .full_name = "SurfaceSelection.casts_shadows",
      .parameters = { "self", "casts_shadows" },
      .comment = "Lets the surfaces throw shadows, or not, with `true` or `false`.",
    };

inline constexpr auto kSceneSurfaceGetNode
  = FunctionNames<For<const oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::GetNode)> {
      .name = "node",
      .full_name = "Surface.node",
      .parameters = { "self" },
      .comment = "The node that shows it.",
    };

inline constexpr auto kSceneSurfaceGetId
  = FunctionNames<For<const oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::GetId)> {
      .name = "id",
      .full_name = "Surface.id",
      .parameters = { "self" },
      .comment = "What tells it apart from the others of its geometry. It stays when the model is imported again.",
    };

inline constexpr auto kSceneSurfaceGetName
  = FunctionNames<For<const oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::GetName)> {
      .name = "name",
      .full_name = "Surface.name",
      .parameters = { "self" },
      .comment = "What it is called, for people to read. It comes from the file of the model: it can be empty, and several can have the same.",
    };

inline constexpr auto kSceneSurfaceGetMaterial
  = FunctionNames<For<const oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::GetMaterial)> {
      .name = "material",
      .full_name = "Surface.material",
      .parameters = { "self" },
      .comment = "The material that it wears. It begins with the one that the scene has put on it, or else that of the model. To paint it for a while, read this first, and set it again later. It cannot be set to `nil`.",
    };

inline constexpr auto kSceneSurfaceSetMaterial
  = FunctionNames<For<oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::SetMaterial)> {
      .name = "material",
      .full_name = "Surface.material",
      .parameters = { "self", "material" },
      .comment = "Puts another material on it.",
    };

inline constexpr auto kSceneSurfaceGetVisible
  = FunctionNames<For<const oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::GetVisible)> {
      .name = "visible",
      .full_name = "Surface.visible",
      .parameters = { "self" },
      .comment = "Whether it is drawn when its node is: `true` or `false`.",
    };

inline constexpr auto kSceneSurfaceSetVisible
  = FunctionNames<For<oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::SetVisible)> {
      .name = "visible",
      .full_name = "Surface.visible",
      .parameters = { "self", "visible" },
      .comment = "Shows or hides it.",
    };

inline constexpr auto kSceneSurfaceGetCastsShadows
  = FunctionNames<For<const oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::GetCastsShadows)> {
      .name = "casts_shadows",
      .full_name = "Surface.casts_shadows",
      .parameters = { "self" },
      .comment = "Whether it throws shadows when its node does: `true` or `false`. One that is hidden throws none.",
    };

inline constexpr auto kSceneSurfaceSetCastsShadows
  = FunctionNames<For<oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::SetCastsShadows)> {
      .name = "casts_shadows",
      .full_name = "Surface.casts_shadows",
      .parameters = { "self", "casts_shadows" },
      .comment = "Lets it throw shadows, or not.",
    };

//! What `Surfaces.h` declares.
struct SceneSurfaces {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Function<kSceneSceneNodeSurfaces> {},
    Function<kSceneSurfaceSelectionAll> {},
    WriteOnlyProperty<kSceneSurfaceSelectionSetMaterial> {},
    WriteOnlyProperty<kSceneSurfaceSelectionSetVisible> {},
    WriteOnlyProperty<kSceneSurfaceSelectionSetCastsShadows> {},
    Property<kSceneSurfaceGetNode> {},
    Property<kSceneSurfaceGetId> {},
    Property<kSceneSurfaceGetName> {},
    Property<kSceneSurfaceGetMaterial, kSceneSurfaceSetMaterial> {},
    Property<kSceneSurfaceGetVisible, kSceneSurfaceSetVisible> {},
    Property<kSceneSurfaceGetCastsShadows, kSceneSurfaceSetCastsShadows> {},
  };
};

} // namespace oxygen::scripting::api
