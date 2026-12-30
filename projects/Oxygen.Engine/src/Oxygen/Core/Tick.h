//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

namespace oxygen::engine {

//! Which tick of the game it is.
/*!
 The ticks are counted anew for each scene that is played. The same tick of the
 same game has the same number and the same seed on every machine, and however
 many pictures there are.
*/
struct Tick {
  //! The first one is 1; 0 is before it.
  std::uint64_t number { 0U };
  //! Who throws dice that decide the game begins with this in each tick.
  std::uint64_t random_seed { 0U };
  //! That of the whole game. With it and the same input, it is the same game
  //! again.
  std::uint64_t game_seed { 0U };

  auto operator==(const Tick&) const -> bool = default;
};

} // namespace oxygen::engine
