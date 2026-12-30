//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Nodes.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Nodes.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::SceneNodeRuntimeId::scene_id)>,
  "SceneNodeRuntimeId::scene_id is a std::uint32_t, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::scene::SceneNodeRuntimeId::node_index)>,
  "SceneNodeRuntimeId::node_index is a std::uint32_t, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsParameter<api::kSceneSceneNodeIsAlive, 0>,
  "'self' of IsAlive is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeIsAlive>,
  "IsAlive returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetRuntimeId, 0>,
  "'self' of GetRuntimeId is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetRuntimeId>,
  "GetRuntimeId returns a WhileThere<SceneNodeRuntimeId>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetName, 0>,
  "'self' of GetName is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetName>,
  "GetName returns a WhileThere<std::string>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetName, 0>,
  "'self' of SetName is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetName, 1>,
  "'name' of SetName is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetName>,
  "SetName returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetParent, 0>,
  "'self' of GetParent is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetParent>,
  "GetParent returns a std::optional<SceneNode>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetParent, 0>,
  "'self' of SetParent is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetParent, 1>,
  "'parent' of SetParent is a OrNil<SceneNode>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetParent, 2>,
  "'keep_place' of SetParent is a std::optional<bool>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetParent>,
  "SetParent returns a Result<void, Refusal>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetLocalPosition, 0>,
  "'self' of GetLocalPosition is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetLocalPosition>,
  "GetLocalPosition returns a WhileThere<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalPosition, 0>,
  "'self' of SetLocalPosition is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalPosition, 1>,
  "'position' of SetLocalPosition is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetLocalPosition>,
  "SetLocalPosition returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetLocalRotation, 0>,
  "'self' of GetLocalRotation is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetLocalRotation>,
  "GetLocalRotation returns a WhileThere<Quat>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalRotation, 0>,
  "'self' of SetLocalRotation is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalRotation, 1>,
  "'rotation' of SetLocalRotation is a Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetLocalRotation>,
  "SetLocalRotation returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetLocalScale, 0>,
  "'self' of GetLocalScale is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetLocalScale>,
  "GetLocalScale returns a WhileThere<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalScale, 0>,
  "'self' of SetLocalScale is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalScale, 1>,
  "'scale' of SetLocalScale is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetLocalScale>,
  "SetLocalScale returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalTransform, 0>,
  "'self' of SetLocalTransform is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalTransform, 1>,
  "'position' of SetLocalTransform is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalTransform, 2>,
  "'rotation' of SetLocalTransform is a Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeSetLocalTransform, 3>,
  "'scale' of SetLocalTransform is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeSetLocalTransform>,
  "SetLocalTransform returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeTeleport, 0>,
  "'self' of Teleport is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeTeleport, 1>,
  "'position' of Teleport is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeTeleport, 2>,
  "'rotation' of Teleport is a std::optional<Quat>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeTeleport>,
  "Teleport returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeTranslate, 0>,
  "'self' of Translate is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeTranslate, 1>,
  "'offset' of Translate is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeTranslate, 2>,
  "'local_space' of Translate is a std::optional<bool>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeTranslate>,
  "Translate returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeRotate, 0>,
  "'self' of Rotate is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeRotate, 1>,
  "'delta' of Rotate is a Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeRotate, 2>,
  "'local_space' of Rotate is a std::optional<bool>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeRotate>,
  "Rotate returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeScaleBy, 0>,
  "'self' of ScaleBy is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeScaleBy, 1>,
  "'factor' of ScaleBy is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeScaleBy>,
  "ScaleBy returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeLookAt, 0>,
  "'self' of LookAt is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeLookAt, 1>,
  "'target' of LookAt is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeLookAt, 2>,
  "'up' of LookAt is a std::optional<Vec3>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeLookAt>,
  "LookAt returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetWorldPosition, 0>,
  "'self' of GetWorldPosition is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetWorldPosition>,
  "GetWorldPosition returns a WhileThere<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetWorldRotation, 0>,
  "'self' of GetWorldRotation is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetWorldRotation>,
  "GetWorldRotation returns a WhileThere<Quat>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetWorldScale, 0>,
  "'self' of GetWorldScale is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetWorldScale>,
  "GetWorldScale returns a WhileThere<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneNodes()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneNodes>();
}

} // namespace oxygen::scripting::bindings
