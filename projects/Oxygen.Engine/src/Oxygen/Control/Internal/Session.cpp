//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Control/Internal/Connection.h>
#include <Oxygen/Control/Internal/JsonRpc.h>
#include <Oxygen/Control/Internal/ParamsReader.h>
#include <Oxygen/Control/Internal/Session.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>

namespace oxygen::control::internal {

using nlohmann::json;

namespace {

  //! What a client gets that names no limit: it may have to read it all.
  constexpr std::size_t kUsualEventsPerRequest = 100U;
  constexpr std::size_t kMaxEventsPerRequest = 1000U;

  auto EventJson(const ControlEvent& event) -> json
  {
    return {
      { "seq", event.seq.get() },
      { "frame", event.frame.get() },
      { "topic", event.topic },
      { "data", event.data },
    };
  }

} // namespace

Session::Session(const Services& services,
  std::shared_ptr<Connection> connection, std::string client,
  const rpc::AnswerFormat format)
  : services_(services)
  , connection_(std::move(connection))
  , client_(std::move(client))
  , format_(format)
{
}

auto Session::FindOwnMethod(const std::string_view name) -> OwnMethod
{
  constexpr auto kMethods = std::array {
    std::pair { std::string_view { "rpc.subscribe" }, &Session::Subscribe },
    std::pair { std::string_view { "rpc.unsubscribe" }, &Session::Unsubscribe },
    std::pair { std::string_view { "rpc.events" }, &Session::ReadEvents },
    std::pair { std::string_view { "rpc.cancel" }, &Session::CancelRequest },
  };
  const auto it = std::ranges::find(kMethods, name,
    [](const auto& entry) -> std::string_view { return entry.first; });
  return it == kMethods.end() ? nullptr : it->second;
}

auto Session::SendAnswer(const rpc::Request& request, const json& answer)
  -> void
{
  if (!rpc::IsNotification(request)) {
    connection_->Send(answer);
  }
}

auto Session::Answer(const std::string line) -> co::Co<>
{
  const auto request = rpc::Parse(line);
  if (!request) {
    const auto& [id, error, reason] = request.error();
    connection_->Send(rpc::Fail(id, error, reason));
    co_return;
  }

  if (const auto own = FindOwnMethod(request->method); own != nullptr) {
    auto params = ParamsReader(request->params);
    auto answer = rpc::Reply(request->id, (this->*own)(params));
    if (!params.Errors().empty()) {
      answer = rpc::FailParams(*request, params.Errors());
    }
    SendAnswer(*request, answer);
    co_return;
  }

  // Everything else is a command.
  auto invocation = services_.engine->GetCommands().BindJson(
    request->method, request->params);
  if (!invocation) {
    SendAnswer(
      *request, rpc::ReplyResult(*request, invocation.error(), format_));
    co_return;
  }
  auto run = services_.dispatcher->Run(std::move(invocation).value(),
    commands::CommandContext {
      .source = commands::CommandSource::kRemote,
      .client = client_,
    });
  if (rpc::IsNotification(*request)) {
    // The command runs, but nobody can cancel it.
    static_cast<void>(co_await std::move(run));
    co_return;
  }
  const auto key = request->id.dump();
  const auto cancel = std::make_shared<co::Event>();
  if (!in_flight_.emplace(key, cancel).second) {
    SendAnswer(*request,
      rpc::Fail(request->id, rpc::Error::kInvalidRequest,
        "a request with this id is still in flight on this connection"));
    co_return;
  }
  const auto forget
    = ScopeGuard([this, key] noexcept -> void { in_flight_.erase(key); });
  // Abandoning the dispatcher's awaiter cancels the job.
  const auto outcome = co_await co::AnyOf(std::move(run), *cancel);
  const auto& result = std::get<0>(outcome);
  SendAnswer(*request,
    rpc::ReplyResult(*request,
      result
        ? *result
        : commands::CommandResult::Failure(
            commands::ExecutionStatus::kCancelled, "cancelled by rpc.cancel"),
      format_));
}

auto Session::Subscribe(ParamsReader& params) -> json
{
  for (auto& topic : params.Topics()) {
    if (std::ranges::contains(topics_, topic)) {
      continue;
    }
    if (topics_.empty()) {
      cursor_ = services_.events->LatestSeq();
    }
    services_.events->AddInterest(topic);
    topics_.push_back(std::move(topic));
  }
  return { { "topics", topics_ } };
}

auto Session::Unsubscribe(ParamsReader& params) -> json
{
  for (const auto& topic : params.Topics()) {
    if (std::erase(topics_, topic) != 0U) {
      services_.events->RemoveInterest(topic);
    }
  }
  return { { "topics", topics_ } };
}

// NOLINTNEXTLINE(readability-make-member-function-const) - as the others
auto Session::ReadEvents(ParamsReader& params) -> json
{
  const auto since = EventNumber { params.Count("since", 0U) };
  const auto limit = std::clamp<uint64_t>(
    params.Count("limit", kUsualEventsPerRequest), 1U, kMaxEventsPerRequest);
  const auto batch = services_.events->Since(since, params.Topics(), limit);
  auto events = json::array();
  for (const auto& event : batch.events) {
    events.push_back(EventJson(event));
  }
  return {
    { "events", std::move(events) },
    { "next_seq", batch.next_seq.get() },
    { "dropped", batch.dropped },
  };
}

auto Session::CancelRequest(ParamsReader& params) -> json
{
  const auto it = in_flight_.find(params.RequestId());
  if (it == in_flight_.end()) {
    return { { "cancelled", false } };
  }
  it->second->Trigger();
  return { { "cancelled", true } };
}

auto Session::PushEvents() -> void
{
  if (topics_.empty()) {
    return;
  }
  const auto batch = services_.events->Since(cursor_, topics_);
  cursor_ = batch.next_seq;
  for (const auto& event : batch.events) {
    connection_->Send(rpc::Notify("rpc.event", EventJson(event)));
  }
}

auto Session::End() -> void
{
  for (const auto& topic : topics_) {
    services_.events->RemoveInterest(topic);
  }
  topics_.clear();
}

} // namespace oxygen::control::internal
