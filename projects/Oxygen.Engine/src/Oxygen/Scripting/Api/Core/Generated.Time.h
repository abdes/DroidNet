//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Time.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Time.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kOxygenTime
  = ConstantNames<&oxygen::scripting::api::kTime> {
      .name = "time",
      .comment = "The time of the present frame. While a script is loaded there is no frame, and to ask is a mistake.",
    };

inline constexpr auto kTimeGetDeltaSeconds
  = FunctionNames<For<const oxygen::scripting::api::Time &>(&oxygen::scripting::api::GetDeltaSeconds)> {
      .name = "delta_seconds",
      .full_name = "Time.delta_seconds",
      .parameters = { "self" },
      .comment = "How long the last frame took in the time of the game, in seconds. The rules cannot ask: a tick is always equally long.",
    };

inline constexpr auto kTimeGetFixedDeltaSeconds
  = FunctionNames<For<const oxygen::scripting::api::Time &>(&oxygen::scripting::api::GetFixedDeltaSeconds)> {
      .name = "fixed_delta_seconds",
      .full_name = "Time.fixed_delta_seconds",
      .parameters = { "self" },
      .comment = "How long each step of the fixed simulation takes, in seconds.",
    };

inline constexpr auto kTimeGetFrameSequenceNumber
  = FunctionNames<For<const oxygen::scripting::api::Time &>(&oxygen::scripting::api::GetFrameSequenceNumber)> {
      .name = "frame_sequence_number",
      .full_name = "Time.frame_sequence_number",
      .parameters = { "self" },
      .comment = "The number of the frame. Each has a larger one than the frame before. The rules cannot ask: the same tick is in another frame each time it runs.",
    };

inline constexpr auto kTimeGetTimeScale
  = FunctionNames<For<const oxygen::scripting::api::Time &>(&oxygen::scripting::api::GetTimeScale)> {
      .name = "time_scale",
      .full_name = "Time.time_scale",
      .parameters = { "self" },
      .comment = "How fast the time of the game goes. 1 is as fast as that of the player.",
    };

inline constexpr auto kTimeGetIsPaused
  = FunctionNames<For<const oxygen::scripting::api::Time &>(&oxygen::scripting::api::GetIsPaused)> {
      .name = "is_paused",
      .full_name = "Time.is_paused",
      .parameters = { "self" },
      .comment = "Whether the time of the game stands still.",
    };

inline constexpr auto kTimeGetInterpolationAlpha
  = FunctionNames<For<const oxygen::scripting::api::Time &>(&oxygen::scripting::api::GetInterpolationAlpha)> {
      .name = "interpolation_alpha",
      .full_name = "Time.interpolation_alpha",
      .parameters = { "self" },
      .comment = "How far the frame is between two steps of the fixed simulation, from 0 to 1. The rules cannot ask.",
    };

inline constexpr auto kTimeGetCurrentFps
  = FunctionNames<For<const oxygen::scripting::api::Time &>(&oxygen::scripting::api::GetCurrentFps)> {
      .name = "current_fps",
      .full_name = "Time.current_fps",
      .parameters = { "self" },
      .comment = "How many frames the engine makes in a second at present. The rules cannot ask.",
    };

//! What `Time.h` declares.
struct CoreTime {
  static constexpr const char* kPath = "";
  static constexpr auto kMembers = std::tuple {
    Constant<kOxygenTime> {},
    Property<kTimeGetDeltaSeconds> {},
    Property<kTimeGetFixedDeltaSeconds> {},
    Property<kTimeGetFrameSequenceNumber> {},
    Property<kTimeGetTimeScale> {},
    Property<kTimeGetIsPaused> {},
    Property<kTimeGetInterpolationAlpha> {},
    Property<kTimeGetCurrentFps> {},
  };
};

} // namespace oxygen::scripting::api
