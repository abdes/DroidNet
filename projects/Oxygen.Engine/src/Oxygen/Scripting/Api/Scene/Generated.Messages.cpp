//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Messages.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Messages.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kSceneSceneNodeTell, 0>,
  "'self' of Tell is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeTell, 1>,
  "'message' of Tell is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeTell, 2>,
  "'values' of Tell is a std::optional<GivenParams>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeTell, 3>,
  "'options' of Tell is a std::optional<SendOptions>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeTell>,
  "Tell returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOn, 0>,
  "'self' of On is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOn, 1>,
  "'message' of On is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOn, 2>,
  "'callback' of On is a MessageCallback, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOn, 3>,
  "'options' of On is a std::optional<ListenOptions>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeOn>,
  "On returns a Result<events::EventConnection, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOnce, 0>,
  "'self' of Once is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOnce, 1>,
  "'message' of Once is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOnce, 2>,
  "'callback' of Once is a MessageCallback, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOnce, 3>,
  "'options' of Once is a std::optional<ListenOptions>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeOnce>,
  "Once returns a Result<events::EventConnection, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOnChange, 0>,
  "'self' of OnChange is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOnChange, 1>,
  "'state' of OnChange is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOnChange, 2>,
  "'callback' of OnChange is a ChangeCallback, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeOnChange, 3>,
  "'options' of OnChange is a std::optional<ListenOptions>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeOnChange>,
  "OnChange returns a Result<events::EventConnection, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetState, 0>,
  "'self' of GetState is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetState>,
  "GetState returns a NodeState, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeNearestWith, 0>,
  "'self' of NearestWith is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeNearestWith, 1>,
  "'state' of NearestWith is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeNearestWith>,
  "NearestWith returns a std::optional<SceneNode>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneMessages()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneMessages>();
}

} // namespace oxygen::scripting::bindings
