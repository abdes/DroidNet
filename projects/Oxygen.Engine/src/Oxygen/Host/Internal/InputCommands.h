//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <functional>
#include <memory>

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
namespace platform {
  class Window;
} // namespace platform
} // namespace oxygen

namespace oxygen::host {

//! Registers `input.key`, `input.mouse.position`, `input.mouse.move_to`,
//! `input.mouse.move_by`, `input.mouse.button`, `input.mouse.wheel` and
//! `input.event`.
/*!
 `input.event` puts any one event into the queue of the input system, as it is.
 The others put theirs into the input of the platform. A move moves the mouse of
 the machine, and the position is the one that the mouse has.

 `window` gives the window that the events are for, or null when there is none;
 it must stay callable as long as the commands are registered. The dispatcher
 must outlive the registrations and every running command.
*/
OXGN_HOST_API auto RegisterInputCommands(commands::CommandRegistry& registry,
  std::shared_ptr<Platform> platform,
  std::function<observer_ptr<platform::Window>()> window,
  observer_ptr<control::CommandDispatcher> dispatcher) -> void;

} // namespace oxygen::host
