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

//! What a game is made of: the content to mount, and the scene to play.
struct GameContent {
  //! Cooked roots and pak files to mount, in order; a later one overrides an
  //! earlier one.
  std::vector<content::ContentMount> mounts;
  //! Virtual path of the scene to load, such as `/Game/Scenes/Harbour.oscene`.
  std::string scene;
};

} // namespace oxygen::player
