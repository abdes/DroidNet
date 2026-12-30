//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Replay/api_export.h>

namespace oxygen::input {
class InputSnapshot;
} // namespace oxygen::input

namespace oxygen::replay {

//! A scene, and what it has when it begins.
struct SceneStart {
  //! Its virtual path.
  std::string path;
  //! What the scene before has given to it, such as the gold that is left. Only
  //! the host reads it.
  std::string given;
};

//! One scene of a session, from its first tick to its last.
struct RecordedScene {
  //! That of its dice.
  std::uint64_t seed { 0U };
  //! With this and its dice, the scene can begin without those before it.
  SceneStart start;
  //! How many ticks the session had before it.
  std::size_t begin { 0U };
};

//! All that makes a session come out the same when it is played again.
/*!
 What follows from it is not kept: where things were, or what somebody has seen.
 The game works that out once more.
*/
struct Recording {
  std::chrono::nanoseconds tick_length { 0 };
  //! All scenes that were played, in their order. A game goes from one to the
  //! next between two ticks.
  std::vector<RecordedScene> scenes;
  //! The actions that the rules of the game have looked at. All others, such as
  //! to look around, change nothing in it.
  std::vector<data::AssetKey> actions_of_rules;
  //! What each tick got from the players, from the first one on. While nobody
  //! does anything, many ticks share one snapshot.
  std::vector<std::shared_ptr<const input::InputSnapshot>> ticks;
};

//! Something that a player has done.
struct RecordedAction {
  //! The tick of the session that saw it begin; the first is 1.
  std::uint64_t tick { 0U };
  std::string name;
};

//! All that the players have done in the game, in its order. What is held for a
//! while is told once, when it begins.
/*!
 It has the actions of the rules only, because to look around is not to play. It
 leaves out what is moved and not pressed, such as a stick: there would be no
 end of it. When the rules are not known, as those that C++ code has, it has all
 that is pressed.
*/
OXGN_RPLY_NDAPI auto ListActions(const Recording& recording)
  -> std::vector<RecordedAction>;

} // namespace oxygen::replay
