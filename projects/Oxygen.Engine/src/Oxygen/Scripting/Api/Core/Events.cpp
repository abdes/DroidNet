//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Api/Core/Generated.Events.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/ScriptPhase.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::events {

namespace {

  namespace bridge = bindings::bridge;

  constexpr int kEvent = 1;
  constexpr int kCallback = 2;
  constexpr int kPayload = 2;
  constexpr int kOptions = 3;
  constexpr int kNoPayload = 0;

  //! The argument \p name, which has to have \p type.
  auto CheckArgument(lua_State* state, const char* where, const int position,
    const std::string_view name, const lua_Type type,
    const std::string_view expected) -> bridge::StackValue
  {
    const auto value = bridge::StackValue { state, position };
    if (!value.Is(type)) {
      bridge::RaiseMistake(
        state, where, bridge::Within(name, bridge::WrongType(value, expected)));
    }
    return value;
  }

  auto CheckEventName(lua_State* state, const char* where) -> std::string_view
  {
    const auto name
      = CheckArgument(state, where, kEvent, "event", LUA_TSTRING, "a string")
          .Text();
    if (name.empty()) {
      bridge::RaiseMistake(
        state, where, { .subject = "event", .message = "must not be empty" });
    }
    return name;
  }

  //! Checks that the options have no other names than \p known.
  auto CheckOptions(lua_State* state, const char* where,
    const std::span<const std::string_view> known) -> void
  {
    if (lua_isnoneornil(state, kOptions)) {
      return;
    }
    CheckArgument(state, where, kOptions, "options", LUA_TTABLE, "a table");
    lua_pushnil(state);
    while (lua_next(state, kOptions) != 0) {
      const auto key = bridge::StackValue { state, -2 };
      const auto name = key.Is(LUA_TSTRING) ? key.Text() : key.TypeName();
      if (!std::ranges::contains(known, name)) {
        bridge::RaiseMistake(state, where,
          bridge::Within(
            "options", bridge::UnknownName(name, "an option", known)));
      }
      lua_pop(state, 1);
    }
  }

  //! One of the options, or nothing when a script has left it out.
  template <typename Value>
  auto ReadOption(lua_State* state, const char* where, const char* name)
    -> std::optional<Value>
  {
    if (lua_isnoneornil(state, kOptions)) {
      return std::nullopt;
    }
    lua_getfield(state, kOptions, name);
    const auto read = bridge::Conversion<std::optional<Value>>::Read(
      bridge::StackValue { state, -1 });
    if (!read) {
      bridge::RaiseMistake(state, where,
        bridge::Within("options", bridge::Within(name, read.error())));
    }
    lua_pop(state, 1);
    return *read;
  }

  //! The `phase` of the options, or nothing when a script has left it out.
  auto PhaseOption(lua_State* state, const char* where)
    -> std::optional<core::PhaseId>
  {
    const auto name = ReadOption<std::string>(state, where, "phase");
    if (!name) {
      return std::nullopt;
    }
    const auto phase = bindings::FindPhase(*name);
    if (!phase) {
      bridge::RaiseMistake(state, where,
        {
          .subject = "options.phase",
          .message = "is not a phase in which scripts run",
        });
    }
    return phase;
  }

  auto Listen(lua_State* state, const char* where, const bool once) -> int
  {
    const auto name = CheckEventName(state, where);
    CheckArgument(
      state, where, kCallback, "callback", LUA_TFUNCTION, "a function");
    CheckOptions(
      state, where, std::to_array<std::string_view>({ "phase", "priority" }));
    const auto listener = bindings::AddEventListener(state, name, kCallback,
      {
        .phase = PhaseOption(state, where),
        .priority = ReadOption<int>(state, where, "priority").value_or(0),
        .once = once,
      });
    if (!listener) {
      bridge::RaiseMistake(state, where,
        {
          .subject = {},
          .message = "cannot register a listener for a retired script "
                     "instance",
        });
    }
    bridge::Handle<EventConnection>::Push(state, EventConnection { *listener });
    return 1;
  }

  //! The engine alone tells of what happens in it.
  auto IsOfTheEngine(const std::string_view event) -> bool
  {
    constexpr auto kPrefixes = std::to_array<std::string_view>({
      "app.",
      "frame.",
      "input.",
      "scene.",
      "render.",
      "physics.",
    });
    return std::ranges::any_of(
      kPrefixes, [event](const std::string_view prefix) -> bool {
        return event.starts_with(prefix);
      });
  }

  auto SetCount(lua_State* state, const char* field, const std::uint64_t count)
    -> void
  {
    lua_pushnumber(state, static_cast<double>(count));
    lua_setfield(state, -2, field);
  }

} // namespace

auto On(lua_State* state) -> int
{
  return Listen(state, kEventsOn.full_name, false);
}

auto Once(lua_State* state) -> int
{
  return Listen(state, kEventsOnce.full_name, true);
}

auto Emit(lua_State* state) -> int
{
  const auto* const where = kEventsEmit.full_name;
  const auto name = CheckEventName(state, where);
  if (IsOfTheEngine(name)) {
    bridge::RaiseMistake(state, where,
      {
        .subject = "event",
        .message
        = fmt::format("cannot be '{}', which only the engine emits", name),
      });
  }
  CheckOptions(state, where, std::to_array<std::string_view>({ "phase" }));
  const auto named = PhaseOption(state, where);
  const auto phase = named ? bindings::NameOfPhase(*named)
                           : bindings::GetActiveEventPhase(state);
  const int payload = lua_isnoneornil(state, kPayload) ? kNoPayload : kPayload;
  bindings::QueueEngineEventWithPayload(state, name, phase, payload);
  return 0;
}

auto ListenerCount(lua_State* state) -> int
{
  const auto name = CheckEventName(state, kEventsListenerCount.full_name);
  const auto count = bindings::CountEventListeners(state, name);
  lua_pushnumber(state, static_cast<double>(count));
  return 1;
}

auto Stats(lua_State* state) -> int
{
  const auto name = CheckEventName(state, kEventsStats.full_name);
  const auto stats = bindings::GetEventStats(state, name);
  lua_createtable(state, 0, 4);
  SetCount(state, "fired", stats.fired);
  SetCount(state, "listeners", bindings::CountEventListeners(state, name));
  SetCount(state, "errors", stats.errors);
  SetCount(state, "dropped", stats.dropped);
  return 1;
}

auto GetConnected(const Asking& now, const EventConnection& self) -> bool
{
  return now.Listeners().Has(self.Listener());
}

auto Disconnect(const Asking& now, const EventConnection& self) -> void
{
  now.Listeners().Remove(self.Listener());
}

} // namespace oxygen::scripting::api::events
