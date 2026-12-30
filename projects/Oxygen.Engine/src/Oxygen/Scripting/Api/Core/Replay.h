//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>

namespace oxygen::scripting::api {

//! What a script has as `oxygen.replay`. A game that wants it has each of its
//! sessions recorded, and here it can be watched again.
class Replay {
public:
  auto operator==(const Replay&) const -> bool = default;
};

//! Plays the game again, for the player to watch.
inline constexpr Replay kReplay {};

//! Plays the scene anew with the recorded game. The rules get what the player
//! did then. All else gets what the player does now, so they can turn the
//! camera. After the end of the recording, the game goes on.
auto Watch(const Showing& now, const Replay& self) -> Result<void, Refusal>;

//! Ends the replay at this moment, and the player goes on from here.
auto TakeOver(const Showing& now, const Replay& self) -> Result<void, Refusal>;

//! Whether the player watches a recorded game. The rules cannot ask: they have
//! to do the same as the first time.
auto GetIsWatching(const Showing& now, const Replay& self) -> bool;

} // namespace oxygen::scripting::api
