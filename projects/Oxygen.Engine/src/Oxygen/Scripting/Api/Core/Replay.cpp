//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <string_view>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Scripting/Api/Core/Replay.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/RunCommand.h>

namespace oxygen::scripting::api {

namespace {

  using Answer = Result<void, Refusal>;

  //! `why` is what the command says when it refuses.
  auto Ask(const EngineAccess& now, const std::string_view command,
    const std::string_view why) -> Answer
  {
    const auto result = RunCommand(now, command, nlohmann::json::object());
    if (!result) {
      return Err(Refusal { .why = "this program has no replay" });
    }
    if (result->status != commands::ExecutionStatus::kOk) {
      return Err(Refusal { .why = why });
    }
    return Answer::Ok();
  }

  auto IsInMode(const EngineAccess& now, const std::string_view mode) -> bool
  {
    const auto state
      = RunCommand(now, "replay.state", nlohmann::json::object());
    return state && state->data.value("mode", "") == mode;
  }

} // namespace

auto Watch(const Showing& now, const Replay& /*self*/) -> Result<void, Refusal>
{
  return Ask(now, "replay.watch",
    "there is nothing to watch, or a replay is being prepared");
}

auto TakeOver(const Showing& now, const Replay& /*self*/)
  -> Result<void, Refusal>
{
  return Ask(now, "replay.take_over", "nobody watches a replay");
}

auto GetIsWatching(const Showing& now, const Replay& /*self*/) -> bool
{
  return IsInMode(now, "watching");
}

} // namespace oxygen::scripting::api
