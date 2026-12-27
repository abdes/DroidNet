//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <string_view>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Host/api_export.h>

namespace oxygen {
class Platform;
namespace commands {
  class CommandRegistry;
} // namespace commands
namespace control {
  class CommandDispatcher;
} // namespace control
} // namespace oxygen

namespace oxygen::host {

//! Presses, holds or releases a key of the game.
inline constexpr std::string_view kInputKeyCommand = "input.key";
//! The same for a mouse button.
inline constexpr std::string_view kInputMouseButtonCommand
  = "input.mouse.button";
//! Moves the mouse, by a distance.
inline constexpr std::string_view kInputMouseMoveCommand = "input.mouse.move";
//! Turns the mouse wheel.
inline constexpr std::string_view kInputMouseWheelCommand = "input.mouse.wheel";

//! Registers the commands that play the game's keys and mouse.
/*!
 They write to the platform's input events, as the window does, so the input
 system sees no difference. They pass by the debug UI: the game gets the key
 even while the console has the focus.

 The dispatcher must outlive the registrations and every running command.
*/
OXGN_HOST_API auto RegisterInputCommands(commands::CommandRegistry& registry,
  std::shared_ptr<Platform> platform,
  observer_ptr<control::CommandDispatcher> dispatcher) -> void;

} // namespace oxygen::host
