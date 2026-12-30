#pragma once

#include <lua.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

//! \file
//! What the areas that are still written by hand need of a node. Its functions
//! are in `Nodes.h`.

namespace oxygen::scripting::bindings {

//! Registry name of the `SceneNode` metatable.
inline constexpr const char* kSceneNodeMetatable = "oxygen.scene.node";

auto TryCheckSceneNode(lua_State* state, int index)
  -> observer_ptr<scene::SceneNode>;
auto PushSceneNode(lua_State* state, scene::SceneNode node) -> int;
auto GetScene(lua_State* state) -> observer_ptr<scene::Scene>;

auto TryCheckVec3(lua_State* state, int index, Vec3& out) -> bool;
auto PushVec3(lua_State* state, const Vec3& v) -> int;

} // namespace oxygen::scripting::bindings
