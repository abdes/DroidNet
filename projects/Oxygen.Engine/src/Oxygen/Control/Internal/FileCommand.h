//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/ObserverPtr.h>

namespace oxygen {
class IAsyncEngine;
namespace commands {
  class CommandRegistry;
} // namespace commands
} // namespace oxygen

namespace oxygen::control::internal {

class JobRunner;

//! Registers `exec`, which runs a file of console lines.
/*!
 Each line is a job of its own. The next one waits for it, and the first that
 fails ends the file. Files can run files, up to a depth. `engine` and `jobs`
 must outlive the command.
*/
auto RegisterFileCommand(commands::CommandRegistry& registry,
  observer_ptr<IAsyncEngine> engine, observer_ptr<JobRunner> jobs) -> void;

} // namespace oxygen::control::internal
