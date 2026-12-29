#pragma once

#include <span>

#include <lua.h>

#include <Oxygen/Scripting/Bindings/BindingTable.h>

namespace oxygen::scripting::bindings {

auto RegisterSceneNodeScriptingMethods(lua_State* state, int metatable_index)
  -> void;

auto RegisterSceneNodeComponentMethods(lua_State* state, int metatable_index)
  -> void;

auto DescribeSceneNodeScriptingBindings()
  -> std::span<const BindingNamespaceDescription>;

} // namespace oxygen::scripting::bindings
