//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Core/Time/SimulationClock.h>
#include <Oxygen/Core/Time/Types.h>

namespace oxygen::engine::test {

//! How many ticks each frame has, over and over again.
using TicksOfFrames = std::span<const std::uint32_t>;

//! Twelve ticks in five frames, as at 25 pictures a second.
inline constexpr auto kTicksAt25 = std::array { 2U, 3U, 2U, 3U, 2U };
inline constexpr auto kTicksAt60 = std::array { 1U };
//! Five ticks in twelve frames, as at 144 pictures a second.
inline constexpr auto kTicksAt144
  = std::array { 0U, 0U, 1U, 0U, 1U, 0U, 0U, 1U, 0U, 1U, 0U, 1U };

//! Gives each frame of an engine the ticks that it shall have, without waiting
//! for the time that they stand for.
/*!
 The time of the game runs a million times faster than that of the machine, so
 whatever a frame takes, the store of the clock is full. Its size says how many
 ticks are due.

 The first frame has no tick, since nobody has set the clock before it.
*/
class TickSchedule {
public:
  explicit TickSchedule(const TicksOfFrames ticks)
    : ticks_(ticks)
  {
  }

  //! The configuration of an engine that runs `tick_count` ticks, or a few
  //! more when its last frame has several.
  [[nodiscard]] auto MakeConfig(const std::uint32_t tick_count) const
    -> EngineConfig
  {
    auto frame_count = 1U;
    for (auto planned = 0U; planned < tick_count; ++frame_count) {
      planned += ticks_[(frame_count - 1U) % ticks_.size()];
    }
    auto config = EngineConfig {};
    config.target_fps = 0U;
    config.frame_count = frame_count;
    config.timing.max_accumulator = time::CanonicalDuration {};
    return config;
  }

  //! Sets how many ticks the next frame has. Call it once in each frame.
  auto PlanNextFrame(time::SimulationClock& clock) -> void
  {
    constexpr auto kFasterThanTheMachine = 1.0e6;
    const auto ticks = ticks_[next_++ % ticks_.size()];
    clock.SetTimeScale(ticks == 0U ? 0.0 : kFasterThanTheMachine);
    clock.SetMaxAccumulator(
      time::CanonicalDuration { clock.GetFixedTimestep().get() * ticks });
  }

private:
  TicksOfFrames ticks_;
  std::size_t next_ { 0U };
};

} // namespace oxygen::engine::test
