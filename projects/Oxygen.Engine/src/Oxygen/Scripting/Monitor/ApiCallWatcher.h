//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Scripting/Bindings/Bridge/CallObserver.h>

namespace oxygen::scripting {

//! Counts the calls to the script API, and writes them to the log.
/*!
 A trace cannot flood the log or go on for ever. It ends after some lines or
 some time, whichever is first, and a place that calls again and again gets only
 a few of the lines. To write a value, it calls nothing that a script or the
 script API has: the call would be traced as well.
*/
class ApiCallWatcher final : public bindings::bridge::CallObserver {
public:
  using Clock = std::chrono::steady_clock;

  struct TraceOptions {
    //! A part of the name, in small letters. An empty one is in all names.
    std::string pattern;
    std::size_t max_lines { 0 };
    std::chrono::seconds duration { 0 };
  };

  using Counts = std::vector<std::pair<std::string, std::uint64_t>>;

  ApiCallWatcher() = default;
  ~ApiCallWatcher() override;

  OXYGEN_MAKE_NON_COPYABLE(ApiCallWatcher)
  OXYGEN_MAKE_NON_MOVABLE(ApiCallWatcher)

  auto StartCounting() -> void;
  //! How often each function was called, the most frequent first.
  auto StopCounting() -> Counts;

  auto StartTrace(TraceOptions options) -> void;
  [[nodiscard]] auto IsTracing() const -> bool { return trace_.has_value(); }
  //! Writes how often each place called, and ends the trace.
  auto StopTrace() -> void;
  //! Ends a trace whose time is over, or that has all of its lines.
  auto EndTraceWhenDue() -> void;

protected:
  auto OnCall(lua_State* state, NameOf name, bindings::bridge::CallForm form)
    -> void override;

private:
  struct Place {
    std::string function;
    std::string source;
    int line { 0 };

    [[nodiscard]] auto operator<=>(const Place&) const = default;
  };

  struct Trace {
    TraceOptions options;
    Clock::time_point end;
    std::size_t lines { 0 };
    //! Whether the name of a function has the pattern.
    std::unordered_map<NameOf, bool> matches;
    std::map<Place, std::uint64_t> calls;
  };

  auto Update() -> void;
  static auto TraceCall(Trace& trace, lua_State* state, NameOf name,
    bindings::bridge::CallForm form) -> void;

  bool is_counting_ { false };
  std::unordered_map<NameOf, std::uint64_t> counts_;
  std::optional<Trace> trace_;
};

} // namespace oxygen::scripting
