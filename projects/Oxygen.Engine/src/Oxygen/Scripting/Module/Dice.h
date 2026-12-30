//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

struct lua_State;

namespace oxygen::scripting {

//! The dice that scripts throw with `math.random`.
/*!
 There are two sets. What the rules of a game throw must be the same wherever
 the tick runs, so theirs begin anew in each tick, with its seed. What the show
 throws, such as sparks, is different with each number of pictures, and must
 never change what the rules throw next. So it has dice of its own, which go on
 from frame to frame.

 `math.randomseed` counts for the set that is in use where it is called.

 It takes the place of the two functions of the standard library, which have
 only one set. They take and give the same.
*/
class Dice {
public:
  Dice();

  //! Gives a state its dice. It has its standard library, and is not closed to
  //! changes yet. These dice must outlive it.
  auto Attach(lua_State* state) -> void;

  auto BeginTick(std::uint64_t seed) -> void;
  auto EndTick() -> void;

  //! A number with 32 bits, all of them equally likely.
  auto Throw() -> std::uint32_t;
  auto Seed(std::uint64_t seed) -> void;

private:
  std::uint64_t rules_ { 0U };
  std::uint64_t show_ { 0U };
  bool is_in_tick_ { false };
};

} // namespace oxygen::scripting
