//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/ScriptPhase.h>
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
    // Event/Phase are implicitly handled by the bucket
    int priority { 0 };
    int callback_ref { kLuaNoRef };
    bool once { false };
    bool connected { true };
  };

  struct EventBucket {
    std::vector<EventListener> listeners;
  };

  struct ListenerLocation {
    std::string event_name;
    std::string phase_name;
  };

  struct QueuedEvent {
    std::string event_name;
    std::string phase_name;
    int payload_ref { kLuaNoRef };
  };

  struct EventRuntime {
    std::uint64_t next_listener_id { 1 };
    std::uint64_t next_sequence { 1 };
    EventOwnerId next_owner_id { 1 };
    EventOwnerId active_owner { 0 };
    std::unordered_map<EventOwnerId, std::function<bool()>> live_owners;
    std::string current_phase { kDefaultPhaseName };
    //! The same, for whoever compares it often.
    core::PhaseId current_phase_id { core::PhaseId::kGameplay };
    bool checks_phases { true };
    observer_ptr<ScriptCallMonitor> monitor;

    // Primary Storage: EventName -> PhaseName -> Bucket (Sorted Listeners)
    std::unordered_map<std::string,
      std::unordered_map<std::string, EventBucket>>
      buckets;

    // Fast Lookup: ListenerID -> Location
    std::unordered_map<std::uint64_t, ListenerLocation> id_map;

    std::vector<QueuedEvent> queue;
    std::unordered_map<std::string, EventStats> stats_by_event;
  };

  class ScopedLuaStackTop final {
  public:
    OXYGEN_MAKE_NON_COPYABLE(ScopedLuaStackTop)
    OXYGEN_MAKE_NON_MOVABLE(ScopedLuaStackTop)

    explicit ScopedLuaStackTop(lua_State* state) noexcept
      : state_(state)
      , top_(state != nullptr ? lua_gettop(state) : 0)
    {
    }

    ~ScopedLuaStackTop()
    {
      if (state_ != nullptr) {
        const int current_top = lua_gettop(state_);
        CHECK_F(current_top == top_,
          "lua stack imbalance in Events.InvokeListener: entry_top={} "
          "exit_top={}",
          top_, current_top);
      }
    }

  private:
    lua_State* state_ { nullptr };
    int top_ { 0 };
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

  auto IsEventOwnerLive(lua_State* state, const EventRuntime& runtime,
    const EventOwnerId owner) -> bool
  {
    if (owner == 0) {
      return true;
    }
    const auto found = runtime.live_owners.find(owner);
    if (found == runtime.live_owners.end()) {
      return false;
    }
    if (!found->second()) {
      RetireEventListenerOwner(state, owner);
      return false;
    }
    return true;
  }

  auto FindListenerLocation(const EventRuntime& runtime,
    std::uint64_t listener_id) -> observer_ptr<const ListenerLocation>
  {
    const auto it = runtime.id_map.find(listener_id);
    return it == runtime.id_map.end() ? nullptr : observer_ptr { &it->second };
  }

  auto UnbindListenerById(
    lua_State* state, EventRuntime& runtime, std::uint64_t listener_id) -> void
  {
    const auto loc = FindListenerLocation(runtime, listener_id);
    if (loc == nullptr) {
      return;
    }

    auto& phase_map = runtime.buckets[loc->event_name];
    auto& bucket = phase_map[loc->phase_name];

    for (auto& listener : bucket.listeners) {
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

    runtime.id_map.erase(listener_id);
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

  //! Returns the error that the listener raises, if any.
  auto InvokeListener(lua_State* state, const EventListener& listener,
    const QueuedEvent& event) -> std::optional<EventListenerFailure>
  {
    const ScopedLuaStackTop stack_guard(state);
    const ScopedEventListenerOwner owner_scope(state, listener.owner);
    const ScriptCallMonitor::Call call(GetCallMonitor(state),
      { .owner = listener.owner, .memory_category = listener.memory_category });

    auto frames = std::vector<detail::ScriptFrame> {};
    detail::PushErrorFrameCollector(state, &frames);
    const auto handler_index = lua_gettop(state);
    lua_getref(state, listener.callback_ref);
    if (IsValidLuaRef(event.payload_ref)) {
      lua_getref(state, event.payload_ref);
    } else {
      lua_pushnil(state);
    }

    auto failure = std::optional<EventListenerFailure> {};
    const auto status = lua_pcall(state, 1, kLuaNoResults, handler_index);
    CHECK_F(status != LUA_ERRERR,
      "lua_pcall returned LUA_ERRERR in Events.InvokeListener");
    if (status != LUA_OK) {
      failure = EventListenerFailure {
        .owner = listener.owner,
        .event_name = event.event_name,
        .error = LuaToString(state, -1),
        .frames = std::move(frames),
      };
      lua_pop(state, 1); // error object
    }
    lua_pop(state, 1); // handler
    return failure;
  }

} // namespace

auto CreateEventListenerOwner(lua_State* state, std::function<bool()> is_live)
  -> EventOwnerId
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
  if (!is_live) {
    throw std::invalid_argument(
      "An event owner requires a liveness predicate.");
  }
  const auto owner = runtime->next_owner_id;
  runtime->live_owners.emplace(owner, std::move(is_live));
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
  for (auto& [event_name, phases] : runtime->buckets) {
    static_cast<void>(event_name);
    for (auto& [phase_name, bucket] : phases) {
      static_cast<void>(phase_name);
      for (const auto& listener : bucket.listeners) {
        if (listener.owner == owner && listener.connected) {
          UnbindListenerById(state, *runtime, listener.id);
        }
      }
      CompactBucket(bucket);
    }
  }
}

auto AddEventListener(lua_State* state, const std::string_view event_name,
  const int callback_index, const EventListenerOptions& options)
  -> std::optional<std::uint64_t>
{
  const auto runtime = EnsureRuntime(state);
  if (runtime == nullptr
    || !IsEventOwnerLive(state, *runtime, runtime->active_owner)) {
    return std::nullopt;
  }
  const auto listener = EventListener {
    .id = runtime->next_listener_id++,
    .sequence = runtime->next_sequence++,
    .owner = runtime->active_owner,
    .memory_category = runtime->monitor != nullptr
      ? runtime->monitor->CurrentCaller().memory_category
      : std::uint8_t { 0 },
    .priority = options.priority,
    .callback_ref = lua_ref(state, callback_index),
    .once = options.once,
    .connected = true,
  };
  auto& bucket = runtime->buckets[std::string(event_name)][options.phase];
  InsertListenerSorted(bucket.listeners, listener);
  runtime->id_map[listener.id] = ListenerLocation {
    .event_name = std::string(event_name),
    .phase_name = options.phase,
  };
  return listener.id;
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

auto CountEventListeners(lua_State* state, const std::string_view event_name)
  -> std::size_t
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  auto count = std::size_t { 0 };
  const auto phases = runtime->buckets.find(std::string(event_name));
  if (phases != runtime->buckets.end()) {
    for (const auto& [phase, bucket] : phases->second) {
      count += static_cast<std::size_t>(
        std::ranges::count(bucket.listeners, true, &EventListener::connected));
    }
  }
  return count;
}

auto GetEventStats(lua_State* state, const std::string_view event_name)
  -> EventStats
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  const auto found = runtime->stats_by_event.find(std::string(event_name));
  return found == runtime->stats_by_event.end() ? EventStats {} : found->second;
}

auto ListEvents(lua_State* state) -> std::vector<EventOverview>
{
  const auto runtime = EnsureRuntime(state);
  CHECK_NOTNULL_F(runtime);
  auto events = std::vector<EventOverview> {};
  for (const auto& [name, phases] : runtime->buckets) {
    for (const auto& [phase, bucket] : phases) {
      auto event = EventOverview {
        .name = name,
        .phase = phase,
        .listeners = {},
        .stats = GetEventStats(state, name),
      };
      for (const auto& listener : bucket.listeners) {
        if (listener.connected) {
          event.listeners.push_back(listener.owner);
        }
      }
      events.push_back(std::move(event));
    }
  }
  std::ranges::sort(events, {}, [](const EventOverview& event) -> auto {
    return std::tie(event.name, event.phase);
  });
  return events;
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
    .payload_ref = kLuaNoRef,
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
    const int abs_payload_index = lua_absindex(state, payload_index);
    lua_pushvalue(state, abs_payload_index);
    payload_ref = lua_ref(state, -1);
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
  for (auto& event : runtime->queue) {
    auto& destination = event.phase_name == phase_name ? dispatch : retained;
    destination.push_back(std::move(event));
  }
  runtime->queue.swap(retained);

  auto failures = std::vector<EventListenerFailure> {};
  for (const auto& queued : dispatch) {
    auto& stats = runtime->stats_by_event[queued.event_name];

    auto& phase_map = runtime->buckets[queued.event_name];
    auto& bucket = phase_map[std::string(phase_name)];

    std::vector<std::uint64_t> listener_ids;
    listener_ids.reserve(bucket.listeners.size());
    for (const auto& listener : bucket.listeners) {
      listener_ids.push_back(listener.id);
    }
    for (const auto listener_id : listener_ids) {
      const auto found
        = std::ranges::find(bucket.listeners, listener_id, &EventListener::id);
      if (found == bucket.listeners.end() || !found->connected) {
        continue;
      }
      // Registration can reorder/reallocate this bucket inside the callback.
      const auto listener = *found;
      if (!IsEventOwnerLive(state, *runtime, listener.owner)) {
        continue;
      }

      if (auto failure = InvokeListener(state, listener, queued)) {
        ++stats.errors;
        failures.push_back(std::move(*failure));
        if (listener.owner != 0) {
          // Stop this owner's remaining listeners in this batch and later
          // phases.
          RetireEventListenerOwner(state, listener.owner);
        }
      } else {
        ++stats.fired;
      }

      if (listener.once) {
        UnbindListenerById(state, *runtime, listener.id);
      }
    }

    if (IsValidLuaRef(queued.payload_ref)) {
      lua_unref(state, queued.payload_ref);
    }

    CompactBucket(bucket);
  }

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

  for (auto& [event_name_ignored, phase_map] : runtime->buckets) {
    (void)event_name_ignored;
    for (auto& [phase_name_ignored, bucket] : phase_map) {
      (void)phase_name_ignored;
      for (auto& listener : bucket.listeners) {
        if (IsValidLuaRef(listener.callback_ref)) {
          lua_unref(state, listener.callback_ref);
          listener.callback_ref = kLuaNoRef;
        }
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
