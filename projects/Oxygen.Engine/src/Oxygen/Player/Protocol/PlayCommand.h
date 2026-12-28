//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <functional>
#include <memory>
#include <string>

#include <Oxygen/Base/Result.h>

namespace oxygen::commands {
class CommandRegistry;
} // namespace oxygen::commands

namespace oxygen::player {

class PlaySession;

//! Registers `ngin.session.begin`.
/*!
 The command calls `play` with the virtual path of a scene, which is empty for
 the scene of the launch file. It is answered when the session that `play` gives
 is decided, or at once with the reason why there is none.
*/
auto RegisterPlayCommand(commands::CommandRegistry& registry,
  std::function<Result<std::shared_ptr<PlaySession>, std::string>(
    const std::string& scene)>
    play) -> void;

} // namespace oxygen::player
