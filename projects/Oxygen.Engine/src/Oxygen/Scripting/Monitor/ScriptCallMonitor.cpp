//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <lua.h>
#include <luaconf.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Monitor/ScriptCallMonitor.h>

#ifdef OXYGEN_WINDOWS
#  include <windows.h> // IWYU pragma: keep

#  include <debugapi.h>
#endif

namespace oxygen::scripting {

namespace {

  constexpr auto kSharedCategory = std::numeric_limits<std::uint8_t>::max();
  static_assert(kSharedCategory < LUA_MEMORY_CATEGORIES);

  //! A programmer who looks at a breakpoint is not a script that is stuck.
  auto IsDebugged() -> bool
  {
#ifdef OXYGEN_WINDOWS
    return ::IsDebuggerPresent() != 0;
#else
    return false;
#endif
  }

  //! Fills \p info for the innermost function that is written in Luau.
  auto FindScriptFunction(lua_State* state, const char* what, lua_Debug& info)
    -> bool
  {
    for (int level = 0; lua_getinfo(state, level, what, &info) != 0; ++level) {
      if (info.currentline > 0) {
        return true;
      }
    }
    return false;
  }

  //! Raises the error at the line that runs, so that it says which loop it was.
  [[noreturn]] auto RaiseOverdue(lua_State* state, const std::int64_t limit_ms)
    -> void
  {
    lua_rawcheckstack(state, 2);
    lua_Debug info {};
    if (FindScriptFunction(state, "sl", info)) {
      lua_pushfstring(state, "%s:%d: ", info.short_src, info.currentline);
    } else {
      lua_pushliteral(state, "");
    }
    const auto text = fmt::format("the script did not come back within {} ms "
                                  "(scripting.time_limit_ms)",
      limit_ms);
    lua_pushlstring(state, text.data(), text.size());
    lua_concat(state, 2);
    lua_error(state);
  }

} // namespace

ScriptCallMonitor::~ScriptCallMonitor() { Detach(); }

auto ScriptCallMonitor::Attach(lua_State* state) -> void
{
  Detach();
  state_ = state;
  memory_owners_ = { "(shared)" };
  watcher_ = std::jthread(
    [this](const std::stop_token& stop) -> void { WatchCalls(stop); });
}

auto ScriptCallMonitor::Detach() -> void
{
  if (watcher_.joinable()) {
    watcher_.request_stop();
    watcher_.join();
  }
  if (state_ != nullptr) {
    lua_callbacks(state_)->interrupt = nullptr;
  }
  state_ = nullptr;
  static_cast<void>(StopMeasuring());
  static_cast<void>(StopProfiling());
  memory_owners_.clear();
}

auto ScriptCallMonitor::SetTimeLimit(const std::chrono::milliseconds limit)
  -> void
{
  if (limit_ms_.load(std::memory_order_relaxed) == limit.count()) {
    return;
  }
  {
    const std::scoped_lock lock(mutex_);
    limit_ms_.store(limit.count(), std::memory_order_relaxed);
  }
  changed_.notify_all();
}

//=== The calls ===---------------------------------------------------------//

auto ScriptCallMonitor::Enter(const Caller caller) -> Caller
{
  // A call can be inside of another one: it destroys a node with a script.
  if (depth_++ == 0) {
    running_call_.store(++last_call_, std::memory_order_relaxed);
    if (is_profiling_) {
      last_look_ = Clock::now();
      last_place_.reset();
    }
  }
  if (state_ != nullptr) {
    lua_setmemcat(state_, caller.memory_category);
  }
  return std::exchange(caller_, caller);
}

auto ScriptCallMonitor::Leave(
  const Caller previous, const std::optional<Clock::time_point> start) -> void
{
  if (start && is_measuring_) {
    auto& cost = costs_[caller_.owner];
    cost.time += Clock::now() - *start;
    ++cost.calls;
  }
  caller_ = previous;
  if (state_ != nullptr) {
    lua_setmemcat(state_, previous.memory_category);
  }
  if (--depth_ == 0) {
    running_call_.store(0, std::memory_order_relaxed);
    if (is_profiling_) {
      AddProfiledTime(Clock::now());
    }
  }
}

auto ScriptCallMonitor::StartMeasuring() -> void
{
  costs_.clear();
  is_measuring_ = true;
}

auto ScriptCallMonitor::StopMeasuring() -> Costs
{
  is_measuring_ = false;
  return std::exchange(costs_, {});
}

//=== The memory ===--------------------------------------------------------//

auto ScriptCallMonitor::MemoryCategoryOf(const std::string& script)
  -> std::uint8_t
{
  const auto known = std::ranges::find(memory_owners_, script);
  if (known == memory_owners_.end()) {
    if (memory_owners_.size() >= kSharedCategory) {
      return kSharedCategory;
    }
    memory_owners_.push_back(script);
    return static_cast<std::uint8_t>(memory_owners_.size() - 1);
  }
  return static_cast<std::uint8_t>(known - memory_owners_.begin());
}

auto ScriptCallMonitor::MemoryUse() const
  -> std::vector<std::pair<std::string, std::size_t>>
{
  auto use = std::vector<std::pair<std::string, std::size_t>> {};
  if (state_ == nullptr) {
    return use;
  }
  for (auto category = std::size_t { 0 }; category < memory_owners_.size();
    ++category) {
    use.emplace_back(memory_owners_.at(category),
      lua_totalbytes(state_, static_cast<int>(category)));
  }
  if (const auto rest = lua_totalbytes(state_, kSharedCategory); rest > 0) {
    use.emplace_back("(all other scripts)", rest);
  }
  return use;
}

//=== What Luau asks ===----------------------------------------------------//

auto ScriptCallMonitor::OnInterrupt(lua_State* state, const int gc) -> void
{
  // Luau also asks when it collects garbage, and then nothing may be raised.
  if (gc >= 0) {
    return;
  }
  if (const auto monitor = bindings::GetCallMonitor(state)) {
    monitor->Look(state);
  }
}

auto ScriptCallMonitor::Look(lua_State* state) -> void
{
  // The limit stays passed until the call returns, so a script that catches the
  // error does not go on.
  if (depth_ > 0
    && overdue_call_.load(std::memory_order_relaxed) == last_call_) {
    RaiseOverdue(state, limit_ms_.load(std::memory_order_relaxed));
  }
  if (is_profiling_) {
    Profile(state);
    return;
  }
  // The call that was meant has returned. The thread asks again if it has to.
  lua_callbacks(state)->interrupt = nullptr;
}

auto ScriptCallMonitor::Profile(lua_State* state) -> void
{
  // The time until now was spent after the last place, not in this one.
  AddProfiledTime(Clock::now());
  lua_Debug info {};
  if (FindScriptFunction(state, "pl", info)) {
    if (!functions_.contains(info.protoid)) {
      lua_Debug names {};
      if (FindScriptFunction(state, "sln", names)) {
        functions_.emplace(info.protoid,
          FunctionName {
            .source = names.short_src,
            .name = names.name != nullptr ? names.name : "",
          });
      }
    }
    last_place_ = Place { .function = info.protoid, .line = info.currentline };
  }
  last_look_ = Clock::now();
}

auto ScriptCallMonitor::AddProfiledTime(const Clock::time_point now) -> void
{
  // Before the first place of a call there is nothing to tell.
  if (last_place_) {
    times_[*last_place_] += now - last_look_;
  }
}

auto ScriptCallMonitor::StartProfiling() -> void
{
  if (state_ == nullptr) {
    return;
  }
  times_.clear();
  functions_.clear();
  is_profiling_ = true;
  RequestInterrupt();
}

auto ScriptCallMonitor::StopProfiling() -> std::vector<LineTime>
{
  // Luau asks once more, and then no longer.
  is_profiling_ = false;
  auto lines = std::vector<LineTime> {};
  lines.reserve(times_.size());
  for (const auto& [place, time] : times_) {
    const auto& function = functions_[place.function];
    lines.push_back({
      .source = function.source,
      .function = function.name,
      .line = place.line,
      .time = time,
    });
  }
  times_.clear();
  functions_.clear();
  last_place_.reset();
  std::ranges::sort(lines, std::ranges::greater {}, &LineTime::time);
  return lines;
}

//=== The thread ===--------------------------------------------------------//

auto ScriptCallMonitor::RequestInterrupt() const -> void
{
  // Luau allows this one, and no other callback, from every thread.
  std::atomic_ref(lua_callbacks(state_)->interrupt)
    .store(OnInterrupt, std::memory_order_release);
}

auto ScriptCallMonitor::WatchCalls(const std::stop_token& stop) -> void
{
  using std::chrono::milliseconds;
  constexpr auto kOften = milliseconds { 5 };
  constexpr auto kSeldom = milliseconds { 1000 };

  loguru::set_thread_name("script-watch");
  auto lock = std::unique_lock(mutex_);
  while (!stop.stop_requested()) {
    const auto limit = limit_ms_.load(std::memory_order_relaxed);
    const auto has_changed = [this, limit] -> bool {
      return limit_ms_.load(std::memory_order_relaxed) != limit;
    };
    if (limit <= 0) {
      changed_.wait(lock, stop, has_changed);
      continue;
    }
    const auto pause = std::clamp(milliseconds { limit } / 4, kOften, kSeldom);
    changed_.wait_for(lock, stop, pause, has_changed);
    FindOverdueCall(Clock::now());
  }
}

auto ScriptCallMonitor::FindOverdueCall(const Clock::time_point now) -> void
{
  const auto call = running_call_.load(std::memory_order_relaxed);
  if (call == 0 || call != seen_call_ || IsDebugged()) {
    seen_call_ = call;
    seen_since_ = now;
    return;
  }
  const auto limit
    = std::chrono::milliseconds { limit_ms_.load(std::memory_order_relaxed) };
  if (limit.count() > 0 && now - seen_since_ >= limit) {
    overdue_call_.store(call, std::memory_order_relaxed);
    RequestInterrupt();
  }
}

} // namespace oxygen::scripting
