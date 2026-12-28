//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Player/PlaySession.h>
#include <Oxygen/Player/Protocol/PlayCommand.h>
#include <Oxygen/Player/Protocol/PlayerProtocol.h>
#include <Oxygen/Player/SceneFailure.h>

namespace oxygen::player {

namespace {

  using commands::CommandResult;
  using commands::ExecutionStatus;

  //! The answer for a session that is decided.
  auto Answer(const PlaySession& session) -> CommandResult
  {
    if (const auto& failure = session.Failure()) {
      auto answer
        = CommandResult::Failure(ExecutionStatus::kError, failure->message);
      answer.data = OutcomeData(session);
      // The error says it already.
      answer.data.erase("message");
      return answer;
    }
    if (session.GetState() != PlaySession::State::kPlaying) {
      return CommandResult::Failure(ExecutionStatus::kCancelled,
        "the session ended before its scene was shown");
    }
    return CommandResult::Success(
      fmt::format("playing {}", session.ScenePath()), OutcomeData(session));
  }

} // namespace

auto RegisterPlayCommand(commands::CommandRegistry& registry,
  std::function<Result<std::shared_ptr<PlaySession>, std::string>(
    const std::string& scene)>
    play) -> void
{
  static_cast<void>(registry.Register(commands::CommandDefinition {
    .name = "ngin.session.begin",
    .label = "Play",
    .help = "Read the launch file again, remount its content and play "
            "its scene, or the scene at the given virtual path",
    .params = {
      commands::CommandParam {
        .name = "scene",
        .type = commands::ParamType::kString,
        .help = "Scene virtual path; the launch file's scene when empty",
        .default_value = commands::ParamValue { std::string {} },
      },
    },
    .async_handler
    = [play = std::move(play)](commands::CommandArgs args,
        commands::CommandContext) -> co::Co<CommandResult> {
      const auto session = play(args.GetString("scene"));
      if (!session) {
        co_return CommandResult::Failure(
          ExecutionStatus::kError, session.error());
      }
      // Whoever has given the session may be gone when it is decided.
      const auto& asked_for = *session;
      co_await asked_for->Decided();
      co_return Answer(*asked_for);
    },
    .result_schema = PlayAnswerSchema(),
  }));
}

} // namespace oxygen::player
