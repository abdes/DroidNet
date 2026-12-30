//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Core/api_export.h>

namespace oxygen::time {

//! Fixed timestep simulation clock for consistent gameplay and physics.
/*!
 Provides accumulator-driven fixed-step advancement with an explicit separation
 between physical elapsed time (input) and simulation time (output). The clock
 scales incoming physical time (timescale , pause) and accumulates it to
 execute zero or more fixed simulation steps per frame.

 ### Design Rationale

 - Deterministic fixed-step updates, resilient to frame rate variation.
 - Explicit input via Advance(physical_elapsed); no hidden global clock.
 - Minimal surface: fixed timestep, pause/scale, and a single execution API
   returning steps + interpolation alpha for presentation.

 ### Usage Recipes

 1) Per-frame update loop

 ```cpp
 // Measure physical/frame elapsed (from PhysicalClock or platform timer)
 const auto phys_dt = physical_clock.DeltaSinceLastFrame();

 // Feed elapsed into the simulation clock (applies pause/scale)
 sim_clock.Advance(phys_dt);

 // Execute as many fixed steps as allowed and get interpolation alpha
 auto step = sim_clock.ExecuteFixedSteps( 8); // max 8 steps/frame

 for (uint32_t i = 0; i < step.steps_executed; ++i) {
   // Run your fixed simulation update using sim_clock.GetFixedTimestep()
   FixedUpdate();
 }

 // Presentation: pass alpha to PresentationClock for interpolation
 pres_clock.SetInterpolationAlpha(step.interpolation_alpha);
 ```

 2) Time scaling and pause

 ```cpp
 sim_clock.SetTimeScale(0.5); // slow motion
 sim_clock.SetPaused(true);   // pause (no accumulation, zero delta)
 ```

 ### Semantics

 - Now(): current simulation time (steady, domain-typed).
 - DeltaTime(): last physical delta passed to Advance(), scaled, less what did
   not fit in the accumulator (not fixed).
 - ExecuteFixedSteps(): consumes the accumulator in fixed-size quanta, advances
   Now() by GetFixedTimestep() per step, and returns remaining fraction as
   interpolation_alpha ∈ [0, 1].

 ### Performance Characteristics

 - O(steps) per call to ExecuteFixedSteps(), O(1) for others; no allocations.
 - Strong types compile to raw chrono operations, zero overhead.

 @see PresentationClock, oxygen::time::presentation::Interpolate
*/
class SimulationClock {
public:
  static constexpr uint64_t kDefaultFixedTimestepUs = 16667;
  inline static const CanonicalDuration kMinDeltaTime {
    std::chrono::microseconds(kDefaultFixedTimestepUs)
  };
  static constexpr float kMinDeltaTimeSeconds
    = static_cast<float>(kDefaultFixedTimestepUs) / 1'000'000.0F;
  static constexpr uint64_t kDefaultMaxAccumulatorNs = 50'000'000;

  OXGN_CORE_API explicit SimulationClock(
    CanonicalDuration fixed_timestep = kMinDeltaTime) noexcept;

  OXYGEN_MAKE_NON_COPYABLE(SimulationClock)
  OXYGEN_MAKE_NON_MOVABLE(SimulationClock)

  ~SimulationClock() noexcept = default;

  //! Current simulation time (monotonic, domain-typed).
  OXGN_CORE_NDAPI auto Now() const noexcept -> SimulationTime;
  //! Last scaled physical delta passed to Advance(), less what exceeded the
  //! maximum accumulator (not fixed).
  OXGN_CORE_NDAPI auto DeltaTime() const noexcept -> CanonicalDuration;

  //! Pause/unpause accumulation of physical time.
  OXGN_CORE_API auto SetPaused(bool paused) noexcept -> void;
  OXGN_CORE_NDAPI auto IsPaused() const noexcept -> bool;
  //! Scale incoming physical elapsed time (clamped by caller; negative
  //! ignored).
  OXGN_CORE_API auto SetTimeScale(double scale) noexcept -> void;
  OXGN_CORE_NDAPI auto GetTimeScale() const noexcept -> double;

  OXGN_CORE_NDAPI auto GetFixedTimestep() const noexcept -> CanonicalDuration;
  OXGN_CORE_NDAPI auto GetMaxAccumulator() const noexcept -> CanonicalDuration;

  //! Set the maximum accumulated time, to prevent a spiral of death. What
  //! exceeds it is lost to the steps and to `DeltaTime()`.
  OXGN_CORE_API auto SetMaxAccumulator(
    CanonicalDuration max_accumulator) noexcept -> void;

  //! Feed physical elapsed time into the accumulator (applies pause/scale).
  OXGN_CORE_API auto Advance(CanonicalDuration physical_elapsed) noexcept
    -> void;

  //! Prepare exactly one fixed step, even while paused.
  /*!
   Replaces `Advance()` on a frame-step frame: the accumulator becomes one
   fixed timestep (discarding any remainder), `DeltaTime()` reports that
   timestep, and the next `ExecuteFixedSteps()` runs one step with a zero
   interpolation alpha. Time scale does not apply, so a step is independent
   of wall time and frame rate.
  */
  OXGN_CORE_API auto StepFixed() noexcept -> void;

  //! Return to simulation time zero, unpaused, with an empty accumulator.
  //! The fixed timestep, time scale and accumulator cap are kept.
  OXGN_CORE_API auto Reset() noexcept -> void;

  struct FixedStepResult {
    //! Number of fixed steps executed this frame.
    uint32_t steps_executed { 0 };
    //! Interpolation alpha ∈ [0, 1] (remaining/ fixed) for presentation.
    double interpolation_alpha { 0.0 };
    //! Remaining accumulated time after consuming fixed steps.
    CanonicalDuration remaining_time;
  };

  static constexpr uint32_t kDefaultMaxStepsPerFrame = 10;

  //! Consume accumulator in fixed quanta up to max_steps; return step info.
  OXGN_CORE_NDAPI auto ExecuteFixedSteps(
    uint32_t max_steps = kDefaultMaxStepsPerFrame) noexcept -> FixedStepResult;

private:
  //! How much of the next step the time that is left makes, from 0 to 1.
  [[nodiscard]] auto PartOfNextStep() const noexcept -> double;

  SimulationTime current_time_;
  CanonicalDuration accumulated_time_;
  CanonicalDuration max_accumulator_ { CanonicalDuration::UnderlyingType(
    kDefaultMaxAccumulatorNs) }; // Default to 50ms
  const CanonicalDuration fixed_timestep_;
  bool is_paused_ { false };
  bool step_pending_ { false };
  double time_scale_ { 1.0 };
  CanonicalDuration last_delta_;
};

} // namespace oxygen::time
