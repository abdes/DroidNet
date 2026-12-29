//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <utility>

#include <lua.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Api/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>

namespace oxygen::scripting::bindings {

auto TryCheckSceneNode(lua_State* state, const int index)
  -> observer_ptr<scene::SceneNode>
{
  return bridge::Handle<scene::SceneNode>::Find(
    bridge::StackValue { state, index });
}

auto PushSceneNode(lua_State* state, scene::SceneNode node) -> int
{
  bridge::Handle<scene::SceneNode>::Push(state, std::move(node));
  return 1;
}

auto GetScene(lua_State* state) -> observer_ptr<scene::Scene>
{
  const auto context = GetActiveFrameContext(state);
  if (context == nullptr) {
    return nullptr;
  }
  return context->GetScene();
}

auto TryCheckVec3(lua_State* state, const int index, Vec3& out) -> bool
{
  if (!lua_isvector(state, index)) {
    return false;
  }
  const float* v = lua_tovector(state, index);
  out = { v[0], v[1], v[2] }; // NOLINT
  return true;
}

auto PushVec3(lua_State* state, const Vec3& v) -> int
{
  lua_pushvector(state, v.x, v.y, v.z);
  return 1;
}

} // namespace oxygen::scripting::bindings
