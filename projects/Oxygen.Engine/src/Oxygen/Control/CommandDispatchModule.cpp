//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <exception>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Control/CommandDispatchModule.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Core/FrameContext.h>

namespace oxygen::control {

CommandDispatchModule::CommandDispatchModule(
  const observer_ptr<CommandDispatcher> dispatcher)
  : dispatcher_(dispatcher)
{
  CHECK_NOTNULL_F(dispatcher_);
}

auto CommandDispatchModule::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> registry) noexcept -> void
{
  try {
    dispatcher_->RegisterCommands(*registry);
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "{}: command registration failed: {}", GetName(), ex.what());
  }
}

auto CommandDispatchModule::OnFrameStart(
  const observer_ptr<engine::FrameContext> context) -> void
{
  dispatcher_->OnFrameStart(context->GetFrameSequenceNumber(),
    !context->GetModuleTimingData().is_paused);
}

} // namespace oxygen::control
