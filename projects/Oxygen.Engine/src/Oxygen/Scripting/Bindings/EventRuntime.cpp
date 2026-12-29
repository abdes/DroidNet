//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/ScriptPhase.h>
#include <Oxygen/Scripting/Bindings/StackGuard.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Module/RuntimeDiagnostics.h>
#include <Oxygen/Scripting/Monitor/ScriptCallMonitor.h>

namespace oxygen::scripting::bindings {

namespace {
  constexpr int kLuaNoResults = 0;

  constexpr int kLuaNoRef = -1;

  constexpr const char* kEventsRuntimeFieldName = "__oxgn_events_runtime";
  constexpr const char* kEventsRuntimeMetatableName = "oxygen.events.runtime";
  constexpr const char* kDefaultPhaseName = "gameplay";

  struct EventListener {
    std::uint64_t id { 0 };
    std::uint64_t sequence { 0 };
    EventOwnerId owner { 0 };
    std::uint8_t memory_category { 0 };
    //! The only phase in which it is called, if it named one.
    std::optional<core::PhaseId> phase;
    int priority { 0 };
    int callback_ref { kLuaNoRef };
    bool once { false };
    bool connected { true };
  };

  //! To what a function listens.
  struct EventAddress {
    EventKind kind { EventKind::kEverybody };
    std::string name;
    //! See `EventListenerOptions::thing`.
    std::uint64_t thing { 0 };

    auto operator==(const EventAddress&) const -> bool = default;
  };

  struct EventAddressHash {
    auto operator()(const EventAddress& address) const noexcept -> std::size_t
    {
      auto seed = std::hash<std::string> {}(address.name);
      HashCombine(seed, static_cast<std::uint8_t>(address.kind));
      HashCombine(seed, address.thing);
      return seed;
    }
  };

  struct EventBucket {
    std::vector<EventListener> listeners;
    //! See `EventListenerOptions::is_there`.
    std::function<bool()> is_there;
  };

  struct QueuedEvent {
    EventKind kind { EventKind::kEverybody };
    std::string event_name;
    std::string phase_name;
    //! Those of whom it is told. An event for everybody has the 0 only.
    std::vector<std::uint64_t> things { 0 };
    int payload_ref { kLuaNoRef };
    std::function<void(lua_State*)> push_values;
    std::function<bool()> is_awaited;
  };

  //! What the listeners of one event get.
  struct EventArguments {
    std::array<int, 2> refs { kLuaNoRef, kLuaNoRef };
    int count { 1 };
  };

  //! So many addresses are kept before it is asked which things are gone.
  constexpr std::size_t kLeastBucketsToSweep = 32;

  struct EventRuntime {
    std::uint64_t next_listener_id { 1 };
    std::uint64_t next_sequence { 1 };
    EventOwnerId next_owner_id { 1 };
    EventOwnerId active_owner { 0 };
    std::unordered_map<EventOwnerId, std::function<EventOwnerState()>>
      live_owners;
    std::string current_phase { kDefaultPhaseName };
    //! The same, for whoever compares it often.
    core::PhaseId current_phase_id { core::PhaseId::kGameplay };
    bool checks_phases { true };
    observer_ptr<ScriptCallMonitor> monitor;

    //! The listeners of each address, in the order in which they are called.
    std::unordered_map<EventAddress, EventBucket, EventAddressHash> buckets;
    //! When there are so many of them, those of things that are gone are swept
    //! out.
    std::size_t buckets_to_sweep { kLeastBucketsToSweep };

    //! Where each listener is.
    std::unordered_map<std::uint64_t, EventAddress> id_map;

    std::vector<QueuedEvent> queue;
    //! By kind and name: the things have no numbers of their own.
    std::unordered_map<EventAddress, EventStats, EventAddressHash>
      stats_by_event;
  };

  auto IsValidLuaRef(const int ref) noexcept -> bool { return ref >= 0; }

  auto LuaToString(lua_State* state, const int index) -> std::string
  {
    if (const auto* text = lua_tostring(state, index); text != nullptr) {
      return text;
    }
    return "unknown lua error";
  }

  auto FindRuntime(lua_State* state) -> observer_ptr<EventRuntime>
  {
    if (state == nullptr) {
      return nullptr;
    }
    return observer_ptr { static_cast<EventRuntime*>(
      lua_callbacks(state)->userdata) };
  }

  void LuaEventsRuntimeDtor(lua_State* /*state*/, void* p)
  {
    static_cast<EventRuntime*>(p)->~EventRuntime();
  }

  auto EnsureRuntime(lua_State* state) -> observer_ptr<EventRuntime>
  {
    if (state == nullptr) {
      return nullptr;
    }
    if (const auto runtime = FindRuntime(state); runtime != nullptr) {
      return runtime;
    }

    auto* runtime = static_cast<EventRuntime*>(
      lua_newuserdatatagged(state, sizeof(EventRuntime), kTagEventRuntime));
    lua_setuserdatadtor(state, kTagEventRuntime, LuaEventsRuntimeDtor);

    std::construct_at(runtime);

    (void)luaL_newmetatable(state, kEventsRuntimeMetatableName);
    lua_setmetatable(state, -2);
    // The registry keeps it alive, and the pointer of the machine finds it.
    lua_setfield(state, LUA_REGISTRYINDEX, kEventsRuntimeFieldName);
    lua_callbacks(state)->userdata = runtime;
    return observer_ptr { runtime };
  }

  auto EnterPhase(EventRuntime& runtime, const std::string_view name) -> void
  {
    const auto phase = FindPhase(name);
    CHECK_F(phase.has_value(), "scripts have no phase '{}'", name);
    runtime.current_phase = std::string(name);
    runtime.current_phase_id = *phase;
  }

  auto StateOf(lua_State* state, const EventRuntime& runtime,
    const EventOwnerId owner) -> EventOwnerState
  {
    if (owner == 0) {
      return EventOwnerState::kListening;
    }
    const auto found = runtime.live_owners.find(owner);
    if (found == runtime.live_owners.end()) {
      return EventOwnerState::kGone;
    }
    const auto owner_state = found->second();
    if (owner_state == EventOwnerState::kGone) {
      RetireEventListenerOwner(state, owner);
    }
    return owner_state;
  }

  auto UnbindListenerById(
    lua_State* state, EventRuntime& runtime, std::uint64_t listener_id) -> void
  {
    const auto event = runtime.id_map.find(listener_id);
    if (event == runtime.id_map.end()) {
      return;
    }

    for (auto& listener : runtime.buckets[event->second].listeners) {
      if (listener.id == listener_id) {
        if (listener.connected) {
          listener.connected = false;
          if (IsValidLuaRef(listener.callback_ref)) {
            lua_unref(state, listener.callback_ref);
            listener.callback_ref = kLuaNoRef;
          }
        }
        break;
      }
    }

    runtime.id_map.erase(event);
  }

  auto CompactBucket(EventBucket& bucket) -> void
  {
    std::erase_if(bucket.listeners,
      [](const EventListener& listener) { return !listener.connected; });
  }

  auto InsertListenerSorted(std::vector<EventListener>& listeners,
    const EventListener& new_listener) -> void
  {
    const auto compare = [](const EventListener& a, const EventListener& b) {
      if (a.priority != b.priority) {
        return a.priority > b.priority;
      }
      return a.sequence < b.sequence;
    };

    auto it = std::ranges::upper_bound(listeners, new_listener, compare);
    listeners.insert(it, new_listener);
  }

  auto HasListener(const EventRuntime& runtime, const EventAddress& address)
    -> bool
  {
    const auto bucket = runtime.buckets.find(address);
    return bucket != runtime.buckets.end()
      && std::ranges::any_of(
        bucket->second.listeners, &EventListener::connected);
  }

  //! Returns the error that the listener raises, if any.
  auto InvokeListener(lua_State* state, const EventListener& listener,
    const QueuedEvent& event, const EventArguments& arguments)
    -> std::optional<EventListenerFailure>
  {
    const auto stack_guard = StackGuard { state, "InvokeListener" };
    const ScopedEventListenerOwner owner_scope(state, listener.owner);
    const ScriptCallMonitor::Call call(GetCallMonitor(state),
      { .owner = listener.owner, .memory_category = listener.memory_category });

    auto frames = std::vector<detail::ScriptFrame> {};
    detail::PushErrorFrameCollector(state, &frames);
    const auto handler_index = lua_gettop(state);
    lua_getref(state, listener.callback_ref);
    for (const auto ref : std::span(arguments.refs)
           .first(static_cast<std::size_t>(arguments.count))) {
      if (IsValidLuaRef(ref)) {
        lua_getref(state, ref);
      } else {
        lua_pushnil(state);
      }
    }

    auto failure = std::optional<EventListenerFailure> {};
    const auto status
      = lua_pcall(state, arguments.count, kLuaNoResults, handler_index);
    CHECK_F(status != LUA_ERRERR,
      "lua_pcall returned LUA_ERRERR in Events.InvokeListener");
    if (status != LUA_OK) {
      failure = EventListenerFailure {
        .owner = listener.owner,
        .kind = event.kind,
        .event_name = event.event_name,
        .error = LuaToString(state, -1),
        .frames = std::move(frames),
      };
      lua_pop(state, 1); // error object
    }
    lua_pop(state, 1); // handler
    return failure;
  }

  //! Holds what the listeners get, for as long as they are called.
  auto HoldArguments(lua_State* state, const QueuedEvent& event)
    -> EventArguments
  {
    if (!event.push_values) {
      return { .refs = { event.payload_ref, kLuaNoRef }, .count = 1 };
    }
    const auto stack_guard = StackGuard { state, "HoldArguments" };
    event.push_values(state);
    auto arguments = EventArguments { .refs = {}, .count = 2 };
    arguments.refs.at(0) = lua_ref(state, -2);
    arguments.refs.at(1) = lua_ref(state, -1);
    lua_pop(state, 2);
    return arguments;
  }

  //! Calls those who listen at one address.
  auto CallListeners(lua_State* state, EventRuntime& runtime,
    const EventAddress& address, const QueuedEvent& event,
    const EventArguments& arguments, EventStats& stats,
    std::vector<EventListenerFailure>& failures) -> void
  {
    const auto phase = runtime.current_phase_id;
    auto listener_ids = std::vector<std::uint64_t> {};
    if (const auto bucket = runtime.buckets.find(address);
      bucket != runtime.buckets.end()) {
      for (const auto& listener : bucket->second.listeners) {
        if (listener.phase.value_or(phase) == phase) {
          listener_ids.push_back(listener.id);
        }
      }
    }
    for (const auto listener_id : listener_ids) {
      // A function that is called can add listeners, and end scripts.
      const auto bucket = runtime.buckets.find(address);
      if (bucket == runtime.buckets.end()) {
        return;
      }
      const auto& listeners = bucket->second.listeners;
      const auto found
        = std::ranges::find(listeners, listener_id, &EventListener::id);
      if (found == listeners.end() || !found->connected) {
        continue;
      }
      const auto listener = *found;
      if (StateOf(state, runtime, listener.owner)
        != EventOwnerState::kListening) {
        continue;
      }

      if (auto failure = InvokeListener(state, listener, event, arguments)) {
        ++stats.errors;
        failures.push_back(std::move(*failure));
        // The owner's other listeners are not called any more either.
        RetireEventListenerOwner(state, listener.owner);
      } else {
        ++stats.fired;
      }

      if (listener.once) {
        UnbindListenerById(state, runtime, listener.id);
      }
    }
    if (const auto bucket = runtime.buckets.find(address);
      bucket != runtime.buckets.end()) {
      CompactBucket(bucket->second);
    }
  }

  //! Forgets the listeners of things that are gone. A thing can say something
  //! and go, so those of whom something waits stay.
  auto SweepBuckets(lua_State* state, EventRuntime& runtime) -> void
  {
    if (runtime.buckets.size() < runtime.buckets_to_sweep) {
      return;
    }
    auto awaited = std::unordered_set<std::uint64_t> {};
    for (const auto& event : runtime.queue) {
      awaited.insert(event.things.begin(), event.things.end());
    }
    std::erase_if(runtime.buckets, [&](auto& entry) -> bool {
      auto& [address, bucket] = entry;
      if (address.thing == 0 || awaited.contains(address.thing)) {
        return false;
      }
      const auto is_gone = bucket.is_there && !bucket.is_there();
      for (const auto& listener : bucket.listeners) {
        if (!listener.connected) {
          continue;
        }
        if (!is_gone) {
          return false;
        }
        lua_unref(state, listener.callback_ref);
        runtime.id_map.erase(listener.id);
      }
      return true;
    });
    runtime.buckets_to_sweep
      = std::max(kLeastBucketsToSweep, 2 * runtime.buckets.size());
  }

} // namespace

auto CreateEventListenerOwner(
  lua_State* state, std::function<EventOwnerState()> find_state) -> EventOwnerId
{
  const auto runtime = EnsureRuntime(state);
  if (runtime == nullptr) {
    throw std::runtime_error(
      "Cannot allocate an event owner without a Lua runtime.");
  }
  if (runtime->next_owner_id == std::numeric_limits<EventOwnerId>::max()) {
    throw std::overflow_error(
      "Script event owner identity space is exhausted.");
  }
  if (!find_state) {
    throw std::invalid_argument("An event owner has to say what it does.");
  }
  const auto owner = runtime->next_owner_id;
  runtime->live_owners.emplace(owner, std::move(find_state));
  ++runtime->next_owner_id;
  return owner;
}

auto GetActiveEventListenerOwner(lua_State* state) -> EventOwnerId
{
  const auto runtime = FindRuntime(state);
  return runtime == nullptr ? 0 : runtime->active_owner;
}

ScopedEventListenerOwner::ScopedEventListenerOwner(
  lua_State* state, const EventOwnerId owner)
  : state_(state)
{
  if (const auto runtime = EnsureRuntime(state_); runtime != nullptr) {
    previous_ = runtime->active_owner;
    runtime->active_owner = owner;
  }
}

ScopedEventListenerOwner::~ScopedEventListenerOwner()
{
  if (const auto runtime = FindRuntime(state_); runtime != nullptr) {
    runtime->active_owner = previous_;
  }
}

auto RetireEventListenerOwner(lua_State* state, const EventOwnerId owner)
  -> void
{
  if (owner == 0) {
    return;
  }
  const auto runtime = FindRuntime(state);
  if (runtime == nullptr) {
    return;
  }
  runtime->live_owners.erase(owner);
  // Reuse identity-based disconnection. Dispatch snapshots contain IDs rather
  // than element references, so even callback-time cleanup can compact safely.
  for (auto& bucket : runtime->buckets | std::views::values) {
    for (const auto& listener : bucket.listeners) {
      if (listener.owner == owner && listener.connected) {
        UnbindListenerById(state, *runtime, listener.id);
      }
    }
    CompactBucket(bucket);
  }
  std::erase_if(runtime->buckets, [](const auto& entry) -> bool {
    return entry.first.thing != 0 && entry.second.listeners.empty();
  });
}

auto AddEventListener(lua_State* state, const std::string_view event_name,
  const int callback_index, const EventListenerOptions& options)
  -> std::optional<std::uint64_t>
{
  const auto runtime = EnsureRuntime(state);
  if (runtime == nullptr
    || StateOf(state, *runtime, runtime->active_owner)
      == EventOwnerState::kGone) {
    return std::nullopt;
  }
  const auto listener = EventListener {
    .id = runtime->next_listener_id++,
    .sequence = runtime->next_sequence++,
    .owner = runtime->active_owner,
    .memory_category = runtime->monitor != nullptr
      ? runtime->monitor->CurrentCaller().memory_category
      : std::uint8_t { 0 },
    .phase = options.phase,
    .priority = options.priority,
    .callback_ref = lua_ref(state, callback_index),
    .once = options.once,
    .connected = true,
  };
  const auto address = EventAddress {
    .kind = options.kind,
    .name = std::string(event_name),
    .thing = options.thing,
  };
  auto& bucket = runtime->buckets[address];
  bucket.is_there = options.is_there;
  InsertListenerSorted(bucket.listeners, listener);
  runtime->id_map.emplace(listener.id, address);
  return listener.id;
}

auto EventListeners::Add(const std::string_view event_name,
  const int callback_index, const EventListenerOptions& options) const
  -> Result<std::uint64_t, api::Mistake>
{
  const auto listener
    = AddEventListener(state_, event_name, callback_index, options);
  if (!listener) {
    return Err(api::Mistake {
      .subject = {},
      .message = "cannot register a listener for a retired script instance",
    });
  }
  return Ok(*listener);
}

auto EventListeners::Remove(const std::uint64_t listener) const -> void
{
  if (const auto runtime = FindRuntime(state_); runtime != nullptr) {
    UnbindListenerById(state_, *runtime, listener);
  }
}

auto EventListeners::Has(const std::uint64_t listener) const -> bool
{
  const auto runtime = FindRuntime(state_);
  return runtime != nullptr && runtime->id_map.contains(listener);
}

auto EventListeners::Queue(QueuedMessage message) const -> void
{
  QueueMessage(state_, std::move(message));
}

auto EventListeners::Phase() const -> std::string_view
{
  return GetActiveEventPhase(state_);
}

auto CountEventListeners(lua_State* state, const std::string_view event_name)
  -> std::size_t
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  const auto found = runtime->buckets.find({ .name = std::string(event_name) });
  return found == runtime->buckets.end()
    ? 0
    : static_cast<std::size_t>(std::ranges::count(
        found->second.listeners, true, &EventListener::connected));
}

auto GetEventStats(lua_State* state, const std::string_view event_name)
  -> EventStats
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  const auto found
    = runtime->stats_by_event.find({ .name = std::string(event_name) });
  return found == runtime->stats_by_event.end() ? EventStats {} : found->second;
}

auto ListEvents(lua_State* state) -> std::vector<EventOverview>
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  auto by_name = std::map<std::pair<std::string, EventKind>, EventOverview> {};
  const auto overview_of
    = [&by_name](const EventAddress& address) -> EventOverview& {
    auto& event = by_name[{ address.name, address.kind }];
    event.kind = address.kind;
    event.name = address.name;
    return event;
  };
  for (const auto& [address, stats] : runtime->stats_by_event) {
    overview_of(address).stats = stats;
  }
  for (const auto& [address, bucket] : runtime->buckets) {
    auto& event = overview_of(address);
    for (const auto& listener : bucket.listeners) {
      if (listener.connected) {
        event.listeners.push_back(
          { .owner = listener.owner, .phase = listener.phase });
      }
    }
  }
  auto events = std::vector<EventOverview> {};
  for (auto& event : by_name | std::views::values) {
    events.push_back(std::move(event));
  }
  return events;
}

auto IsListenedTo(lua_State* state, const EventKind kind,
  const std::string_view name, const std::uint64_t thing) -> bool
{
  const auto runtime = FindRuntime(state);
  return runtime != nullptr
    && HasListener(
      *runtime, { .kind = kind, .name = std::string(name), .thing = thing });
}

auto QueueMessage(lua_State* state, QueuedMessage message) -> void
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  if (message.kind == EventKind::kChanged) {
    const auto waiting = std::ranges::find_if(
      runtime->queue, [&message](const QueuedEvent& event) -> bool {
        return event.kind == message.kind && event.event_name == message.name
          && event.things == message.things
          && event.phase_name == message.phase;
      });
    if (waiting != runtime->queue.end()) {
      waiting->push_values = std::move(message.push_values);
      return;
    }
  }
  runtime->queue.push_back(QueuedEvent {
    .kind = message.kind,
    .event_name = std::move(message.name),
    .phase_name = std::string(message.phase),
    .things = std::move(message.things),
    .payload_ref = kLuaNoRef,
    .push_values = std::move(message.push_values),
    .is_awaited = std::move(message.is_awaited),
  });
}

auto QueueEngineEvent(lua_State* state, const std::string_view event_name,
  std::string_view phase_name) -> void
{
  const auto runtime = EnsureRuntime(state);
  if (runtime == nullptr) {
    return;
  }
  runtime->queue.push_back(QueuedEvent {
    .event_name = std::string(event_name),
    .phase_name = std::string(phase_name),
  });
}

auto QueueEngineEventWithPayload(lua_State* state,
  const std::string_view event_name, const std::string_view phase_name,
  const int payload_index) -> void
{
  const auto runtime = EnsureRuntime(state);
  if (runtime == nullptr) {
    return;
  }

  int payload_ref = kLuaNoRef;
  if (payload_index != 0) {
    payload_ref = lua_ref(state, payload_index); // leaves it on the stack
  }

  runtime->queue.push_back(QueuedEvent {
    .event_name = std::string(event_name),
    .phase_name = std::string(phase_name),
    .payload_ref = payload_ref,
  });
}

auto SetActiveEventPhase(lua_State* state, const std::string_view phase_name)
  -> void
{
  const auto runtime = EnsureRuntime(state);
  if (runtime == nullptr) {
    return;
  }
  EnterPhase(*runtime, phase_name);
}

auto GetActiveEventPhase(lua_State* state) -> std::string_view
{
  const auto runtime = EnsureRuntime(state);
  if (runtime == nullptr) {
    return {};
  }
  return runtime->current_phase;
}

auto SetCallMonitor(
  lua_State* state, const observer_ptr<ScriptCallMonitor> monitor) -> void
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  runtime->monitor = monitor;
}

auto GetCallMonitor(lua_State* state) -> observer_ptr<ScriptCallMonitor>
{
  const auto runtime = FindRuntime(state);
  return runtime == nullptr ? nullptr : runtime->monitor;
}

auto SetPhaseChecks(lua_State* state, const bool enabled) -> void
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  runtime->checks_phases = enabled;
}

auto GetPhaseToCheck(lua_State* state) -> std::optional<core::PhaseId>
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  return runtime->checks_phases ? std::optional { runtime->current_phase_id }
                                : std::nullopt;
}

auto DispatchEventsForPhase(lua_State* state, const std::string_view phase_name)
  -> std::vector<EventListenerFailure>
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);

  EnterPhase(*runtime, phase_name);

  // Remove only this initial phase batch before invoking callbacks. Newly
  // emitted events stay queued, with their payload refs, for the next dispatch.
  std::vector<QueuedEvent> dispatch;
  std::vector<QueuedEvent> retained;
  dispatch.reserve(runtime->queue.size());
  retained.reserve(runtime->queue.size());
  const auto waits_for_a_script = [&runtime](const QueuedEvent& event) -> bool {
    return event.is_awaited
      && !HasListener(*runtime,
        {
          .kind = event.kind,
          .name = event.event_name,
          .thing = event.things.front(),
        })
      && event.is_awaited();
  };
  for (auto& event : runtime->queue) {
    const auto is_heard
      = event.phase_name == phase_name && !waits_for_a_script(event);
    (is_heard ? dispatch : retained).push_back(std::move(event));
  }
  runtime->queue.swap(retained);

  auto failures = std::vector<EventListenerFailure> {};
  for (const auto& queued : dispatch) {
    auto address
      = EventAddress { .kind = queued.kind, .name = queued.event_name };
    auto& stats = runtime->stats_by_event[address];
    const auto arguments = HoldArguments(state, queued);
    for (const auto thing : queued.things) {
      address.thing = thing;
      CallListeners(
        state, *runtime, address, queued, arguments, stats, failures);
    }
    for (const auto ref : arguments.refs) {
      if (IsValidLuaRef(ref)) {
        lua_unref(state, ref);
      }
    }
  }
  SweepBuckets(state, *runtime);

  return failures;
}

auto ShutdownEventsRuntime(lua_State* state) -> void
{
  if (state == nullptr) {
    return;
  }

  lua_getfield(state, LUA_REGISTRYINDEX, kEventsRuntimeFieldName);
  if (lua_userdatatag(state, -1) != kTagEventRuntime) {
    lua_pop(state, 1);
    return;
  }
  auto* runtime = static_cast<EventRuntime*>(lua_touserdata(state, -1));
  if (runtime == nullptr) {
    lua_pop(state, 1);
    return;
  }

  for (auto& bucket : runtime->buckets | std::views::values) {
    for (auto& listener : bucket.listeners) {
      if (IsValidLuaRef(listener.callback_ref)) {
        lua_unref(state, listener.callback_ref);
        listener.callback_ref = kLuaNoRef;
      }
    }
  }

  for (auto& queued : runtime->queue) {
    if (IsValidLuaRef(queued.payload_ref)) {
      lua_unref(state, queued.payload_ref);
      queued.payload_ref = kLuaNoRef;
    }
  }

  lua_pushnil(state);
  lua_setfield(state, LUA_REGISTRYINDEX, kEventsRuntimeFieldName);
  lua_callbacks(state)->userdata = nullptr;

  lua_pushnil(state);
  lua_setmetatable(state, -2);

  // Runtime userdata is tagged with a Luau destructor (LuaEventsRuntimeDtor).
  // Do not manually destroy here; lua_close/GC will invoke the destructor.
  lua_pop(state, 1);
}

} // namespace oxygen::scripting::bindings
