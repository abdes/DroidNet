//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Events.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kEventsOn
  = LuauFunctionNames<&oxygen::scripting::api::events::On> {
      .name = "on",
      .full_name = "oxygen.events.on",
      .type = "(event: string, callback: (payload: any) -> (), options: EventListenOptions?) -> EventConnection",
      .comment = "Calls `callback` with each event that has this name.",
    };

inline constexpr auto kEventsOnce
  = LuauFunctionNames<&oxygen::scripting::api::events::Once> {
      .name = "once",
      .full_name = "oxygen.events.once",
      .type = "(event: string, callback: (payload: any) -> (), options: EventListenOptions?) -> EventConnection",
      .comment = "Calls `callback` with the next event that has this name, and never again.",
    };

inline constexpr auto kEventsEmit
  = LuauFunctionNames<&oxygen::scripting::api::events::Emit> {
      .name = "emit",
      .full_name = "oxygen.events.emit",
      .type = "(event: string, payload: any?, options: EventEmitOptions?) -> ()",
      .comment = "Tells all listeners of this name, the next time that the phase comes.",
    };

inline constexpr auto kEventsListenerCount
  = LuauFunctionNames<&oxygen::scripting::api::events::ListenerCount> {
      .name = "listener_count",
      .full_name = "oxygen.events.listener_count",
      .type = "(event: string) -> number",
      .comment = "How many listeners an event has, in all phases.",
    };

inline constexpr auto kEventsStats
  = LuauFunctionNames<&oxygen::scripting::api::events::Stats> {
      .name = "stats",
      .full_name = "oxygen.events.stats",
      .type = "(event: string) -> EventStats",
      .comment = "How often listeners of an event were called, and how often one failed.",
    };

inline constexpr auto kEventsEventConnectionGetConnected
  = FunctionNames<For<const oxygen::scripting::api::events::EventConnection &>(&oxygen::scripting::api::events::GetConnected)> {
      .name = "connected",
      .full_name = "EventConnection.connected",
      .parameters = { "self" },
      .comment = "Whether the function still listens.",
    };

inline constexpr auto kEventsEventConnectionDisconnect
  = FunctionNames<For<const oxygen::scripting::api::events::EventConnection &>(&oxygen::scripting::api::events::Disconnect)> {
      .name = "disconnect",
      .full_name = "EventConnection:disconnect",
      .parameters = { "self" },
      .comment = "Ends the listening. The function is not called any more.",
    };

//! What `Events.h` declares.
struct CoreEvents {
  static constexpr const char* kPath = "events";
  static constexpr auto kMembers = std::tuple {
    TypeAlias<oxygen::scripting::api::events::kEventListenOptions> {},
    TypeAlias<oxygen::scripting::api::events::kEventEmitOptions> {},
    TypeAlias<oxygen::scripting::api::events::kEventStats> {},
    LuauFunction<kEventsOn> {},
    LuauFunction<kEventsOnce> {},
    LuauFunction<kEventsEmit> {},
    LuauFunction<kEventsListenerCount> {},
    LuauFunction<kEventsStats> {},
    Property<kEventsEventConnectionGetConnected> {},
    Function<kEventsEventConnectionDisconnect> {},
  };
};

} // namespace oxygen::scripting::api
