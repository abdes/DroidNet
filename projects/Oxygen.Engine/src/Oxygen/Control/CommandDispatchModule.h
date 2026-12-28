//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Control/api_export.h>
#include <Oxygen/Core/EngineModule.h>

namespace oxygen::control {

class CommandDispatcher;

//! Engine module that ticks a `CommandDispatcher` and registers its commands.
class CommandDispatchModule final : public engine::EngineModule {
  OXYGEN_TYPED(CommandDispatchModule)
public:
  OXGN_CTRL_API explicit CommandDispatchModule(
    observer_ptr<CommandDispatcher> dispatcher);
  ~CommandDispatchModule() override = default;

  OXYGEN_MAKE_NON_COPYABLE(CommandDispatchModule)
  OXYGEN_MAKE_NON_MOVABLE(CommandDispatchModule)

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "CommandDispatchModule";
  }
  [[nodiscard]] auto GetPriority() const noexcept
    -> engine::ModulePriority override
  {
    return engine::kModulePriorityHighest;
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> engine::ModulePhaseMask override
  {
    return engine::MakeModuleMask<core::PhaseId::kFrameStart>();
  }

  OXGN_CTRL_API auto RegisterCommands(
    observer_ptr<commands::CommandRegistry> registry) noexcept -> void override;
  OXGN_CTRL_API auto OnFrameStart(observer_ptr<engine::FrameContext> context)
    -> void override;

private:
  observer_ptr<CommandDispatcher> dispatcher_;
};

} // namespace oxygen::control
