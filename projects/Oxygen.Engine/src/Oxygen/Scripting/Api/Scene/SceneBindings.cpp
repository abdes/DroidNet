//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <span>
#include <vector>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Api/Scene/SceneBindings.h>
#include <Oxygen/Scripting/Api/Scene/SceneEnvironmentBindings.h>
#include <Oxygen/Scripting/Api/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Api/Scene/SceneNodeComponentBindings.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>

namespace oxygen::scripting::bindings {

auto RegisterSceneBindings(lua_State* state, const int oxygen_table_index)
  -> void
{
  bridge::Handle<scene::SceneNode>::CreateMetatable(state);
  luaL_getmetatable(state, kSceneNodeMetatable);
  RegisterSceneNodeComponentMethods(state, -1);
  lua_pop(state, 1);
  RegisterSceneEnvironmentMetatables(state);
  for (const auto& area : kSceneAreas) {
    area.register_fn(state, oxygen_table_index);
  }
}

auto DescribeSceneBindings() -> std::span<const BindingNamespaceDescription>
{
  static const auto descriptions = [] {
    auto all = std::vector<BindingNamespaceDescription> {};
    for (const auto part : {
           DescribeSceneNodeRenderableBindings(),
           DescribeSceneNodeScriptingBindings(),
           DescribeSceneEnvironmentBindings(),
         }) {
      all.insert(all.end(), part.begin(), part.end());
    }
    for (const auto& area : kSceneAreas) {
      const auto part = area.describe();
      all.insert(all.end(), part.begin(), part.end());
    }
    return all;
  }();
  return descriptions;
}

} // namespace oxygen::scripting::bindings
