//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/OxCo/Co.h>

namespace oxygen {
class IAsyncEngine;
namespace commands {
  class CommandRegistry;
} // namespace commands
} // namespace oxygen

namespace oxygen::control::internal {

class FrameClock;

//! The commands that change the run state of the engine: `ngin.pause`,
//! `ngin.resume`, `ngin.step`, `ngin.session.end` and `ngin.quit`.
class RunStateCommands final {
public:
  RunStateCommands(
    observer_ptr<IAsyncEngine> engine, observer_ptr<FrameClock> clock);
  ~RunStateCommands() = default;

  OXYGEN_MAKE_NON_COPYABLE(RunStateCommands)
  OXYGEN_MAKE_NON_MOVABLE(RunStateCommands)

  auto Register(commands::CommandRegistry& registry) -> void;

  //! Counts the frame when it is a step. Call it before the clock advances.
  auto CountFrame(bool simulating) -> void;

private:
  auto Step(int64_t frames) -> co::Co<commands::CommandResult>;
  auto EndSession() -> co::Co<commands::CommandResult>;

  observer_ptr<IAsyncEngine> engine_;
  observer_ptr<FrameClock> clock_;
  //! Frames simulated while paused.
  frame::Count stepped_frames_;
};

} // namespace oxygen::control::internal
