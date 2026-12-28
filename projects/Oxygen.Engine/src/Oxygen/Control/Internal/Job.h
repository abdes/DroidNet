//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/OxCo/Event.h>

namespace oxygen::control::internal {

//! What somebody wants to have run: one command, or all of a console line.
struct JobOrder {
  std::vector<commands::CommandInvocation> invocations;
  commands::CommandContext context;
  //! The console line the commands come from; empty for others.
  std::string line {}; // NOLINT(*-member-init)
  //! How many files the commands are in, each run by a line of the one before.
  uint32_t file_depth { 0U };
};

//! An order from when it is given until it has ended. The `JobRunner` changes
//! it; for all others it is read-only.
struct Job {
  commands::JobId id;
  JobOrder order;
  frame::SequenceNumber start_frame;
  bool is_reported_slow { false };
  co::Event cancel;
  co::Event done;
  //! Set when the job has ended, before `done`.
  std::optional<commands::CommandResult> result;
};

} // namespace oxygen::control::internal
