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

static_assert(bridge::IsParameter<api::kSceneCreate, 0>,
  "'self' of Create is a Scene, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCreate, 1>,
  "'name' of Create is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCreate, 2>,
  "'parent' of Create is a std::optional<SceneNode>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneCreate>,
  "Create returns a std::optional<SceneNode>, which scripts cannot get. Use a type that has a conversion, or write one");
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
