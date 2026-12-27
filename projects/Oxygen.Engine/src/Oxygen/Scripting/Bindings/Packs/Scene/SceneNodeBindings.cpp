//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Bindings/BindingTable.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/Packs/Core/EventsBindings.h>
#include <Oxygen/Scripting/Bindings/Packs/Core/MathBindings.h>
#include <Oxygen/Scripting/Bindings/Packs/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Bindings/Packs/Scene/SceneNodeComponentBindings.h>

namespace oxygen::scripting::bindings {

namespace {

  struct SceneNodeUserdata {
    scene::SceneNode node;
  };

  auto IsMutationAllowedPhase(lua_State* state) -> bool
  {
    const auto phase = GetActiveEventPhase(state);
    return phase == "scene_mutation";
  }

  auto SceneNodeDtor(lua_State* /*state*/, void* data) -> void
  {
    static_cast<SceneNodeUserdata*>(data)->~SceneNodeUserdata();
  }

  auto SceneNodeToString(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr || !node->IsAlive()) {
      lua_pushliteral(state, "SceneNode(Invalid)");
      return 1;
    }
    const auto s = scene::to_string(*node);
    lua_pushlstring(state, s.c_str(), s.size());
    return 1;
  }

  auto SceneNodeEq(lua_State* state) -> int
  {
    const auto n1 = TryCheckSceneNode(state, 1);
    const auto n2 = TryCheckSceneNode(state, 2);
    lua_pushboolean(state,
      (n1 != nullptr && n2 != nullptr && n1->GetHandle() == n2->GetHandle())
        ? 1
        : 0);
    return 1;
  }

  auto SceneNodeIsAlive(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    lua_pushboolean(state, (node != nullptr && node->IsAlive()) ? 1 : 0);
    return 1;
  }

  auto SceneNodeRuntimeId(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto& handle = node->GetHandle();

    lua_createtable(state, 0, 2);
    lua_pushinteger(state, static_cast<lua_Integer>(handle.GetSceneId()));
    lua_setfield(state, -2, "scene_id");
    lua_pushinteger(state, static_cast<lua_Integer>(handle.Index()));
    lua_setfield(state, -2, "node_index");
    return 1;
  }

  auto SceneNodeGetName(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr || !node->IsAlive()) {
      lua_pushnil(state);
      return 1;
    }
    const auto name = node->GetName();
    lua_pushlstring(state, name.c_str(), name.size());
    return 1;
  }

  auto SceneNodeSetName(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    size_t len = 0;
    const char* name = lua_tolstring(state, 2, &len);
    if (name == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    if (!node->IsAlive()) {
      lua_pushboolean(state, 0);
      return 1;
    }
    lua_pushboolean(state, node->SetName(std::string(name, len)) ? 1 : 0);
    return 1;
  }

  auto SceneNodeGetParent(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr || !node->IsAlive()) {
      lua_pushnil(state);
      return 1;
    }
    const auto parent = node->GetParent();
    if (!parent.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushSceneNode(state, *parent);
  }

  auto SceneNodeSetParent(lua_State* state) -> int
  {
    if (!IsMutationAllowedPhase(state)) {
      LOG_F(WARNING,
        "scene.node.set_parent rejected outside scene_mutation/frame_start "
        "phase (active_phase='{}')",
        GetActiveEventPhase(state));
      lua_pushboolean(state, 0);
      return 1;
    }

    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr || !node->IsAlive()) {
      lua_pushboolean(state, 0);
      return 1;
    }

    if (lua_isnil(state, 2) != 0) {
      lua_pushboolean(state, 0);
      return 1;
    }

    const auto new_parent = TryCheckSceneNode(state, 2);
    if (new_parent == nullptr || !new_parent->IsAlive()) {
      lua_pushboolean(state, 0);
      return 1;
    }

    bool preserve_world = true;
    if ((lua_gettop(state) >= 3) && lua_isboolean(state, 3)) {
      preserve_world = lua_toboolean(state, 3) != 0;
    }

    auto scene_ref = GetScene(state);
    if (!IsNodeInActiveScene(*node, scene_ref)
      || !IsNodeInActiveScene(*new_parent, scene_ref)) {
      lua_pushboolean(state, 0);
      return 1;
    }

    lua_pushboolean(state,
      scene_ref->ReparentNode(*node, *new_parent, preserve_world) ? 1 : 0);
    return 1;
  }

  auto SceneNodeIsRoot(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    // NOLINTNEXTLINE(*-nested-conditional-operator)
    lua_pushboolean(state, node->IsAlive() ? (node->IsRoot() ? 1 : 0) : 0);
    return 1;
  }

  auto SceneNodeHasParent(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    // NOLINTNEXTLINE(*-nested-conditional-operator)
    lua_pushboolean(state, node->IsAlive() ? (node->HasParent() ? 1 : 0) : 0);
    return 1;
  }

  auto SceneNodeHasChildren(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    // NOLINTNEXTLINE(*-nested-conditional-operator)
    lua_pushboolean(state, node->IsAlive() ? (node->HasChildren() ? 1 : 0) : 0);
    return 1;
  }

  auto SceneNodeGetFirstChild(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    if (!node->IsAlive()) {
      lua_pushnil(state);
      return 1;
    }
    const auto child = node->GetFirstChild();
    if (!child.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushSceneNode(state, *child);
  }

  auto SceneNodeGetNextSibling(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    if (!node->IsAlive()) {
      lua_pushnil(state);
      return 1;
    }
    const auto sibling = node->GetNextSibling();
    if (!sibling.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushSceneNode(state, *sibling);
  }

  auto SceneNodeGetPrevSibling(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    if (!node->IsAlive()) {
      lua_pushnil(state);
      return 1;
    }
    const auto sibling = node->GetPrevSibling();
    if (!sibling.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushSceneNode(state, *sibling);
  }

  auto SceneNodeGetChildren(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    if (!node->IsAlive()) {
      lua_pushnil(state);
      return 1;
    }

    lua_newtable(state);
    auto child = node->GetFirstChild();
    int lua_index = 1;
    while (child.has_value()) {
      PushSceneNode(state, *child);
      lua_rawseti(state, -2, lua_index);
      ++lua_index;
      child = child->GetNextSibling();
    }
    return 1;
  }

  auto SceneNodeDestroy(lua_State* state) -> int
  {
    if (!IsMutationAllowedPhase(state)) {
      LOG_F(WARNING,
        "scene.node.destroy rejected outside scene_mutation/frame_start phase "
        "(active_phase='{}')",
        GetActiveEventPhase(state));
      lua_pushboolean(state, 0);
      return 1;
    }

    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    auto scene_ref = GetScene(state);
    if (!IsNodeInActiveScene(*node, scene_ref)) {
      lua_pushboolean(state, 0);
      return 1;
    }
    lua_pushboolean(state, DestroyNodeAlone(*scene_ref, *node) ? 1 : 0);
    return 1;
  }

  auto SceneNodeGetLocalPosition(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto v = node->GetTransform().GetLocalPosition();
    if (!v.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushVec3(state, *v);
  }

  auto SceneNodeSetLocalPosition(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    Vec3 v {};
    if (node == nullptr || !TryCheckVec3(state, 2, v)) {
      lua_pushboolean(state, 0);
      return 1;
    }
    lua_pushboolean(state, node->GetTransform().SetLocalPosition(v) ? 1 : 0);
    return 1;
  }

  auto SceneNodeGetLocalRotation(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto v = node->GetTransform().GetLocalRotation();
    if (!v.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushQuat(state, *v);
  }

  auto SceneNodeSetLocalRotation(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    const auto q = TryCheckQuat(state, 2);
    if (node == nullptr || q == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    lua_pushboolean(state,
      node->GetTransform().SetLocalRotation(Quat(q->w, q->x, q->y, q->z)) ? 1
                                                                          : 0);
    return 1;
  }

  auto SceneNodeGetLocalScale(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto v = node->GetTransform().GetLocalScale();
    if (!v.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushVec3(state, *v);
  }

  auto SceneNodeSetLocalScale(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    Vec3 v {};
    if (node == nullptr || !TryCheckVec3(state, 2, v)) {
      lua_pushboolean(state, 0);
      return 1;
    }
    lua_pushboolean(state, node->GetTransform().SetLocalScale(v) ? 1 : 0);
    return 1;
  }

  auto SceneNodeSetLocalTransform(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    Vec3 pos {};
    const auto rot = TryCheckQuat(state, 3);
    Vec3 scale {};
    if (node == nullptr || !TryCheckVec3(state, 2, pos) || rot == nullptr
      || !TryCheckVec3(state, 4, scale)) {
      lua_pushboolean(state, 0);
      return 1;
    }
    lua_pushboolean(state,
      node->GetTransform().SetLocalTransform(
        pos, Quat(rot->w, rot->x, rot->y, rot->z), scale)
        ? 1
        : 0);
    return 1;
  }

  auto SceneNodeTeleport(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    Vec3 position {};
    if (node == nullptr || !TryCheckVec3(state, 2, position)) {
      lua_pushboolean(state, 0);
      return 1;
    }
    auto rotation = node->GetTransform().GetLocalRotation();
    if (!lua_isnoneornil(state, 3)) {
      const auto rot = TryCheckQuat(state, 3);
      rotation = rot != nullptr
        ? std::optional { Quat(rot->w, rot->x, rot->y, rot->z) }
        : std::nullopt;
    }
    const bool teleported = rotation.has_value()
      && node->GetTransform().Teleport(position, *rotation);
    lua_pushboolean(state, teleported ? 1 : 0);
    return 1;
  }

  auto SceneNodeTranslate(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    Vec3 offset {};
    if (node == nullptr || !TryCheckVec3(state, 2, offset)) {
      lua_pushboolean(state, 0);
      return 1;
    }
    bool local_space = true;
    if ((lua_gettop(state) >= 3) && lua_isboolean(state, 3)) {
      local_space = lua_toboolean(state, 3) != 0;
    }
    lua_pushboolean(
      state, node->GetTransform().Translate(offset, local_space) ? 1 : 0);
    return 1;
  }

  auto SceneNodeRotate(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    const auto delta = TryCheckQuat(state, 2);
    if (node == nullptr || delta == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    bool local_space = true;
    if ((lua_gettop(state) >= 3) && lua_isboolean(state, 3)) {
      local_space = lua_toboolean(state, 3) != 0;
    }
    lua_pushboolean(state,
      node->GetTransform().Rotate(
        Quat(delta->w, delta->x, delta->y, delta->z), local_space)
        ? 1
        : 0);
    return 1;
  }

  auto SceneNodeScaleBy(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    Vec3 factor {};
    if (node == nullptr || !TryCheckVec3(state, 2, factor)) {
      lua_pushboolean(state, 0);
      return 1;
    }
    lua_pushboolean(state, node->GetTransform().Scale(factor) ? 1 : 0);
    return 1;
  }

  auto SceneNodeGetWorldPosition(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto v = node->GetTransform().GetWorldPosition();
    if (!v.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushVec3(state, *v);
  }

  auto SceneNodeGetWorldRotation(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto v = node->GetTransform().GetWorldRotation();
    if (!v.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushQuat(state, *v);
  }

  auto SceneNodeGetWorldScale(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto v = node->GetTransform().GetWorldScale();
    if (!v.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    return PushVec3(state, *v);
  }

  auto SceneNodeLookAt(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    Vec3 target {};
    if (node == nullptr || !TryCheckVec3(state, 2, target)) {
      lua_pushboolean(state, 0);
      return 1;
    }
    Vec3 up = oxygen::space::node::Up;
    if ((lua_gettop(state) >= 3) && (!TryCheckVec3(state, 3, up))) {
      lua_pushboolean(state, 0);
      return 1;
    }

    lua_pushboolean(state, node->GetTransform().LookAt(target, up) ? 1 : 0);
    return 1;
  }

  auto CallNodeMethodByName(lua_State* state, const char* method) -> int
  {
    if (lua_getmetatable(state, 1) == 0) {
      lua_pushnil(state);
      return 1;
    }
    lua_getfield(state, -1, method);
    lua_remove(state, -2);
    if (!lua_isfunction(state, -1)) {
      lua_pop(state, 1);
      lua_pushnil(state);
      return 1;
    }
    lua_pushvalue(state, 1);
    lua_call(state, 1, 1);
    return 1;
  }

  auto SceneNodeIndex(lua_State* state) -> int
  {
    const auto* key = lua_tostring(state, 2);
    if (key == nullptr) {
      if (lua_getmetatable(state, 1) == 0) {
        lua_pushnil(state);
        return 1;
      }
      lua_pushvalue(state, 2);
      lua_rawget(state, -2);
      lua_remove(state, -2);
      return 1;
    }

    constexpr std::array<std::pair<std::string_view, const char*>, 11> aliases {
      {
        { "name", "get_name" },
        { "parent", "get_parent" },
        { "local_position", "get_local_position" },
        { "local_rotation", "get_local_rotation" },
        { "local_scale", "get_local_scale" },
        { "world_position", "get_world_position" },
        { "world_rotation", "get_world_rotation" },
        { "world_scale", "get_world_scale" },
        { "camera_component", "camera" },
        { "light_component", "light" },
        { "renderable_component", "renderable" },
      },
    };

    const std::string_view key_sv(key);
    for (const auto& [alias, method] : aliases) {
      if (alias == key_sv) {
        return CallNodeMethodByName(state, method);
      }
    }
    if (key_sv == "scripting_component") {
      return CallNodeMethodByName(state, "scripting");
    }

    if (lua_getmetatable(state, 1) == 0) {
      lua_pushnil(state);
      return 1;
    }
    lua_pushvalue(state, 2);
    lua_rawget(state, -2);
    lua_remove(state, -2);
    return 1;
  }

  auto SceneNodeNewIndex(lua_State* state) -> int
  {
    const auto* key = lua_tostring(state, 2);
    if (key == nullptr) {
      LOG_F(
        WARNING, "SceneNode property assignment rejected: key is not string");
      return 0;
    }

    const std::string_view key_sv(key);
    if (key_sv == "name") {
      lua_settop(state, 3);
      lua_pushcfunction(state, SceneNodeSetName, "set_name");
      lua_pushvalue(state, 1);
      lua_pushvalue(state, 3);
      lua_call(state, 2, 1);
      lua_pop(state, 1);
      return 0;
    }
    if (key_sv == "parent") {
      lua_pushcfunction(state, SceneNodeSetParent, "set_parent");
      lua_pushvalue(state, 1);
      lua_pushvalue(state, 3);
      lua_call(state, 2, 1);
      lua_pop(state, 1);
      return 0;
    }
    if (key_sv == "local_position") {
      lua_pushcfunction(state, SceneNodeSetLocalPosition, "set_local_position");
      lua_pushvalue(state, 1);
      lua_pushvalue(state, 3);
      lua_call(state, 2, 1);
      lua_pop(state, 1);
      return 0;
    }
    if (key_sv == "local_rotation") {
      lua_pushcfunction(state, SceneNodeSetLocalRotation, "set_local_rotation");
      lua_pushvalue(state, 1);
      lua_pushvalue(state, 3);
      lua_call(state, 2, 1);
      lua_pop(state, 1);
      return 0;
    }
    if (key_sv == "local_scale") {
      lua_pushcfunction(state, SceneNodeSetLocalScale, "set_local_scale");
      lua_pushvalue(state, 1);
      lua_pushvalue(state, 3);
      lua_call(state, 2, 1);
      lua_pop(state, 1);
      return 0;
    }

    if ((key_sv == "is_alive") || (key_sv == "world_position")
      || (key_sv == "world_rotation") || (key_sv == "world_scale")
      || (key_sv == "camera_component") || (key_sv == "light_component")
      || (key_sv == "renderable_component")
      || (key_sv == "scripting_component")) {
      LOG_F(WARNING, "SceneNode property '{}' is read-only", key);
      return 0;
    }

    LOG_F(WARNING, "Unknown SceneNode property '{}'", key);
    return 0;
  }

  constexpr auto kSceneNodeMethods = std::to_array<BindingFunction>({
    {
      .name = "is_alive",
      .function = SceneNodeIsAlive,
      .signature = "() -> boolean",
    },
    {
      .name = "runtime_id",
      .function = SceneNodeRuntimeId,
      .signature = "() -> SceneNodeRuntimeId?",
    },
    {
      .name = "get_name",
      .function = SceneNodeGetName,
      .signature = "() -> string?",
    },
    {
      .name = "set_name",
      .function = SceneNodeSetName,
      .signature = "(name: string) -> boolean",
    },
    {
      .name = "to_string",
      .function = SceneNodeToString,
      .signature = "() -> string",
    },
    {
      .name = "get_parent",
      .function = SceneNodeGetParent,
      .signature = "() -> SceneNode?",
    },
    {
      .name = "set_parent",
      .function = SceneNodeSetParent,
      .signature = "(parent: SceneNode, preserve_world: boolean?) -> boolean",
    },
    {
      .name = "is_root",
      .function = SceneNodeIsRoot,
      .signature = "() -> boolean",
    },
    {
      .name = "has_parent",
      .function = SceneNodeHasParent,
      .signature = "() -> boolean",
    },
    {
      .name = "has_children",
      .function = SceneNodeHasChildren,
      .signature = "() -> boolean",
    },
    {
      .name = "get_children",
      .function = SceneNodeGetChildren,
      .signature = "() -> { SceneNode }?",
    },
    {
      .name = "get_first_child",
      .function = SceneNodeGetFirstChild,
      .signature = "() -> SceneNode?",
    },
    {
      .name = "get_next_sibling",
      .function = SceneNodeGetNextSibling,
      .signature = "() -> SceneNode?",
    },
    {
      .name = "get_prev_sibling",
      .function = SceneNodeGetPrevSibling,
      .signature = "() -> SceneNode?",
    },
    {
      .name = "destroy",
      .function = SceneNodeDestroy,
      .signature = "() -> boolean",
    },
    {
      .name = "get_local_position",
      .function = SceneNodeGetLocalPosition,
      .signature = "() -> vector?",
    },
    {
      .name = "set_local_position",
      .function = SceneNodeSetLocalPosition,
      .signature = "(position: vector) -> boolean",
    },
    {
      .name = "get_local_rotation",
      .function = SceneNodeGetLocalRotation,
      .signature = "() -> Quat?",
    },
    {
      .name = "set_local_rotation",
      .function = SceneNodeSetLocalRotation,
      .signature = "(rotation: Quat) -> boolean",
    },
    {
      .name = "get_local_scale",
      .function = SceneNodeGetLocalScale,
      .signature = "() -> vector?",
    },
    {
      .name = "set_local_scale",
      .function = SceneNodeSetLocalScale,
      .signature = "(scale: vector) -> boolean",
    },
    {
      .name = "set_local_transform",
      .function = SceneNodeSetLocalTransform,
      .signature
      = "(position: vector, rotation: Quat, scale: vector) -> boolean",
    },
    {
      .name = "teleport",
      .function = SceneNodeTeleport,
      .signature = "(position: vector, rotation: Quat?) -> boolean",
    },
    {
      .name = "translate",
      .function = SceneNodeTranslate,
      .signature = "(offset: vector, local_space: boolean?) -> boolean",
    },
    {
      .name = "rotate",
      .function = SceneNodeRotate,
      .signature = "(delta: Quat, local_space: boolean?) -> boolean",
    },
    {
      .name = "scale_by",
      .function = SceneNodeScaleBy,
      .signature = "(factor: vector) -> boolean",
    },
    {
      .name = "get_world_position",
      .function = SceneNodeGetWorldPosition,
      .signature = "() -> vector?",
    },
    {
      .name = "get_world_rotation",
      .function = SceneNodeGetWorldRotation,
      .signature = "() -> Quat?",
    },
    {
      .name = "get_world_scale",
      .function = SceneNodeGetWorldScale,
      .signature = "() -> vector?",
    },
    {
      .name = "look_at",
      .function = SceneNodeLookAt,
      .signature = "(target: vector, up: vector?) -> boolean",
    },
  });

  //! Fields `__index` and `__newindex` resolve to the matching getters and
  //! setters; the component fields return the node when it has the component.
  constexpr auto kSceneNodeProperties = std::to_array<BindingField>({
    { .name = "name", .type = "string?" },
    { .name = "parent", .type = "SceneNode?" },
    { .name = "local_position", .type = "vector?" },
    { .name = "local_rotation", .type = "Quat?" },
    { .name = "local_scale", .type = "vector?" },
    { .name = "world_position", .type = "vector?" },
    { .name = "world_rotation", .type = "Quat?" },
    { .name = "world_scale", .type = "vector?" },
    { .name = "camera_component", .type = "SceneNode?" },
    { .name = "light_component", .type = "SceneNode?" },
    { .name = "renderable_component", .type = "SceneNode?" },
    { .name = "scripting_component", .type = "SceneNode?" },
  });

  constexpr auto kSceneNodeClasses = std::to_array<BindingClass>({
    {
      .name = "SceneNode",
      .metatable = kSceneNodeMetatable,
      .methods = kSceneNodeMethods,
      .properties = kSceneNodeProperties,
    },
  });

  constexpr auto kSceneNodeTypes = std::to_array<BindingTypeAlias>({
    {
      .name = "SceneNodeRuntimeId",
      .definition = "{ scene_id: number, node_index: number }",
    },
  });

  constexpr auto kSceneNodeDescription
    = std::to_array<BindingNamespaceDescription>({
      {
        .path = "scene",
        .classes = kSceneNodeClasses,
        .types = kSceneNodeTypes,
      },
    });
} // namespace

auto RegisterSceneNodeMetatable(lua_State* state) -> void
{
  luaL_newmetatable(state, kSceneNodeMetatable);
  lua_setuserdatadtor(state, kTagSceneNode, SceneNodeDtor);

  lua_pushcfunction(state, SceneNodeToString, "__tostring");
  lua_setfield(state, -2, "__tostring");

  lua_pushcfunction(state, SceneNodeEq, "__eq");
  lua_setfield(state, -2, "__eq");

  lua_pushcfunction(state, SceneNodeIndex, "__index");
  lua_setfield(state, -2, "__index");
  lua_pushcfunction(state, SceneNodeNewIndex, "__newindex");
  lua_setfield(state, -2, "__newindex");

  RegisterFunctions(state, -1, kSceneNodeMethods);
  RegisterSceneNodeComponentMethods(state, -1);
  lua_pop(state, 1);
}

auto DescribeSceneNodeBindings() -> std::span<const BindingNamespaceDescription>
{
  return kSceneNodeDescription;
}

auto TryCheckSceneNode(lua_State* state, const int index)
  -> observer_ptr<scene::SceneNode>
{
  if (lua_type(state, index) != LUA_TUSERDATA) {
    return nullptr;
  }
  if (lua_userdatatag(state, index) != kTagSceneNode) {
    return nullptr;
  }
  auto* ud = static_cast<SceneNodeUserdata*>(lua_touserdata(state, index));
  if (ud == nullptr) {
    return nullptr;
  }
  return observer_ptr { &ud->node };
}

auto PushSceneNode(lua_State* state, scene::SceneNode node) -> int
{
  void* data
    = lua_newuserdatatagged(state, sizeof(SceneNodeUserdata), kTagSceneNode);
  new (data) SceneNodeUserdata { std::move(node) };

  if (luaL_getmetatable(state, kSceneNodeMetatable) != 0) {
    lua_setmetatable(state, -2);
  } else {
    lua_pop(state, 1);
    lua_pushnil(state);
    return 1;
  }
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

auto IsNodeInActiveScene(
  const scene::SceneNode& node, const observer_ptr<scene::Scene> scene) -> bool
{
  return scene != nullptr && scene->Contains(node);
}

auto DestroyNodeAlone(scene::Scene& scene, scene::SceneNode& node) -> bool
{
  if (node.HasChildren()) {
    LOG_F(WARNING,
      "node '{}' has children and stays: use destroy_hierarchy to remove it "
      "with all below",
      node.GetName());
    return false;
  }
  return scene.DestroyNode(node);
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
