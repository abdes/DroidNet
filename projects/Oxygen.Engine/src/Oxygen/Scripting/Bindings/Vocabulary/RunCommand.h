//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Commands/Command.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api {

//! Runs a command for a script. Nothing when the program has none of this name,
//! because what a program offers is its own business.
auto RunCommand(const EngineAccess& now, std::string_view command,
  const nlohmann::json& args) -> std::optional<commands::CommandResult>;

} // namespace oxygen::scripting::api
