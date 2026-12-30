//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <lua.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Api/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Api/Scene/ScriptParamsBindings.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Api/Scene/Scripts.h>
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::bindings {

namespace {

  using api::scene::NodeScript;
  using bridge::StackValue;
  using Slot = scene::SceneNode::Scripting::Slot;

  constexpr auto kWhere = "NodeScript.params";
  constexpr int kParamsUpvalue = 1;
  constexpr int kNextUpvalue = 2;
  constexpr int kKeyArgument = 2;
  constexpr int kValueArgument = 3;

  struct Params {
    Slot slot;
    std::weak_ptr<const scene::Scene> scene;
    //! The script that others look at. Empty for its own view.
    std::optional<NodeScript> script;
  };

  auto DestroyParams(lua_State* /*state*/, void* params) -> void
  {
    std::destroy_at(static_cast<Params*>(params));
  }

  auto GetParams(lua_State* state) -> Params&
  {
    return *static_cast<Params*>(
      lua_touserdata(state, lua_upvalueindex(kParamsUpvalue)));
  }

  //! A node parameter is the node it was bound to, also when that one is
  //! destroyed; unbound, it is nil.
  auto PushValue(lua_State* state, const Params& params,
    const Slot::ParameterEntry& entry) -> void
  {
    if (!std::holds_alternative<data::ScriptNodeParam>(entry.value.get())) {
      (void)PushScriptParam(state, entry.value.get());
      return;
    }
    const auto bound = params.slot.TryGetBoundNode(entry.key);
    if (!bound || !bound->IsValid() || params.scene.expired()) {
      lua_pushnil(state);
      return;
    }
    (void)PushSceneNode(state, scene::SceneNode { params.scene, *bound });
  }

  //! The name that a script has given. Any other key is a mistake.
  auto NameOf(lua_State* state) -> std::string
  {
    const auto key = StackValue { state, kKeyArgument };
    if (!key.Is(LUA_TSTRING)) {
      bridge::RaiseMistake(
        state, kWhere, bridge::WrongType(key, "the name of a parameter"));
    }
    return std::string(key.Text());
  }

  auto ParamsIndex(lua_State* state) -> int
  {
    const auto& params = GetParams(state);
    const auto key = StackValue { state, kKeyArgument };
    if (key.Is(LUA_TSTRING)) {
      for (const auto& entry : params.slot.Parameters()) {
        if (entry.key == key.Text()) {
          PushValue(state, params, entry);
          return 1;
        }
      }
    }
    if (params.script) {
      // The checker knows the parameters of a script only in its own file.
      auto names = std::vector<std::string_view> {};
      for (const auto& entry : params.slot.Parameters()) {
        names.push_back(entry.key);
      }
      bridge::RaiseMistake(state, kWhere,
        bridge::UnknownName(NameOf(state), "a parameter of the script", names));
    }
    lua_pushnil(state);
    return 1;
  }

  //! Writing to a parameter needs the same permit as every other change.
  auto CheckPhase(lua_State* state) -> void
  {
    const auto phase = GetPhaseToCheck(state);
    if (phase && !api::Changing::Allows(*phase)) {
      bridge::RaiseMistake(
        state, kWhere, bridge::NotAllowed(*phase, api::Changing::kAllowed));
    }
  }

  auto ParamsNewIndex(lua_State* state) -> int
  {
    CheckPhase(state);
    const auto name = NameOf(state);
    auto& params = GetParams(state);
    DCHECK_F(params.script.has_value(), "only others can set a parameter");
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): checked above.
    auto& script = *params.script;
    const auto slot = script.Find();
    if (slot == nullptr || slot->Asset() == nullptr) {
      return 0;
    }
    const auto value = StackValue { state, kValueArgument };
    if (value.IsNil()) {
      if (slot->HasOverrideParameter(name)) {
        script.Node().GetScripting().RemoveParameter(*slot, name);
      }
      return 0;
    }
    const auto given = bridge::Conversion<api::scene::GivenValue>::Read(value);
    if (!given) {
      bridge::RaiseMistake(state, kWhere, bridge::Within(name, given.error()));
    }
    const auto fitting
      = api::scene::ToSlotValue(*slot->Asset(), name, *given, script.Node());
    if (!fitting) {
      bridge::RaiseMistake(
        state, kWhere, bridge::Within(name, fitting.error()));
    }
    api::scene::Assign(script.Node(), *slot, name, *fitting);
    return 0;
  }

  //! A loop goes over the values as they are when it begins.
  auto ParamsIter(lua_State* state) -> int
  {
    lua_pushvalue(state, lua_upvalueindex(kNextUpvalue));
    lua_newtable(state);
    const auto& params = GetParams(state);
    for (const auto& entry : params.slot.Parameters()) {
      lua_pushlstring(state, entry.key.data(), entry.key.size());
      PushValue(state, params, entry);
      lua_rawset(state, -3);
    }
    return 2;
  }

  auto PushParams(lua_State* state, Params params) -> void
  {
    const auto can_be_set = params.script.has_value();
    lua_newtable(state); // what the script sees; always empty
    lua_newtable(state); // its metatable

    void* const memory
      = lua_newuserdatadtor(state, sizeof(Params), DestroyParams);
    std::construct_at(static_cast<Params*>(memory), std::move(params));

    lua_pushvalue(state, -1);
    lua_pushcclosure(state, ParamsIndex, "params.__index", 1);
    lua_setfield(state, -3, "__index");
    if (can_be_set) {
      lua_pushvalue(state, -1);
      lua_pushcclosure(state, ParamsNewIndex, "params.__newindex", 1);
      lua_setfield(state, -3, "__newindex");
    }

    lua_getglobal(state, "next");
    lua_pushcclosure(state, ParamsIter, "params.__iter", 2);
    lua_setfield(state, -2, "__iter");

    lua_pushboolean(state, 0);
    lua_setfield(state, -2, "__metatable");
    lua_setreadonly(state, -1, 1);
    lua_setmetatable(state, -2);
    // Luau asks `__newindex` before it looks whether a table is read only.
    lua_setreadonly(state, -1, 1);
  }

} // namespace

auto PushOwnParams(lua_State* state, const Slot& slot,
  std::weak_ptr<const scene::Scene> scene) -> void
{
  PushParams(
    state, { .slot = slot, .scene = std::move(scene), .script = std::nullopt });
}

auto PushParamsOf(lua_State* state, const NodeScript& script) -> void
{
  const auto slot = script.Find();
  CHECK_NOTNULL_F(slot, "the script is gone");
  const auto frame = GetActiveFrameContext(state);
  const auto scene = frame != nullptr ? frame->GetScene() : nullptr;
  PushParams(state,
    {
      .slot = *slot,
      .scene = scene != nullptr ? scene->weak_from_this()
                                : std::weak_ptr<const scene::Scene> {},
      .script = script,
    });
}

} // namespace oxygen::scripting::bindings
