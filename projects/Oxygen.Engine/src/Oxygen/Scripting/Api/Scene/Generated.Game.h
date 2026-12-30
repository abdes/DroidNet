//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Game.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Game.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kOxygenGame
  = ConstantNames<&oxygen::scripting::api::kGame> {
      .name = "game",
      .comment = "The game that is played, over all of its levels.",
    };

inline constexpr auto kGameWon
  = FunctionNames<For<const oxygen::scripting::api::Game &>(&oxygen::scripting::api::Won)> {
      .name = "won",
      .full_name = "Game:won",
      .parameters = { "self", "values" },
      .comment = "The level is won. The player says so, and goes on to the next one. What is in `values`, such as the gold that is left, is there as `brought`: numbers, texts, vectors, and true or false. It is `false` in a program without levels, and then nothing happens.",
    };

inline constexpr auto kGameGetBrought
  = FunctionNames<For<const oxygen::scripting::api::Game &>(&oxygen::scripting::api::GetBrought)> {
      .name = "brought",
      .full_name = "Game.brought",
      .parameters = { "self" },
      .comment = "What the level before has given to this one. It is empty in the first one.",
    };

//! What `Game.h` declares.
struct SceneGame {
  static constexpr const char* kPath = "";
  static constexpr auto kMembers = std::tuple {
    Constant<kOxygenGame> {},
    Function<kGameWon> {},
    Property<kGameGetBrought> {},
  };
};

} // namespace oxygen::scripting::api
