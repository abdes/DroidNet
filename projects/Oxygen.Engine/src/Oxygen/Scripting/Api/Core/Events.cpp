//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Api/Core/Generated.Events.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/Listening.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::events {

namespace {

  namespace bridge = bindings::bridge;

  constexpr int kEvent = 1;
  constexpr int kCallback = 2;
  constexpr int kOptions = 3;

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

  //! What a script says of itself is no event of the engine.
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

  auto Listen(lua_State* state, const char* where, const bool once) -> int
  {
    const auto name = CheckEventName(state, where);
    if (!IsOfTheEngine(name)) {
      bridge::RaiseMistake(state, where,
        {
          .subject = "event",
          .message = fmt::format("is no event of the engine: '{}'. What a "
                                 "script says is heard with 'node:on'",
            name),
        });
    }
    CheckArgument(
      state, where, kCallback, "callback", LUA_TFUNCTION, "a function");
    const auto given = bridge::Conversion<std::optional<ListenOptions>>::Read(
      bridge::StackValue { state, kOptions });
    if (!given) {
      bridge::RaiseMistake(
        state, where, bridge::Within("options", given.error()));
    }
    const auto options = given->value_or(ListenOptions {});
    const auto listener
      = bindings::EventListeners { state }.Add(name, kCallback,
        {
          .phase = options.phase,
          .priority = options.priority,
          .once = once,
        });
    if (!listener) {
      bridge::RaiseMistake(state, where, listener.error());
    }
    bridge::Handle<EventConnection>::Push(state, EventConnection { *listener });
    return 1;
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
