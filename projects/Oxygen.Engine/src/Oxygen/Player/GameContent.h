//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>
#include <vector>

#include <Oxygen/Content/ContentMounts.h>

namespace oxygen::player {

//! A level, and what is shown while it is loaded.
struct Level {
  //! Virtual path of its scene.
  std::string scene;
  //! That of a small scene; empty when it has none.
  std::string loading_screen;

  auto operator==(const Level&) const -> bool = default;
};

//! What a game is made of: the content to mount, and the scene to play.
struct GameContent {
  //! Cooked roots and pak files to mount, in order; a later one overrides an
  //! earlier one.
  std::vector<content::ContentMount> mounts;
  //! Virtual path of the scene to load, such as `/Game/Scenes/Harbour.oscene`.
  std::string scene;
  //! The levels that follow it, in their order.
  std::vector<Level> next_levels;
};

} // namespace oxygen::player
