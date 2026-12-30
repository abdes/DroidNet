//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <Oxygen/Core/Time/SimulationClock.h>
#include <Oxygen/Core/Time/Types.h>

namespace oxygen::time {

SimulationClock::SimulationClock(CanonicalDuration fixed_timestep) noexcept
  : fixed_timestep_(fixed_timestep)
{
}

auto SimulationClock::Now() const noexcept -> SimulationTime
{
  return current_time_;
}

auto SimulationClock::DeltaTime() const noexcept -> CanonicalDuration
{
  return last_delta_;
}

auto SimulationClock::SetPaused(bool paused) noexcept -> void
{
  is_paused_ = paused;
}

auto SimulationClock::IsPaused() const noexcept -> bool { return is_paused_; }

auto SimulationClock::SetTimeScale(double scale) noexcept -> void
{
  if (scale < 0.0) {
    return; // ignore invalid
  }
  time_scale_ = scale;
}

auto SimulationClock::GetTimeScale() const noexcept -> double
{
  return time_scale_;
}

auto SimulationClock::GetFixedTimestep() const noexcept -> CanonicalDuration
{
  return fixed_timestep_;
}

auto SimulationClock::GetMaxAccumulator() const noexcept -> CanonicalDuration
{
  return max_accumulator_;
}

auto SimulationClock::SetMaxAccumulator(
  CanonicalDuration max_accumulator) noexcept -> void
{
  max_accumulator_ = max_accumulator;
  // Apply immediately if already exceeding
  if (accumulated_time_.get() > max_accumulator_.get()) {
    accumulated_time_ = max_accumulator_;
  }
}

auto SimulationClock::Advance(CanonicalDuration physical_elapsed) noexcept
  -> void
{
  if (is_paused_) {
    last_delta_ = CanonicalDuration {};
    return;
  }

  // scale the incoming physical elapsed time (work with underlying ns)
  const auto physical_ns = physical_elapsed.get();
  const auto scaled_count = static_cast<int64_t>(
    std::llround(static_cast<double>(physical_ns.count()) * time_scale_));
  // What does not fit in the accumulator is lost, for the steps and for the
  // delta alike: otherwise the two would drift apart for ever.
  const auto before = accumulated_time_.get();
  const auto after = (std::min)(max_accumulator_.get(),
    before + CanonicalDuration::UnderlyingType(scaled_count));
  accumulated_time_ = CanonicalDuration { after };
  last_delta_ = CanonicalDuration { after - before };
}

auto SimulationClock::StepFixed() noexcept -> void
{
  accumulated_time_ = fixed_timestep_;
  last_delta_ = fixed_timestep_;
  step_pending_ = true;
}

auto SimulationClock::Reset() noexcept -> void
{
  current_time_ = SimulationTime {};
  accumulated_time_ = CanonicalDuration {};
  last_delta_ = CanonicalDuration {};
  is_paused_ = false;
  step_pending_ = false;
}

auto SimulationClock::ExecuteFixedSteps(uint32_t max_steps) noexcept
  -> FixedStepResult
{
  FixedStepResult result;
  if (step_pending_) {
    step_pending_ = false;
    max_steps = (std::min)(max_steps, 1U);
  } else if (is_paused_) {
    // What moves stands still in a pause, and does not jump back.
    result.interpolation_alpha = PartOfNextStep();
    result.remaining_time = accumulated_time_;
    return result;
  }

  uint32_t steps = 0U;
  while (
    steps < max_steps && accumulated_time_.get() >= fixed_timestep_.get()) {
    // advance simulation time by fixed_timestep using strong types
    auto cur_tp = current_time_.get();
    cur_tp += fixed_timestep_.get();
    current_time_ = SimulationTime { cur_tp };

    accumulated_time_ -= CanonicalDuration { fixed_timestep_.get() };
    ++steps;
  }

  result.steps_executed = steps;
  result.interpolation_alpha = PartOfNextStep();
  result.remaining_time = accumulated_time_;
  return result;
}

auto SimulationClock::PartOfNextStep() const noexcept -> double
{
  const auto step = fixed_timestep_.get().count();
  if (step <= 0) {
    return 0.0;
  }
  return std::clamp(static_cast<double>(accumulated_time_.get().count())
      / static_cast<double>(step),
    0.0, 1.0);
}

} // namespace oxygen::time
