//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Replay.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Replay.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kOxygenReplay
  = ConstantNames<&oxygen::scripting::api::kReplay> {
      .name = "replay",
      .comment = "Plays the game again, for the player to watch.",
    };

inline constexpr auto kReplayWatch
  = FunctionNames<For<const oxygen::scripting::api::Replay &>(&oxygen::scripting::api::Watch)> {
      .name = "watch",
      .full_name = "Replay:watch",
      .parameters = { "self" },
      .comment = "Plays the scene anew with the recorded game. The rules get what the player did then. All else gets what the player does now, so they can turn the camera. After the end of the recording, the game goes on.",
    };

inline constexpr auto kReplayTakeOver
  = FunctionNames<For<const oxygen::scripting::api::Replay &>(&oxygen::scripting::api::TakeOver)> {
      .name = "take_over",
      .full_name = "Replay:take_over",
      .parameters = { "self" },
      .comment = "Ends the replay at this moment, and the player goes on from here.",
    };

inline constexpr auto kReplayGetIsWatching
  = FunctionNames<For<const oxygen::scripting::api::Replay &>(&oxygen::scripting::api::GetIsWatching)> {
      .name = "is_watching",
      .full_name = "Replay.is_watching",
      .parameters = { "self" },
      .comment = "Whether the player watches a recorded game. The rules cannot ask: they have to do the same as the first time.",
    };

//! What `Replay.h` declares.
struct CoreReplay {
  static constexpr const char* kPath = "";
  static constexpr auto kMembers = std::tuple {
    Constant<kOxygenReplay> {},
    Function<kReplayWatch> {},
    Function<kReplayTakeOver> {},
    Property<kReplayGetIsWatching> {},
  };
};

} // namespace oxygen::scripting::api
