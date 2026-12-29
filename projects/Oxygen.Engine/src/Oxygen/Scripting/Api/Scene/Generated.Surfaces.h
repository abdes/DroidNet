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

inline constexpr auto kSceneSurfaceSelectionSetTint
  = FunctionNames<For<oxygen::scripting::api::scene::SurfaceSelection &>(&oxygen::scripting::api::scene::SetTint)> {
      .name = "tint",
      .full_name = "SurfaceSelection.tint",
      .parameters = { "self", "tint" },
      .comment = "Colors the surfaces: what their materials show is multiplied with this. Each part is from 0 to 1. White, `vector.one`, changes nothing, and nothing gets brighter than it was: for that there is `glow`. It lies on top of the material, and stays when this is another one.",
    };

inline constexpr auto kSceneSurfaceSelectionSetGlow
  = FunctionNames<For<oxygen::scripting::api::scene::SurfaceSelection &>(&oxygen::scripting::api::scene::SetGlow)> {
      .name = "glow",
      .full_name = "SurfaceSelection.glow",
      .parameters = { "self", "glow" },
      .comment = "Lets the surfaces give off light in addition to their materials. Each part is 0 or more, in the unit of the emission of a material: 1 is bright, and 5 dazzles. Black, `vector.zero`, changes nothing. It lights nothing else.",
    };

inline constexpr auto kSceneSurfaceSelectionSetOpacity
  = FunctionNames<For<oxygen::scripting::api::scene::SurfaceSelection &>(&oxygen::scripting::api::scene::SetOpacity)> {
      .name = "opacity",
      .full_name = "SurfaceSelection.opacity",
      .parameters = { "self", "opacity" },
      .comment = "How much of the surfaces is there, from 0 to 1. At 1 nothing changes. Below, they dissolve in a fine pattern, and their shadow with them. What is transparent already gets clearer. At 0 nothing is seen, and all of it still moves, collides and runs its scripts.",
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

inline constexpr auto kSceneSurfaceGetTint
  = FunctionNames<For<const oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::GetTint)> {
      .name = "tint",
      .full_name = "Surface.tint",
      .parameters = { "self" },
      .comment = "What the color of its material is multiplied with. It begins white, which changes nothing.",
    };

inline constexpr auto kSceneSurfaceSetTint
  = FunctionNames<For<oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::SetTint)> {
      .name = "tint",
      .full_name = "Surface.tint",
      .parameters = { "self", "tint" },
      .comment = "Colors it. Each part is from 0 to 1.",
    };

inline constexpr auto kSceneSurfaceGetGlow
  = FunctionNames<For<const oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::GetGlow)> {
      .name = "glow",
      .full_name = "Surface.glow",
      .parameters = { "self" },
      .comment = "The light that it gives off in addition to its material. It begins black, which changes nothing.",
    };

inline constexpr auto kSceneSurfaceSetGlow
  = FunctionNames<For<oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::SetGlow)> {
      .name = "glow",
      .full_name = "Surface.glow",
      .parameters = { "self", "glow" },
      .comment = "Lets it glow. Each part is 0 or more.",
    };

inline constexpr auto kSceneSurfaceGetOpacity
  = FunctionNames<For<const oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::GetOpacity)> {
      .name = "opacity",
      .full_name = "Surface.opacity",
      .parameters = { "self" },
      .comment = "How much of it is there. It begins at 1, which is all of it.",
    };

inline constexpr auto kSceneSurfaceSetOpacity
  = FunctionNames<For<oxygen::scripting::api::scene::Surface &>(&oxygen::scripting::api::scene::SetOpacity)> {
      .name = "opacity",
      .full_name = "Surface.opacity",
      .parameters = { "self", "opacity" },
      .comment = "Dissolves it, or brings it back, from 0 to 1.",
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
    WriteOnlyProperty<kSceneSurfaceSelectionSetTint> {},
    WriteOnlyProperty<kSceneSurfaceSelectionSetGlow> {},
    WriteOnlyProperty<kSceneSurfaceSelectionSetOpacity> {},
    Property<kSceneSurfaceGetNode> {},
    Property<kSceneSurfaceGetId> {},
    Property<kSceneSurfaceGetName> {},
    Property<kSceneSurfaceGetMaterial, kSceneSurfaceSetMaterial> {},
    Property<kSceneSurfaceGetVisible, kSceneSurfaceSetVisible> {},
    Property<kSceneSurfaceGetCastsShadows, kSceneSurfaceSetCastsShadows> {},
    Property<kSceneSurfaceGetTint, kSceneSurfaceSetTint> {},
    Property<kSceneSurfaceGetGlow, kSceneSurfaceSetGlow> {},
    Property<kSceneSurfaceGetOpacity, kSceneSurfaceSetOpacity> {},
  };
};

} // namespace oxygen::scripting::api
