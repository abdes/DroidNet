//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Scene.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Scene.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeSettings::parent)>,
  "NodeSettings::parent is a std::optional<oxygen::scene::SceneNode>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeSettings::local_position)>,
  "NodeSettings::local_position is a std::optional<Vec3>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeSettings::local_rotation)>,
  "NodeSettings::local_rotation is a std::optional<Quat>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeSettings::local_scale)>,
  "NodeSettings::local_scale is a std::optional<Vec3>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeSettings::geometry)>,
  "NodeSettings::geometry is a std::optional<GeometryChoice>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeSettings::material)>,
  "NodeSettings::material is a std::optional<MaterialChoice>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::NodeSettings::visible)>,
  "NodeSettings::visible is a std::optional<bool>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::CopySettings::name)>,
  "CopySettings::name is a std::optional<std::string>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::CopySettings::node)>,
  "CopySettings::node is a NodeSettings, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsParameter<api::kSceneCreate, 0>,
  "'self' of Create is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCreate, 1>,
  "'name' of Create is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCreate, 2>,
  "'settings' of Create is a std::optional<scene::NodeSettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneCreate>,
  "Create returns a Result<std::optional<SceneNode>, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCopy, 0>,
  "'self' of Copy is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCopy, 1>,
  "'node' of Copy is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCopy, 2>,
  "'settings' of Copy is a std::optional<scene::CopySettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneCopy>,
  "Copy returns a Result<std::optional<SceneNode>, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneDestroy, 0>,
  "'self' of Destroy is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneDestroy, 1>,
  "'node' of Destroy is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneDestroy>,
  "Destroy returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneQuery, 0>,
  "'self' of Query is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneQuery, 1>,
  "'pattern' of Query is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneQuery>,
  "Query returns a scene::SceneQuery, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneGetActiveCamera, 0>,
  "'self' of GetActiveCamera is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneGetActiveCamera>,
  "GetActiveCamera returns a std::optional<SceneNode>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSetActiveCamera, 0>,
  "'self' of SetActiveCamera is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSetActiveCamera, 1>,
  "'node' of SetActiveCamera is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSetActiveCamera>,
  "SetActiveCamera returns a Result<void, Refusal>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneOn, 0>,
  "'self' of On is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneOn, 1>,
  "'message' of On is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneOn, 2>,
  "'callback' of On is a MessageCallback, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneOn, 3>,
  "'options' of On is a std::optional<ListenOptions>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneOn>,
  "On returns a Result<events::EventConnection, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneOnce, 0>,
  "'self' of Once is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneOnce, 1>,
  "'message' of Once is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneOnce, 2>,
  "'callback' of Once is a MessageCallback, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneOnce, 3>,
  "'options' of Once is a std::optional<ListenOptions>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneOnce>,
  "Once returns a Result<events::EventConnection, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneGetEnvironment, 0>,
  "'self' of GetEnvironment is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneGetEnvironment>,
  "GetEnvironment returns a SceneEnvironment, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneScene()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneScene>();
}

} // namespace oxygen::scripting::bindings
