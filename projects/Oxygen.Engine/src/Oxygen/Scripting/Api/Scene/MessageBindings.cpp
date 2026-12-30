//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Api/Scene/MessageBindings.h>
#include <Oxygen/Scripting/Api/Scene/Messages.h>
#include <Oxygen/Scripting/Api/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Api/Scene/Scripts.h>
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/ScriptPhase.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Module/DeclaredName.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>

namespace oxygen::scripting::bindings {

namespace {

  using api::scene::MessageValues;
  using api::scene::NodeScript;
  using api::scene::NodeState;
  using bridge::StackValue;
  using Slot = scene::SceneNode::Scripting::Slot;

  constexpr auto kSay = "self:say";
  constexpr auto kOwnState = "self.state";
  constexpr auto kStateOfOthers = "SceneNode.state";

  constexpr int kSelf = 1;
  constexpr int kKey = 2;
  constexpr int kValue = 3;

  //! A script that looks at its own state, or speaks. Its slot has the last
  //! values also when it is taken off.
  struct Speaker {
    NodeScript script;
    Slot slot;
  };

  template <typename T> auto Destroy(lua_State* /*state*/, void* memory) -> void
  {
    std::destroy_at(static_cast<T*>(memory));
  }

  //! A state that is a node belongs to the scene that runs.
  auto PushStateValue(lua_State* state, const Slot::StateEntry& entry) -> void
  {
    if (!std::holds_alternative<data::ScriptNodeParam>(entry.value)) {
      (void)PushScriptParam(state, entry.value);
      return;
    }
    const auto frame = GetActiveFrameContext(state);
    const auto scene = frame != nullptr ? frame->GetScene() : nullptr;
    if (scene != nullptr && entry.node && entry.node->IsValid()) {
      (void)PushSceneNode(
        state, scene::SceneNode { scene->weak_from_this(), *entry.node });
    } else {
      lua_pushnil(state);
    }
  }

  //! The name of a state. Any other key is a mistake.
  auto NameOfState(lua_State* state, const char* where) -> std::string
  {
    const auto key = StackValue { state, kKey };
    if (!key.Is(LUA_TSTRING)) {
      bridge::RaiseMistake(
        state, where, bridge::WrongType(key, "the name of a state"));
    }
    return std::string(key.Text());
  }

  //! A loop goes over the values as they are when it begins.
  auto PushLoop(lua_State* state, const auto& push_values) -> int
  {
    lua_getglobal(state, "next");
    lua_newtable(state);
    push_values();
    return 2;
  }

  auto SetEntries(lua_State* state, const Slot& slot) -> void
  {
    for (const auto& entry : slot.StateEntries()) {
      PushStateValue(state, entry);
      lua_setfield(state, -2, entry.name.c_str());
    }
  }

  //=== The state of others ===---------------------------------------------//

  auto OthersOf(lua_State* state) -> const NodeState&
  {
    const auto* const node = static_cast<const NodeState*>(
      lua_touserdatatagged(state, kSelf, kTagNodeState));
    if (node == nullptr) {
      luaL_typeerrorL(state, kSelf, "NodeState");
    }
    return *node;
  }

  auto OthersIndex(lua_State* state) -> int
  {
    const auto& node = OthersOf(state).Node();
    const auto key = StackValue { state, kKey };
    const auto name = key.Is(LUA_TSTRING) ? key.Text() : std::string_view {};
    for (const auto& slot : node.GetScripting().Slots()) {
      if (const auto entry = slot.FindState(name)) {
        PushStateValue(state, *entry);
        return 1;
      }
    }
    if (const auto engine = GetActiveEngine(state); engine != nullptr) {
      if (const auto module = engine->GetModule<ScriptingModule>()) {
        module->get().WarnIfUnknown(
          DeclaredName::kState, NameOfState(state, kStateOfOthers));
      }
    }
    lua_pushnil(state);
    return 1;
  }

  auto OthersNewIndex(lua_State* state) -> int
  {
    const auto name = NameOfState(state, kStateOfOthers);
    bridge::RaiseMistake(state, kStateOfOthers,
      {
        .subject = name,
        .message = "can only be changed by the script that declares it. Tell "
                   "the node something instead",
      });
    return 0;
  }

  auto OthersIter(lua_State* state) -> int
  {
    const auto& node = OthersOf(state).Node();
    return PushLoop(state, [state, &node] -> void {
      for (const auto& slot : node.GetScripting().Slots()) {
        SetEntries(state, slot);
      }
    });
  }

  //=== The state of the script itself ===----------------------------------//

  auto OwnOf(lua_State* state) -> Speaker&
  {
    auto* const own
      = static_cast<Speaker*>(lua_touserdatatagged(state, kSelf, kTagOwnState));
    if (own == nullptr) {
      luaL_typeerrorL(state, kSelf, "the state of a script");
    }
    return *own;
  }

  //! What the script declares under this name. Another name is a mistake.
  auto CheckDeclared(lua_State* state, const Slot& slot,
    const std::string& name) -> const data::ScriptParam&
  {
    auto names = std::vector<std::string_view> {};
    if (slot.Asset() != nullptr) {
      for (const auto& [declared, usual] : slot.Asset()->Declarations().state) {
        if (declared == name) {
          return usual;
        }
        names.push_back(declared);
      }
    }
    bridge::RaiseMistake(state, kOwnState,
      bridge::UnknownName(name, "a state that the script declares", names));
  }

  auto OwnIndex(lua_State* state) -> int
  {
    const auto& own = OwnOf(state);
    const auto name = NameOfState(state, kOwnState);
    if (const auto entry = own.slot.FindState(name)) {
      PushStateValue(state, *entry);
      return 1;
    }
    CheckDeclared(state, own.slot, name);
    lua_pushnil(state);
    return 1;
  }

  //! Those who listen to the state are told when the phase is over.
  auto TellOfChange(lua_State* state, const scene::SceneNode& node,
    const Slot::StateEntry& entry) -> void
  {
    if (!IsListenedTo(state, EventKind::kChanged, entry.name, NumberOf(node))) {
      return;
    }
    QueueMessage(state,
      {
        .kind = EventKind::kChanged,
        .name = entry.name,
        .things = { NumberOf(node) },
        .phase = GetActiveEventPhase(state),
        .push_values = [entry, node](lua_State* listener) -> void {
          PushStateValue(listener, entry);
          (void)PushSceneNode(listener, node);
        },
        .is_awaited = {},
      });
  }

  auto OwnNewIndex(lua_State* state) -> int
  {
    auto& own = OwnOf(state);
    const auto name = NameOfState(state, kOwnState);
    const auto& usual = CheckDeclared(state, own.slot, name);
    const auto value = StackValue { state, kValue };
    auto entry = Slot::StateEntry { .name = name, .value = usual, .node = {} };
    const auto is_no_node
      = value.IsNil() && std::holds_alternative<data::ScriptNodeParam>(usual);
    if (!is_no_node) {
      const auto given
        = bridge::Conversion<api::scene::GivenValue>::Read(value);
      if (!given) {
        bridge::RaiseMistake(
          state, kOwnState, bridge::Within(name, given.error()));
      }
      const auto fitting = api::scene::Fit(usual, *given, own.script.Node());
      if (!fitting) {
        bridge::RaiseMistake(
          state, kOwnState, bridge::Within(name, fitting.error()));
      }
      entry.value = fitting->value;
      if (fitting->node) {
        entry.node = fitting->node->GetHandle();
      }
    }
    const auto present = own.slot.FindState(name);
    const auto is_same = present != nullptr && *present == entry;
    // When the script has been taken off, nobody looks any more.
    if (!is_same && own.script.Find() != nullptr
      && own.script.Node().GetScripting().SetState(own.slot, entry)) {
      TellOfChange(state, own.script.Node(), entry);
    }
    return 0;
  }

  auto OwnIter(lua_State* state) -> int
  {
    const auto& own = OwnOf(state);
    return PushLoop(
      state, [state, &own] -> void { SetEntries(state, own.slot); });
  }

  struct StateFunctions {
    int tag;
    lua_CFunction index;
    lua_CFunction new_index;
    lua_CFunction iter;
  };

  //! Pushes a thing whose fields are looked up by these functions. A read of
  //! `bot.state.health` makes nothing but this.
  template <typename T>
  auto PushLookedUp(lua_State* state, T thing, const StateFunctions& functions)
    -> void
  {
    lua_getuserdatametatable(state, functions.tag);
    const auto is_known = !lua_isnil(state, -1);
    lua_pop(state, 1);
    if (!is_known) {
      lua_newtable(state);
      lua_pushcfunction(state, functions.index, "state.__index");
      lua_setfield(state, -2, "__index");
      lua_pushcfunction(state, functions.new_index, "state.__newindex");
      lua_setfield(state, -2, "__newindex");
      lua_pushcfunction(state, functions.iter, "state.__iter");
      lua_setfield(state, -2, "__iter");
      lua_pushboolean(state, 0);
      lua_setfield(state, -2, "__metatable");
      lua_setreadonly(state, -1, 1);
      lua_setuserdatadtor(state, functions.tag, Destroy<T>);
      lua_setuserdatametatable(state, functions.tag);
    }
    void* const memory
      = lua_newuserdatataggedwithmetatable(state, sizeof(T), functions.tag);
    std::construct_at(static_cast<T*>(memory), std::move(thing));
  }

  auto SpeakerOf(const NodeScript& script) -> Speaker
  {
    const auto slot = script.Find();
    CHECK_NOTNULL_F(slot, "the script is gone");
    return { .script = script, .slot = *slot };
  }

  //=== Speaking ===--------------------------------------------------------//

  //! Reads an argument, or raises what is wrong with it.
  template <typename T>
  auto CheckArgument(
    lua_State* state, const int index, const std::string_view name) -> T
  {
    auto read = bridge::Conversion<T>::Read(StackValue { state, index });
    if (!read) {
      bridge::RaiseMistake(state, kSay, bridge::Within(name, read.error()));
    }
    return *std::move(read);
  }

  auto CheckSaid(lua_State* state, const Slot& slot, const std::string& message)
    -> const data::ScriptMessage&
  {
    auto names = std::vector<std::string_view> {};
    if (slot.Asset() != nullptr) {
      for (const auto& declared : slot.Asset()->Declarations().says) {
        if (declared.name == message) {
          return declared;
        }
        names.push_back(declared.name);
      }
    }
    bridge::RaiseMistake(state, kSay,
      bridge::UnknownName(message, "in what the script says", names));
  }

  //! The node and all that contain it, the nearest first, and the scene.
  auto AllUpwards(scene::SceneNode node) -> std::vector<std::uint64_t>
  {
    auto things = std::vector { NumberOf(node) };
    while (node.IsAlive()) {
      auto parent = node.GetParent();
      if (!parent) {
        break;
      }
      node = *std::move(parent);
      things.push_back(NumberOf(node));
    }
    things.push_back(0);
    return things;
  }

  auto Say(lua_State* state) -> int
  {
    constexpr int kMessage = 2;
    constexpr int kValues = 3;
    constexpr int kOptions = 4;
    const auto& speaker = *static_cast<const Speaker*>(
      lua_touserdata(state, lua_upvalueindex(1)));
    const auto message = CheckArgument<std::string>(state, kMessage, "message");
    const auto& declared = CheckSaid(state, speaker.slot, message);
    const auto given = CheckArgument<std::optional<api::scene::GivenParams>>(
      state, kValues, "values");
    const auto options = CheckArgument<std::optional<api::SendOptions>>(
      state, kOptions, "options");
    const auto& node = speaker.script.Node();
    auto values = api::scene::ToMessageValues(
      declared, given.value_or(api::scene::GivenParams {}), node);
    if (!values) {
      bridge::RaiseMistake(state, kSay, values.error());
    }
    QueueMessage(state,
      {
        .kind = EventKind::kSaid,
        .name = message,
        .things = AllUpwards(node),
        .phase = PhaseToHear(EventListeners { state }, options),
        .push_values = [values = *std::move(values), node](lua_State* listener)
          -> void { PushMessage(listener, values, node); },
        .is_awaited = {},
      });
    return 0;
  }

  //! Calls the function of the script for a message. The upvalues are `self`
  //! and the name of the function.
  auto CallOnMessage(lua_State* state) -> int
  {
    lua_settop(state, 2); // the values and the node
    lua_pushvalue(state, lua_upvalueindex(1));
    lua_pushvalue(state, lua_upvalueindex(2));
    lua_gettable(state, -2); // the function, as the script has it now
    lua_insert(state, 1);
    lua_insert(state, 2); // `self` is the first argument
    lua_call(state, 3, 0);
    return 0;
  }

} // namespace

auto NumberOf(const scene::SceneNode& node) -> std::uint64_t
{
  return node.GetHandle().Handle();
}

auto PhaseToHear(const EventListeners& listeners,
  const std::optional<api::SendOptions>& options) -> std::string_view
{
  return options && options->phase ? NameOfPhase(*options->phase)
                                   : listeners.Phase();
}

auto PushMessage(lua_State* state, const MessageValues& values,
  const scene::SceneNode& node) -> void
{
  lua_createtable(state, 0, static_cast<int>(values.size()));
  for (const auto& [name, value] : values) {
    if (value.node) {
      (void)PushSceneNode(state, *value.node);
    } else {
      (void)PushScriptParam(state, value.value);
    }
    lua_setfield(state, -2, name.c_str());
  }
  lua_setreadonly(state, -1, 1);
  (void)PushSceneNode(state, node);
}

auto PushStateOf(lua_State* state, const NodeState& node) -> void
{
  PushLookedUp(state, node,
    {
      .tag = kTagNodeState,
      .index = OthersIndex,
      .new_index = OthersNewIndex,
      .iter = OthersIter,
    });
}

auto PushOwnState(lua_State* state, const NodeScript& script) -> void
{
  PushLookedUp(state, SpeakerOf(script),
    {
      .tag = kTagOwnState,
      .index = OwnIndex,
      .new_index = OwnNewIndex,
      .iter = OwnIter,
    });
}

auto PushSay(lua_State* state, const NodeScript& script) -> void
{
  void* const memory
    = lua_newuserdatadtor(state, sizeof(Speaker), Destroy<Speaker>);
  std::construct_at(static_cast<Speaker*>(memory), SpeakerOf(script));
  lua_pushcclosure(state, Say, "say", 1);
}

auto ListenToWhatItHears(
  lua_State* state, const NodeScript& script, const int self_index) -> void
{
  const auto speaker = SpeakerOf(script);
  if (speaker.slot.Asset() == nullptr) {
    return;
  }
  const auto self = lua_absindex(state, self_index);
  for (const auto& heard : speaker.slot.Asset()->Declarations().hears) {
    lua_pushvalue(state, self);
    const auto function = "on_" + heard.name;
    lua_pushlstring(state, function.data(), function.size());
    lua_pushcclosure(state, CallOnMessage, "on_message", 2);
    const auto listener = AddEventListener(state, heard.name, -1,
      {
        .kind = EventKind::kTold,
        .thing = NumberOf(script.Node()),
        .is_there = [node = script.Node()] -> bool { return node.IsAlive(); },
        // A lower order is earlier, and so is a higher priority.
        .priority = -speaker.slot.ExecutionOrder(),
      });
    CHECK_F(listener.has_value(), "the script has just been made");
    lua_pop(state, 1); // the function
  }
}

} // namespace oxygen::scripting::bindings
