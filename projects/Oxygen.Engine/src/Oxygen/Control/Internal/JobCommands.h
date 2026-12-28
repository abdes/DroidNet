//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/ObserverPtr.h>

namespace oxygen::commands {
class CommandRegistry;
} // namespace oxygen::commands

namespace oxygen::control::internal {

class JobRunner;

//! Registers the commands about other commands: `cmd.jobs` lists those that
//! run, and `cmd.cancel` calls one off. `jobs` must outlive them.
auto RegisterJobCommands(
  commands::CommandRegistry& registry, observer_ptr<JobRunner> jobs) -> void;

} // namespace oxygen::control::internal
