//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <chrono>
#include <compare>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>

struct lua_State;

namespace oxygen::scripting {

//! Watches the calls that the engine makes into scripts.
/*!
 It stops a script that does not come back, knows how much memory each script
 has, and measures time when somebody asks.

 While nobody measures, a call costs a few stores, and reads no clock. A thread
 looks from time to time whether the same call still runs. Only when one runs
 too long does it make Luau ask, at the next loop or call of the script.

 Everything but that thread belongs to the thread that runs the scripts.
*/
class ScriptCallMonitor final {
public:
  using Duration = std::chrono::nanoseconds;

  //! For whom a script is called.
  struct Caller {
    //! The event owner of the instance, or zero.
    std::uint64_t owner { 0 };
    //! From `MemoryCategoryOf`.
    std::uint8_t memory_category { 0 };
  };

  struct Cost {
    Duration time { 0 };
    std::uint64_t calls { 0 };
  };
  //! What the instances cost, by their event owner.
  using Costs = std::unordered_map<std::uint64_t, Cost>;

  struct LineTime {
    std::string source;
    std::string function;
    int line { 0 };
    Duration time { 0 };
  };

  //! Around each call into a script. Without a monitor it does nothing.
  class Call final {
  public:
    Call(const observer_ptr<ScriptCallMonitor> monitor, const Caller caller)
      : monitor_(monitor)
    {
      if (monitor_ != nullptr) {
        previous_ = monitor_->Enter(caller);
        if (monitor_->is_measuring_) {
          start_ = Clock::now();
        }
      }
    }
    ~Call()
    {
      if (monitor_ != nullptr) {
        monitor_->Leave(previous_, start_);
      }
    }

    OXYGEN_MAKE_NON_COPYABLE(Call)
    OXYGEN_MAKE_NON_MOVABLE(Call)

  private:
    observer_ptr<ScriptCallMonitor> monitor_;
    Caller previous_;
    std::optional<std::chrono::steady_clock::time_point> start_;
  };

  ScriptCallMonitor() = default;
  ~ScriptCallMonitor();

  OXYGEN_MAKE_NON_COPYABLE(ScriptCallMonitor)
  OXYGEN_MAKE_NON_MOVABLE(ScriptCallMonitor)

  //! Begins to watch the scripts of a Luau machine.
  auto Attach(lua_State* state) -> void;
  //! Has to come before the machine is closed.
  auto Detach() -> void;

  //! How long one call into a script may take. Zero is without a limit.
  auto SetTimeLimit(std::chrono::milliseconds limit) -> void;

  [[nodiscard]] auto CurrentCaller() const -> Caller { return caller_; }

  //! Where Luau counts the memory of a script. There are 254 for scripts;
  //! those that come later share one.
  auto MemoryCategoryOf(const std::string& script) -> std::uint8_t;
  //! The bytes of each script, and first those of nobody in particular.
  [[nodiscard]] auto MemoryUse() const
    -> std::vector<std::pair<std::string, std::size_t>>;

  auto StartMeasuring() -> void;
  auto StopMeasuring() -> Costs;

  //! Finds out in which lines scripts spend their time. They run slower
  //! meanwhile; what that costs is not in the result.
  auto StartProfiling() -> void;
  auto StopProfiling() -> std::vector<LineTime>;

private:
  using Clock = std::chrono::steady_clock;

  //! A line of a function, as Luau numbers them.
  struct Place {
    int function { 0 };
    int line { 0 };

    [[nodiscard]] auto operator<=>(const Place&) const = default;
  };

  struct FunctionName {
    std::string source;
    std::string name;
  };

  auto Enter(Caller caller) -> Caller;
  auto Leave(Caller previous, std::optional<Clock::time_point> start) -> void;

  //! Luau calls it between two steps of a script.
  static auto OnInterrupt(lua_State* state, int gc) -> void;
  auto Look(lua_State* state) -> void;
  auto Profile(lua_State* state) -> void;
  auto AddProfiledTime(Clock::time_point now) -> void;

  auto WatchCalls(const std::stop_token& stop) -> void;
  auto FindOverdueCall(Clock::time_point now) -> void;
  auto RequestInterrupt() const -> void;

  lua_State* state_ { nullptr };
  Caller caller_;
  int depth_ { 0 };
  std::uint64_t last_call_ { 0 };

  bool is_measuring_ { false };
  Costs costs_;

  bool is_profiling_ { false };
  Clock::time_point last_look_;
  std::optional<Place> last_place_;
  std::map<Place, Duration> times_;
  std::unordered_map<int, FunctionName> functions_;

  std::vector<std::string> memory_owners_;

  // What the thread shares with the scripts. A call is a number, and zero is
  // none.
  std::atomic<std::uint64_t> running_call_ { 0 };
  std::atomic<std::uint64_t> overdue_call_ { 0 };
  std::atomic<std::int64_t> limit_ms_ { 5000 };

  std::mutex mutex_;
  std::condition_variable_any changed_;
  std::uint64_t seen_call_ { 0 };
  Clock::time_point seen_since_;
  std::jthread watcher_;
};

} // namespace oxygen::scripting
