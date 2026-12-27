//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <exception>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneQuery.h>
#include <Oxygen/Scripting/Bindings/BindingTable.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/Packs/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Bindings/Packs/Scene/SceneQueryBindings.h>

namespace oxygen::scripting::bindings {

namespace {
  constexpr const char* kSceneQueryMetatable = "oxygen.scene.query";

  struct SceneQueryUserdata {
    scene::SceneQuery query;
    std::string pattern;
    //! Below which nodes to look. The whole scene, until the script names a
    //! place, also one that is gone.
    std::optional<std::vector<scene::SceneNode>> scope;
  };

  auto TryCheckSceneQuery(lua_State* state, const int index)
    -> observer_ptr<SceneQueryUserdata>
  {
    if (lua_type(state, index) != LUA_TUSERDATA) {
      return nullptr;
    }
    if (lua_userdatatag(state, index) != kTagSceneQuery) {
      return nullptr;
    }
    return observer_ptr { static_cast<SceneQueryUserdata*>(
      lua_touserdata(state, index)) };
  }

  //! Notes that the script has named a place, which can be gone.
  auto AddToScope(SceneQueryUserdata& q, const scene::SceneNode* node) -> void
  {
    if (!q.scope) {
      q.scope.emplace();
    }
    if (node != nullptr) {
      q.scope->push_back(*node);
    }
  }

  //! Lets the query look where the script wants, as far as it is still there.
  //! False when nothing is left to look at.
  auto ApplyScope(lua_State* state, SceneQueryUserdata& q) -> bool
  {
    q.query.ResetTraversalScope();
    if (!q.scope) {
      return true;
    }
    const auto scene = GetScene(state);
    std::erase_if(*q.scope, [&](const scene::SceneNode& node) -> bool {
      return !IsNodeInActiveScene(node, scene);
    });
    if (q.scope->empty()) {
      return false;
    }
    q.query.AddToTraversalScope(std::span<const scene::SceneNode> { *q.scope });
    return true;
  }

  //! What the query finds now. Nothing when it fails, which is logged with the
  //! name of the function.
  auto FindNodes(lua_State* state, SceneQueryUserdata& q,
    const std::string_view function) -> std::vector<scene::SceneNode>
  {
    auto nodes = std::vector<scene::SceneNode> {};
    try {
      const auto found
        = ApplyScope(state, q) && q.query.CollectByPath(nodes, q.pattern);
      if (found) {
        return nodes;
      }
    } catch (const std::exception& e) {
      LOG_F(WARNING, "scene.query:{} failed for pattern '{}': {}", function,
        q.pattern, e.what());
    }
    return {};
  }

  auto SceneQueryDtor(lua_State* /*state*/, void* data) -> void
  {
    static_cast<SceneQueryUserdata*>(data)->~SceneQueryUserdata();
  }

  auto SceneQueryToString(lua_State* state) -> int
  {
    const auto q = TryCheckSceneQuery(state, 1);
    if (q == nullptr) {
      lua_pushliteral(state, "SceneQuery(invalid)");
      return 1;
    }
    const auto str = std::string("SceneQuery(") + q->pattern + ")";
    lua_pushlstring(state, str.c_str(), str.size());
    return 1;
  }

  auto SceneQueryScope(lua_State* state) -> int
  {
    const auto q = TryCheckSceneQuery(state, 1);
    if (q == nullptr) {
      lua_settop(state, 1);
      return 1;
    }
    AddToScope(*q, TryCheckSceneNode(state, 2).get());
    lua_settop(state, 1);
    return 1;
  }

  auto SceneQueryScopeMany(lua_State* state) -> int
  {
    const auto q = TryCheckSceneQuery(state, 1);
    if (q == nullptr) {
      lua_settop(state, 1);
      return 1;
    }
    AddToScope(*q, nullptr);
    if (lua_type(state, 2) != LUA_TTABLE) {
      lua_settop(state, 1);
      return 1;
    }

    const auto count = lua_objlen(state, 2);
    for (int i = 1; i <= count; ++i) {
      lua_rawgeti(state, 2, i);
      AddToScope(*q, TryCheckSceneNode(state, -1).get());
      lua_pop(state, 1);
    }
    lua_settop(state, 1);
    return 1;
  }

  auto SceneQueryClearScope(lua_State* state) -> int
  {
    const auto q = TryCheckSceneQuery(state, 1);
    if (q == nullptr) {
      lua_settop(state, 1);
      return 1;
    }
    q->scope.reset();
    lua_settop(state, 1);
    return 1;
  }

  auto SceneQueryFirst(lua_State* state) -> int
  {
    if (const auto q = TryCheckSceneQuery(state, 1)) {
      if (const auto nodes = FindNodes(state, *q, "first"); !nodes.empty()) {
        return PushSceneNode(state, nodes.front());
      }
    }
    lua_pushnil(state);
    return 1;
  }

  auto SceneQueryAll(lua_State* state) -> int
  {
    lua_newtable(state);
    if (const auto q = TryCheckSceneQuery(state, 1)) {
      auto lua_index = 1;
      for (const auto& node : FindNodes(state, *q, "all")) {
        PushSceneNode(state, node);
        lua_rawseti(state, -2, lua_index);
        ++lua_index;
      }
    }
    return 1;
  }

  auto SceneQueryCount(lua_State* state) -> int
  {
    const auto q = TryCheckSceneQuery(state, 1);
    const auto count
      = q != nullptr ? FindNodes(state, *q, "count").size() : std::size_t { 0 };
    lua_pushinteger(state, static_cast<lua_Integer>(count));
    return 1;
  }

  auto SceneQueryAny(lua_State* state) -> int
  {
    const auto q = TryCheckSceneQuery(state, 1);
    const auto has_any = q != nullptr && !FindNodes(state, *q, "any").empty();
    lua_pushboolean(state, has_any ? 1 : 0);
    return 1;
  }

  //! Scoping methods return the query, so calls chain.
  constexpr auto kSceneQueryMethods = std::to_array<BindingFunction>({
    {
      .name = "scope",
      .function = SceneQueryScope,
      .signature = "(node: SceneNode) -> SceneQuery",
    },
    {
      .name = "scope_many",
      .function = SceneQueryScopeMany,
      .signature = "(nodes: { SceneNode }) -> SceneQuery",
    },
    {
      .name = "clear_scope",
      .function = SceneQueryClearScope,
      .signature = "() -> SceneQuery",
    },
    {
      .name = "first",
      .function = SceneQueryFirst,
      .signature = "() -> SceneNode?",
    },
    {
      .name = "all",
      .function = SceneQueryAll,
      .signature = "() -> { SceneNode }",
    },
    {
      .name = "count",
      .function = SceneQueryCount,
      .signature = "() -> number",
    },
    { .name = "any", .function = SceneQueryAny, .signature = "() -> boolean" },
  });

  constexpr auto kSceneQueryClasses = std::to_array<BindingClass>({
    {
      .name = "SceneQuery",
      .metatable = kSceneQueryMetatable,
      .methods = kSceneQueryMethods,
    },
  });

  constexpr auto kSceneQueryDescription
    = std::to_array<BindingNamespaceDescription>({
      { .path = "scene", .classes = kSceneQueryClasses },
    });
} // namespace

auto RegisterSceneQueryMetatable(lua_State* state) -> void
{
  luaL_newmetatable(state, kSceneQueryMetatable);
  lua_setuserdatadtor(state, kTagSceneQuery, SceneQueryDtor);
  lua_pushcfunction(state, SceneQueryToString, "__tostring");
  lua_setfield(state, -2, "__tostring");

  lua_pushvalue(state, -1);
  lua_setfield(state, -2, "__index");

  RegisterFunctions(state, -1, kSceneQueryMethods);
  lua_pop(state, 1);
}

auto DescribeSceneQueryBindings()
  -> std::span<const BindingNamespaceDescription>
{
  return kSceneQueryDescription;
}

auto PushSceneQuery(
  lua_State* state, scene::SceneQuery query, std::string pattern) -> int
{
  void* data
    = lua_newuserdatatagged(state, sizeof(SceneQueryUserdata), kTagSceneQuery);
  new (data) SceneQueryUserdata {
    .query = std::move(query),
    .pattern = std::move(pattern),
    .scope = std::nullopt,
  };

  if (luaL_getmetatable(state, kSceneQueryMetatable) != 0) {
    lua_setmetatable(state, -2);
  } else {
    lua_pop(state, 1);
    lua_pushnil(state);
    return 1;
  }
  return 1;
}

} // namespace oxygen::scripting::bindings
