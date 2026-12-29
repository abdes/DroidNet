//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Scripting/Bindings/Vocabulary/LuauType.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

struct lua_State;

namespace oxygen::scripting::api::events {

//! What a script gets for a function that listens to an event. The function
//! goes on to listen when the script lets go of it.
class EventConnection {
public:
  explicit EventConnection(const std::uint64_t listener)
    : listener_(listener)
  {
  }

  [[nodiscard]] auto Listener() const -> std::uint64_t { return listener_; }

  auto operator==(const EventConnection&) const -> bool = default;

private:
  std::uint64_t listener_;
};

//! In which phase a listener is called, and before which others. Without a
//! phase, it hears the event whenever it comes.
inline constexpr LuauType kEventListenOptions {
  .name = "EventListenOptions",
  .definition = "{ phase: string?, priority: number? }",
};

inline constexpr LuauType kEventEmitOptions {
  .name = "EventEmitOptions",
  .definition = "{ phase: string? }",
};

inline constexpr LuauType kEventStats {
  .name = "EventStats",
  .definition = "{ fired: number, listeners: number, errors: number, "
                "dropped: number }",
};

//! Calls `callback` with each event that has this name.
//! \luau (event: string, callback: (payload: any) -> (),
//!   options: EventListenOptions?) -> EventConnection
auto On(lua_State* state) -> int;

//! Calls `callback` with the next event that has this name, and never again.
//! \luau (event: string, callback: (payload: any) -> (),
//!   options: EventListenOptions?) -> EventConnection
auto Once(lua_State* state) -> int;

//! Tells all listeners of this name, the next time that the phase comes.
//! \luau (event: string, payload: any?, options: EventEmitOptions?) -> ()
auto Emit(lua_State* state) -> int;

//! How many listeners an event has, in all phases.
//! \luau (event: string) -> number
auto ListenerCount(lua_State* state) -> int;

//! How often listeners of an event were called, and how often one failed.
//! \luau (event: string) -> EventStats
auto Stats(lua_State* state) -> int;

//! Whether the function still listens.
auto GetConnected(const Asking& now, const EventConnection& self) -> bool;

//! Ends the listening. The function is not called any more.
auto Disconnect(const Asking& now, const EventConnection& self) -> void;

} // namespace oxygen::scripting::api::events
