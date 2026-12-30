//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string_view>

#include <nlohmann/json.hpp>

#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/RunCommand.h>

namespace oxygen::scripting::api {

auto RunCommand(const EngineAccess& now, const std::string_view command,
  const nlohmann::json& args) -> std::optional<commands::CommandResult>
{
  auto& registry = now.Engine().GetCommands();
  const auto invocation = registry.BindJson(command, args);
  if (!invocation) {
    return std::nullopt;
  }
  return registry.Execute(
    *invocation, { .source = commands::CommandSource::kAutomation });
}

} // namespace oxygen::scripting::api
