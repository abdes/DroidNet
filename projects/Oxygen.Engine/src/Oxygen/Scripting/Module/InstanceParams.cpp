//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <memory>
#include <string_view>
#include <utility>
#include <variant>

#include <lua.h>

#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/Packs/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Module/InstanceParams.h>

namespace oxygen::scripting::detail {

namespace {

  using Slot = scene::ScriptingComponent::Slot;

  constexpr int kParamsUpvalue = 1;
  constexpr int kNextUpvalue = 2;
  constexpr int kKeyArgument = 2;

  struct InstanceParams {
    Slot slot;
    std::weak_ptr<const scene::Scene> scene;
  };

  auto DestroyInstanceParams(lua_State* /*state*/, void* params) -> void
  {
    std::destroy_at(static_cast<InstanceParams*>(params));
  }

  auto GetInstanceParams(lua_State* state) -> const InstanceParams&
  {
    return *static_cast<const InstanceParams*>(
      lua_touserdata(state, lua_upvalueindex(kParamsUpvalue)));
  }

  //! A node parameter is the node it was bound to, also when that one is
  //! destroyed; unbound, it is nil.
  auto PushValue(lua_State* state, const InstanceParams& params,
    const Slot::ParameterEntry& entry) -> void
  {
    if (!std::holds_alternative<data::ScriptNodeParam>(entry.value.get())) {
      (void)bindings::PushScriptParam(state, entry.value.get());
      return;
    }
    const auto bound = params.slot.TryGetBoundNode(entry.key);
    if (!bound || !bound->IsValid() || params.scene.expired()) {
      lua_pushnil(state);
      return;
    }
    (void)bindings::PushSceneNode(
      state, scene::SceneNode { params.scene, *bound });
  }

  auto ParamsIndex(lua_State* state) -> int
  {
    if (lua_type(state, kKeyArgument) == LUA_TSTRING) {
      size_t length = 0;
      const char* const text = lua_tolstring(state, kKeyArgument, &length);
      const auto name = std::string_view { text, length };
      const auto& params = GetInstanceParams(state);
      for (const auto& entry : params.slot.Parameters()) {
        if (entry.key == name) {
          PushValue(state, params, entry);
          return 1;
        }
      }
    }
    lua_pushnil(state);
    return 1;
  }

  //! A loop goes over the values as they are when it begins.
  auto ParamsIter(lua_State* state) -> int
  {
    lua_pushvalue(state, lua_upvalueindex(kNextUpvalue));
    lua_newtable(state);
    const auto& params = GetInstanceParams(state);
    for (const auto& entry : params.slot.Parameters()) {
      lua_pushlstring(state, entry.key.data(), entry.key.size());
      PushValue(state, params, entry);
      lua_rawset(state, -3);
    }
    return 2;
  }

} // namespace

auto PushInstanceParams(lua_State* state, const Slot& slot,
  std::weak_ptr<const scene::Scene> scene) -> void
{
  lua_newtable(state); // what the script sees; always empty
  lua_newtable(state); // its metatable

  void* const memory
    = lua_newuserdatadtor(state, sizeof(InstanceParams), DestroyInstanceParams);
  std::construct_at(static_cast<InstanceParams*>(memory),
    InstanceParams { .slot = slot, .scene = std::move(scene) });

  lua_pushvalue(state, -1);
  lua_pushcclosure(state, ParamsIndex, "params.__index", 1);
  lua_setfield(state, -3, "__index");

  lua_getglobal(state, "next");
  lua_pushcclosure(state, ParamsIter, "params.__iter", 2);
  lua_setfield(state, -2, "__iter");

  lua_setreadonly(state, -1, 1);
  lua_setmetatable(state, -2);
  lua_setreadonly(state, -1, 1);
}

} // namespace oxygen::scripting::detail
