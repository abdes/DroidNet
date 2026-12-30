//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Scripts.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Scripts.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeScriptSettings::params)>,
  "NodeScriptSettings::params is a std::optional<GivenParams>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeScriptSettings::execution_order)>,
  "NodeScriptSettings::execution_order is a std::optional<std::int32_t>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeScriptSettings::enabled)>,
  "NodeScriptSettings::enabled is a std::optional<bool>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsParameter<api::kSceneSceneNodeScripts, 0>,
  "'self' of Scripts is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeScripts, 1>,
  "'asset' of Scripts is a MayLeaveOut<ScriptChoice>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeScripts>,
  "Scripts returns a Result<std::vector<NodeScript>, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAddScript, 0>,
  "'self' of AddScript is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAddScript, 1>,
  "'asset' of AddScript is a ScriptChoice, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAddScript, 2>,
  "'settings' of AddScript is a std::optional<NodeScriptSettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeAddScript>,
  "AddScript returns a Result<NodeScript, Failure>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneNodeScriptRemove, 0>,
  "'self' of Remove is a NodeScript, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneNodeScriptRemove>,
  "Remove returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneNodeScriptIsAlive, 0>,
  "'self' of IsAlive is a NodeScript, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneNodeScriptIsAlive>,
  "IsAlive returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneNodeScriptGetNode, 0>,
  "'self' of GetNode is a NodeScript, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneNodeScriptGetNode>,
  "GetNode returns a WhileThere<SceneNode>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneNodeScriptGetAsset, 0>,
  "'self' of GetAsset is a NodeScript, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneNodeScriptGetAsset>,
  "GetAsset returns a WhileThere<std::string>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneNodeScriptGetExecutionOrder, 0>,
  "'self' of GetExecutionOrder is a NodeScript, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneNodeScriptGetExecutionOrder>,
  "GetExecutionOrder returns a WhileThere<std::int32_t>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneNodeScriptGetEnabled, 0>,
  "'self' of GetEnabled is a NodeScript, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneNodeScriptGetEnabled>,
  "GetEnabled returns a WhileThere<bool>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneNodeScriptSetEnabled, 0>,
  "'self' of SetEnabled is a NodeScript, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneNodeScriptSetEnabled, 1>,
  "'enabled' of SetEnabled is a bool, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneNodeScriptSetEnabled>,
  "SetEnabled returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneNodeScriptGetParams, 0>,
  "'self' of GetParams is a NodeScript, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneNodeScriptGetParams>,
  "GetParams returns a WhileThere<NodeScriptParams>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneScripts()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneScripts>();
}

} // namespace oxygen::scripting::bindings
