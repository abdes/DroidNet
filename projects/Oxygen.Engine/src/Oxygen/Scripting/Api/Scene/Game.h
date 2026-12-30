//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api {

//! What a script has as `oxygen.game`: the game that is played, over all of its
//! levels.
class Game {
public:
  auto operator==(const Game&) const -> bool = default;
};

//! The game that is played, over all of its levels.
inline constexpr Game kGame {};

//! The level is won. The player says so, and goes on to the next one. What is
//! in `values`, such as the gold that is left, is there as `brought`: numbers,
//! texts, vectors, and true or false. It is `false` in a program without
//! levels, and then nothing happens.
auto Won(const Ruling& now, const Game& self,
  const std::optional<scene::GivenParams>& values) -> Result<bool, Mistake>;

//! What the level before has given to this one. It is empty in the first one.
auto GetBrought(const Asking& now, const Game& self) -> scene::GivenParams;

} // namespace oxygen::scripting::api
