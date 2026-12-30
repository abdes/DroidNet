//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Module/RuntimeDiagnostics.h>
#include <Oxygen/Scripting/api_export.h>

struct lua_State;

namespace oxygen::scripting {
class ScriptCallMonitor;
}

namespace oxygen::scripting::bindings {

//! Zero denotes listeners registered by the global module environment.
using EventOwnerId = std::uint64_t;

//! What an event is. Names of one kind have nothing to do with the same names
//! of another.
enum class EventKind : std::uint8_t {
  //! The engine tells it to everybody.
  kEverybody,
  //! Somebody has told a thing something, and its script has a function for it.
  kTold,
  //! A thing has said something about itself.
  kSaid,
  //! The state of a thing has changed.
  kChanged,
};

//! An error that a listener raised.
struct EventListenerFailure {
  EventOwnerId owner { 0 };
  EventKind kind { EventKind::kEverybody };
  std::string event_name;
  //! The error of Luau, and the functions that ran.
  std::string error;
  std::vector<detail::ScriptFrame> frames;
};

//! What an owner does with an event.
enum class EventOwnerState : std::uint8_t {
  kListening,
  //! Its listeners stay, and hear nothing until it listens again.
  kSilent,
  //! It has ended, and its listeners with it.
  kGone,
};

//! Allocates a unique listener owner for one script-runtime incarnation.
//! Throws if owner identity space is exhausted; identities are never reused.
//! `find_state` must not retain the scene or references into slot storage.
auto CreateEventListenerOwner(lua_State* state,
  std::function<EventOwnerState()> find_state) -> EventOwnerId;

//! Retires a non-global owner, releasing listeners and rejecting new
//! registrations.
auto RetireEventListenerOwner(lua_State* state, EventOwnerId owner) -> void;

//! The owner that listeners made now belong to: the instance whose code runs,
//! or zero.
auto GetActiveEventListenerOwner(lua_State* state) -> EventOwnerId;

//! Attributes listener registration to the active script-runtime incarnation.
class ScopedEventListenerOwner final {
public:
  ScopedEventListenerOwner(lua_State* state, EventOwnerId owner);
  ~ScopedEventListenerOwner();

  OXYGEN_MAKE_NON_COPYABLE(ScopedEventListenerOwner)
  OXYGEN_MAKE_NON_MOVABLE(ScopedEventListenerOwner)

private:
  lua_State* state_;
  EventOwnerId previous_ { 0 };
};

struct EventListenerOptions {
  EventKind kind { EventKind::kEverybody };
  //! The number of the node that it listens to, or 0 for no node in particular:
  //! an event for everybody, or anything that is said in the scene.
  std::uint64_t thing { 0 };
  //! Whether the node still exists. What listens to one that is gone is
  //! forgotten. Empty when there is no node.
  std::function<bool()> is_there;
  //! The only phase in which the listener is called. Without one, it is called
  //! in whichever phase the event is heard.
  std::optional<core::PhaseId> phase;
  //! A listener with a larger number is called earlier.
  int priority { 0 };
  //! Whether it is called for one event only.
  bool once { false };
};

struct EventStats {
  std::uint64_t fired { 0 };
  std::uint64_t errors { 0 };
  std::uint64_t dropped { 0 };
};

//! Calls the function at \p callback_index for each event, for the active
//! owner. Returns the listener, or nothing when this owner has ended.
auto AddEventListener(lua_State* state, std::string_view event_name,
  int callback_index, const EventListenerOptions& options)
  -> std::optional<std::uint64_t>;

//! Something for the scripts of a thing, or for those who listen to it.
struct QueuedMessage {
  EventKind kind { EventKind::kSaid };
  std::string name;
  //! Those of whom it is told, by their numbers, in this order.
  std::vector<std::uint64_t> things;
  //! In which phase it is heard.
  std::string_view phase;
  //! Pushes two values for the listeners: what is told, and a node.
  std::function<void(lua_State*)> push_values;
  //! Whether a script that hears it has still to start. Then it waits.
  std::function<bool()> is_awaited;
};

//! The functions that listen to events, by the number that `AddEventListener`
//! has given.
class EventListeners {
public:
  explicit EventListeners(lua_State* state)
    : state_(state)
  {
  }

  //! Calls the function at \p callback_index for each event, for the active
  //! owner. An owner that has ended cannot listen any more.
  [[nodiscard]] auto Add(std::string_view event_name, int callback_index,
    const EventListenerOptions& options) const
    -> Result<std::uint64_t, api::Mistake>;
  [[nodiscard]] auto Has(std::uint64_t listener) const -> bool;
  auto Remove(std::uint64_t listener) const -> void;

  //! Sends a message to those who listen: see `QueueMessage`.
  auto Queue(QueuedMessage message) const -> void;
  //! The phase that runs, as scripts call it.
  [[nodiscard]] auto Phase() const -> std::string_view;

private:
  lua_State* state_;
};

//! Whether anybody listens to this name of the thing.
auto IsListenedTo(lua_State* state, EventKind kind, std::string_view name,
  std::uint64_t thing) -> bool;

//! Has a message heard when its phase comes. A change of the same state that
//! waits already is replaced: only the last one counts.
auto QueueMessage(lua_State* state, QueuedMessage message) -> void;

auto CountEventListeners(lua_State* state, std::string_view event_name)
  -> std::size_t;
auto GetEventStats(lua_State* state, std::string_view event_name) -> EventStats;

struct ListenerOverview {
  EventOwnerId owner { 0 };
  //! The only phase in which it listens, if it named one.
  std::optional<core::PhaseId> phase;
};

struct EventOverview {
  EventKind kind { EventKind::kEverybody };
  std::string name;
  //! In the order in which they are called.
  std::vector<ListenerOverview> listeners;
  EventStats stats;
};

//! Every event that somebody listened to or that was heard, by name. The
//! listeners of all things are together.
OXGN_SCRP_NDAPI auto ListEvents(lua_State* state) -> std::vector<EventOverview>;

auto QueueEngineEvent(lua_State* state, std::string_view event_name,
  std::string_view phase_name) -> void;
OXGN_SCRP_API auto QueueEngineEventWithPayload(lua_State* state,
  std::string_view event_name, std::string_view phase_name, int payload_index)
  -> void;

auto SetActiveEventPhase(lua_State* state, std::string_view phase_name) -> void;
OXGN_SCRP_NDAPI auto GetActiveEventPhase(lua_State* state) -> std::string_view;

//! Who watches the calls into scripts, or null.
auto SetCallMonitor(lua_State* state, observer_ptr<ScriptCallMonitor> monitor)
  -> void;
auto GetCallMonitor(lua_State* state) -> observer_ptr<ScriptCallMonitor>;

//! Whether scripts are told that they call a function in the wrong phase.
auto SetPhaseChecks(lua_State* state, bool enabled) -> void;

//! The phase in which scripts run now, or nothing when nobody checks it.
auto GetPhaseToCheck(lua_State* state) -> std::optional<core::PhaseId>;

//! Calls the listeners of the events that wait for this phase. An owner whose
//! listener fails is retired; it can fail once.
auto DispatchEventsForPhase(lua_State* state, std::string_view phase_name)
  -> std::vector<EventListenerFailure>;

auto ShutdownEventsRuntime(lua_State* state) -> void;

} // namespace oxygen::scripting::bindings
