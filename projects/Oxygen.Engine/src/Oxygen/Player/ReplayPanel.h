//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <vector>

#include <Oxygen/Replay/Recording.h>

namespace oxygen::replay {
class ReplayModule;
} // namespace oxygen::replay

namespace oxygen::player {

//! Shows somebody who watches a game what is played: how far it is, and what
//! the player does and did. A click on the line of time goes there. After a
//! long game, the line is wide around the present, and squeezed at both ends.
//! While the game runs up to that moment, it says so.
/*!
 It lies at the bottom of the window. The time and the ticks are those of the
 game that is watched, and not of the program, whose frames go on by themselves.
*/
class ReplayPanel {
public:
  //! Draws it while a replay runs, and nothing otherwise. Call it inside an
  //! ImGui frame.
  auto Draw(replay::ReplayModule& replay, float seconds_of_tick) -> void;

private:
  //! Says for a few seconds what the replay has to tell.
  auto DrawNews(replay::ReplayModule& replay) -> void;
  auto DrawHead(replay::ReplayModule& replay, float seconds_of_tick) -> void;
  //! The line of time, with its marks and flags, and what a click on it does.
  auto DrawLine(replay::ReplayModule& replay, float seconds_of_tick) -> void;

  std::string news_;
  double news_until_ { 0.0 };
  //! What the replay has to show; empty while nobody watches.
  std::vector<replay::RecordedAction> actions_;
  std::size_t ticks_ { 0U };
  //! The tick around which the line is wide. It is the present one, but stays
  //! while the mouse is over the line, so nothing runs away from it.
  std::size_t wide_around_ { 0U };
  bool is_pointed_at_ { false };
};

} // namespace oxygen::player
