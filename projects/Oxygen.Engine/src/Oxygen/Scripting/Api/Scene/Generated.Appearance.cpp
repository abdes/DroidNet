//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Appearance.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Appearance.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::WorldBounds::min)>,
  "WorldBounds::min is a Vec3, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::WorldBounds::max)>,
  "WorldBounds::max is a Vec3, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::WorldBounds::center)>,
  "WorldBounds::center is a Vec3, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::LodPolicy::kind)>,
  "LodPolicy::kind is a LodPolicyKind, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::LodPolicy::index)>,
  "LodPolicy::index is a std::optional<std::uint32_t>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::LodPolicy::thresholds)>,
  "LodPolicy::thresholds is a std::optional<std::vector<float>>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::LodPolicy::hysteresis_ratio)>,
  "LodPolicy::hysteresis_ratio is a std::optional<float>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::LodPolicy::enter_finer_sse)>,
  "LodPolicy::enter_finer_sse is a std::optional<std::vector<float>>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::LodPolicy::exit_coarser_sse)>,
  "LodPolicy::exit_coarser_sse is a std::optional<std::vector<float>>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetGeometry, 0>,
  "'self' of GetGeometry is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetGeometry>,
  "GetGeometry returns a std::optional<GeometryPtr>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetGeometry, 0>,
  "'self' of SetGeometry is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetGeometry, 1>,
  "'geometry' of SetGeometry is a std::optional<GeometryChoice>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetGeometry>,
  "SetGeometry returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetWorldBounds, 0>,
  "'self' of GetWorldBounds is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetWorldBounds>,
  "GetWorldBounds returns a std::optional<WorldBounds>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetVisible, 0>,
  "'self' of GetVisible is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetVisible>,
  "GetVisible returns a WhileThere<bool>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetVisible, 0>,
  "'self' of SetVisible is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetVisible, 1>,
  "'visible' of SetVisible is a std::optional<bool>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetVisible>,
  "SetVisible returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetCastsShadows, 0>,
  "'self' of GetCastsShadows is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetCastsShadows>,
  "GetCastsShadows returns a WhileThere<bool>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetCastsShadows, 0>,
  "'self' of SetCastsShadows is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetCastsShadows, 1>,
  "'casts_shadows' of SetCastsShadows is a std::optional<bool>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetCastsShadows>,
  "SetCastsShadows returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetReceivesShadows, 0>,
  "'self' of GetReceivesShadows is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetReceivesShadows>,
  "GetReceivesShadows returns a WhileThere<bool>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetReceivesShadows, 0>,
  "'self' of SetReceivesShadows is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetReceivesShadows, 1>,
  "'receives_shadows' of SetReceivesShadows is a std::optional<bool>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetReceivesShadows>,
  "SetReceivesShadows returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetOutline, 0>,
  "'self' of GetOutline is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetOutline>,
  "GetOutline returns a std::optional<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetOutline, 0>,
  "'self' of SetOutline is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetOutline, 1>,
  "'color' of SetOutline is a std::optional<Vec3>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetOutline>,
  "SetOutline returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetSilhouette, 0>,
  "'self' of GetSilhouette is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetSilhouette>,
  "GetSilhouette returns a std::optional<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetSilhouette, 0>,
  "'self' of SetSilhouette is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetSilhouette, 1>,
  "'color' of SetSilhouette is a std::optional<Vec3>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetSilhouette>,
  "SetSilhouette returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetLodCount, 0>,
  "'self' of GetLodCount is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetLodCount>,
  "GetLodCount returns a WhileThere<std::uint32_t>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetLodPolicy, 0>,
  "'self' of GetLodPolicy is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetLodPolicy>,
  "GetLodPolicy returns a std::optional<LodPolicy>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLodPolicy, 0>,
  "'self' of SetLodPolicy is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLodPolicy, 1>,
  "'policy' of SetLodPolicy is a LodPolicy, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetLodPolicy>,
  "SetLodPolicy returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneAppearance()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneAppearance>();
}

} // namespace oxygen::scripting::bindings
