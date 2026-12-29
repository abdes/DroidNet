//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Surfaces.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Surfaces.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kSceneSceneNodeSurfaces, 0>,
  "'self' of Surfaces is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSurfaces, 1>,
  "'material' of Surfaces is a MayLeaveOut<MaterialChoice>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSurfaces>,
  "Surfaces returns a Result<SurfaceSelection, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionAll, 0>,
  "'self' of All is a SurfaceSelection, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSelectionAll>,
  "All returns a std::vector<Surface>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetMaterial, 0>,
  "'self' of SetMaterial is a SurfaceSelection, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetMaterial, 1>,
  "'material' of SetMaterial is a MaterialChoice, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSelectionSetMaterial>,
  "SetMaterial returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetVisible, 0>,
  "'self' of SetVisible is a SurfaceSelection, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetVisible, 1>,
  "'visible' of SetVisible is a bool, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSelectionSetVisible>,
  "SetVisible returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetCastsShadows, 0>,
  "'self' of SetCastsShadows is a SurfaceSelection, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetCastsShadows, 1>,
  "'casts_shadows' of SetCastsShadows is a bool, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSelectionSetCastsShadows>,
  "SetCastsShadows returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetTint, 0>,
  "'self' of SetTint is a SurfaceSelection, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetTint, 1>,
  "'tint' of SetTint is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSelectionSetTint>,
  "SetTint returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetGlow, 0>,
  "'self' of SetGlow is a SurfaceSelection, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetGlow, 1>,
  "'glow' of SetGlow is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSelectionSetGlow>,
  "SetGlow returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetOpacity, 0>,
  "'self' of SetOpacity is a SurfaceSelection, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSelectionSetOpacity, 1>,
  "'opacity' of SetOpacity is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSelectionSetOpacity>,
  "SetOpacity returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceGetNode, 0>,
  "'self' of GetNode is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceGetNode>,
  "GetNode returns a WhileThere<SceneNode>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceGetId, 0>,
  "'self' of GetId is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceGetId>,
  "GetId returns a WhileThere<std::string>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceGetName, 0>,
  "'self' of GetName is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceGetName>,
  "GetName returns a WhileThere<std::string>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceGetMaterial, 0>,
  "'self' of GetMaterial is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceGetMaterial>,
  "GetMaterial returns a WhileThere<MaterialPtr>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetMaterial, 0>,
  "'self' of SetMaterial is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetMaterial, 1>,
  "'material' of SetMaterial is a MaterialChoice, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSetMaterial>,
  "SetMaterial returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceGetVisible, 0>,
  "'self' of GetVisible is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceGetVisible>,
  "GetVisible returns a WhileThere<bool>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetVisible, 0>,
  "'self' of SetVisible is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetVisible, 1>,
  "'visible' of SetVisible is a bool, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSetVisible>,
  "SetVisible returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceGetCastsShadows, 0>,
  "'self' of GetCastsShadows is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceGetCastsShadows>,
  "GetCastsShadows returns a WhileThere<bool>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetCastsShadows, 0>,
  "'self' of SetCastsShadows is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetCastsShadows, 1>,
  "'casts_shadows' of SetCastsShadows is a bool, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSetCastsShadows>,
  "SetCastsShadows returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceGetTint, 0>,
  "'self' of GetTint is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceGetTint>,
  "GetTint returns a WhileThere<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetTint, 0>,
  "'self' of SetTint is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetTint, 1>,
  "'tint' of SetTint is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSetTint>,
  "SetTint returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceGetGlow, 0>,
  "'self' of GetGlow is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceGetGlow>,
  "GetGlow returns a WhileThere<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetGlow, 0>,
  "'self' of SetGlow is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetGlow, 1>,
  "'glow' of SetGlow is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSetGlow>,
  "SetGlow returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceGetOpacity, 0>,
  "'self' of GetOpacity is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceGetOpacity>,
  "GetOpacity returns a WhileThere<float>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetOpacity, 0>,
  "'self' of SetOpacity is a Surface, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSurfaceSetOpacity, 1>,
  "'opacity' of SetOpacity is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSurfaceSetOpacity>,
  "SetOpacity returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneSurfaces()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneSurfaces>();
}

} // namespace oxygen::scripting::bindings
