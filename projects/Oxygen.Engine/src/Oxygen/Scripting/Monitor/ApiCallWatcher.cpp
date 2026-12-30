//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scripting/Bindings/Bridge/CallObserver.h>
#include <Oxygen/Scripting/Monitor/ApiCallWatcher.h>
#include <Oxygen/Scripting/Monitor/ValueText.h>

namespace oxygen::scripting {

namespace {

  using bindings::bridge::CallForm;

  //! A place that calls in a loop shows how, and leaves room for the others.
  constexpr auto kLinesOfOnePlace = std::uint64_t { 3 };

  //! Luau calls `__newindex` with the handle, the name and the value.
  constexpr int kAssigned = 3;

  auto CallText(lua_State* state, const std::string_view name,
    const CallForm form) -> std::string
  {
    if (form == CallForm::kRead) {
      return std::string(name);
    }
    if (form == CallForm::kAssignment) {
      return fmt::format(
        "{} = {}", name, ValueText(state, kAssigned, ValueDetail::kPlain));
    }
    // The name of a method already says what it is called on.
    const auto first = name.contains(':') ? 2 : 1;
    auto arguments = std::string {};
    for (int index = first; index <= lua_gettop(state); ++index) {
      arguments += arguments.empty() ? "" : ", ";
      arguments += ValueText(state, index, ValueDetail::kPlain);
    }
    return fmt::format("{}({})", name, arguments);
  }

} // namespace

ApiCallWatcher::~ApiCallWatcher()
{
  if (is_counting_ || trace_) {
    SetCurrent(nullptr);
  }
}

auto ApiCallWatcher::Update() -> void
{
  const bool is_needed = is_counting_ || trace_.has_value();
  SetCurrent(is_needed ? observer_ptr<CallObserver> { this } : nullptr);
}

auto ApiCallWatcher::StartCounting() -> void
{
  counts_.clear();
  is_counting_ = true;
  Update();
}

auto ApiCallWatcher::StopCounting() -> Counts
{
  is_counting_ = false;
  Update();
  auto counts = Counts {};
  counts.reserve(counts_.size());
  for (const auto& [name, count] : counts_) {
    counts.emplace_back(name(), count);
  }
  counts_.clear();
  std::ranges::sort(
    counts, std::ranges::greater {}, &Counts::value_type::second);
  return counts;
}

auto ApiCallWatcher::StartTrace(TraceOptions options) -> void
{
  StopTrace();
  const auto end = Clock::now() + options.duration;
  trace_ = Trace {
    .options = std::move(options),
    .end = end,
    .lines = 0,
    .matches = {},
    .calls = {},
  };
  Update();
}

auto ApiCallWatcher::StopTrace() -> void
{
  if (!trace_) {
    return;
  }
  LOG_F(INFO, "[trace] ended. {}",
    trace_->calls.empty() ? "No call matched." : "All calls until then:");
  // Ordered by how often, and never more lines than the trace may have.
  auto places = std::vector<std::pair<std::uint64_t, const Place*>> {};
  for (const auto& [place, count] : trace_->calls) {
    places.emplace_back(count, &place);
  }
  std::ranges::stable_sort(places, std::ranges::greater {},
    &std::pair<std::uint64_t, const Place*>::first);
  places.resize(std::min(places.size(), trace_->options.max_lines));
  for (const auto& [count, place] : places) {
    LOG_F(INFO, "[trace] {:>8} x {} at {}:{}", count, place->function,
      place->source, place->line);
  }
  trace_.reset();
  Update();
}

auto ApiCallWatcher::EndTraceWhenDue() -> void
{
  if (trace_
    && (trace_->lines >= trace_->options.max_lines
      || Clock::now() >= trace_->end)) {
    StopTrace();
  }
}

auto ApiCallWatcher::OnCall(
  lua_State* state, const NameOf name, const CallForm form) -> void
{
  if (is_counting_) {
    ++counts_[name];
  }
  // With all of its lines, a trace only waits for the end of the frame.
  if (trace_ && trace_->lines < trace_->options.max_lines) {
    TraceCall(*trace_, state, name, form);
  }
}

auto ApiCallWatcher::TraceCall(Trace& trace, lua_State* state,
  const NameOf name, const CallForm form) -> void
{
  const auto [match, is_new] = trace.matches.try_emplace(name, false);
  if (is_new) {
    match->second = InSmallLetters(name()).contains(trace.options.pattern);
  }
  if (!match->second) {
    return;
  }
  // Level 0 is the function itself, and level 1 the script that calls it.
  lua_Debug info {};
  static_cast<void>(lua_getinfo(state, 1, "sl", &info));
  auto place = Place {
    .function = name(),
    .source = info.short_src != nullptr ? info.short_src : "",
    .line = info.currentline,
  };
  const auto entry = trace.calls.try_emplace(std::move(place), 0).first;
  if (++entry->second <= kLinesOfOnePlace) {
    ++trace.lines;
    LOG_F(INFO, "[trace] {} at {}:{}",
      CallText(state, entry->first.function, form), entry->first.source,
      entry->first.line);
  }
}

} // namespace oxygen::scripting
