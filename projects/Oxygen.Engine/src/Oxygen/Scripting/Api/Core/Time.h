//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api {

//! What a script has as `oxygen.time`: the time of the present frame. While a
//! script is loaded there is no frame, and to ask is a mistake.
class Time {
public:
  auto operator==(const Time&) const -> bool = default;
};

//! The time of the present frame. While a script is loaded there is no frame,
//! and to ask is a mistake.
inline constexpr Time kTime {};

//! How long the last frame took in the time of the game, in seconds.
auto GetDeltaSeconds(const Asking& now, const Time& self)
  -> Result<float, Mistake>;

//! How long each step of the fixed simulation takes, in seconds.
auto GetFixedDeltaSeconds(const Asking& now, const Time& self)
  -> Result<float, Mistake>;

//! The number of the frame. Each has a larger one than the frame before.
auto GetFrameSequenceNumber(const Asking& now, const Time& self)
  -> Result<double, Mistake>;

//! How fast the time of the game goes. 1 is as fast as that of the player.
auto GetTimeScale(const Asking& now, const Time& self)
  -> Result<float, Mistake>;

//! Whether the time of the game stands still.
auto GetIsPaused(const Asking& now, const Time& self) -> Result<bool, Mistake>;

//! How far the frame is between two steps of the fixed simulation, from 0 to 1.
auto GetInterpolationAlpha(const Asking& now, const Time& self)
  -> Result<float, Mistake>;

//! How many frames the engine makes in a second at present.
auto GetCurrentFps(const Asking& now, const Time& self)
  -> Result<float, Mistake>;

} // namespace oxygen::scripting::api
