//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

namespace oxygen::data {

//! The longest duration a cooked input trigger holds, in seconds (about 126
//! years).
/*!
 The runtime turns a trigger's duration (a hold, a pulse interval, a tap, a
 combo step, an action chain's delay) into `int64_t` nanoseconds through a
 `float`. That conversion overflows past 9.2e9 seconds, so a cooked duration
 stays well below it, float rounding included.
*/
inline constexpr float kMaxInputTriggerDurationSeconds = 4.0e9F;

//! `kMaxInputTriggerDurationSeconds` in nanoseconds, as a combo step stores
//! its time to complete.
inline constexpr uint64_t kMaxInputTriggerDurationNs
  = 4'000'000'000'000'000'000ULL;

//! Whether `seconds` is a duration a cooked input trigger holds: not negative,
//! not NaN and at most `kMaxInputTriggerDurationSeconds`.
[[nodiscard]] constexpr auto IsInputTriggerDuration(
  const float seconds) noexcept -> bool
{
  return seconds >= 0.0F && seconds <= kMaxInputTriggerDurationSeconds;
}

} // namespace oxygen::data
