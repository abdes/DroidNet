//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Control/Internal/JsonRpc.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>

namespace oxygen {
class IAsyncEngine;
} // namespace oxygen

namespace oxygen::control {
class CommandDispatcher;
} // namespace oxygen::control

namespace oxygen::control::internal {

class Connection;
class ParamsReader;

//! One client that has said hello: answers its requests, and sends it the
//! events of the topics it has subscribed to.
class Session final {
public:
  //! The parts of the program that a client reaches.
  struct Services {
    observer_ptr<IAsyncEngine> engine;
    observer_ptr<CommandDispatcher> dispatcher;
    observer_ptr<EventLog> events;
  };

  Session(const Services& services, std::shared_ptr<Connection> connection,
    std::string client, rpc::AnswerFormat format);
  ~Session() = default;

  OXYGEN_MAKE_NON_COPYABLE(Session)
  OXYGEN_MAKE_NON_MOVABLE(Session)

  [[nodiscard]] auto Client() const noexcept -> const std::string&
  {
    return client_;
  }
  [[nodiscard]] auto GetConnection() const noexcept -> Connection&
  {
    return *connection_;
  }

  //! Handles the request on a line, and answers when it is done.
  /*!
   A command goes on when the client leaves meanwhile, so the session must
   outlive this task, and not only the connection.
  */
  [[nodiscard]] auto Answer(std::string line) -> co::Co<>;

  //! Sends the events published since the last call.
  auto PushEvents() -> void;

  //! Ends the subscriptions, when the client has left.
  auto End() -> void;

private:
  //! Sends an answer, unless the request is a notification.
  auto SendAnswer(const rpc::Request& request, const nlohmann::json& answer)
    -> void;

  //! A method of the connection itself: its result, as the parameters ask for.
  using OwnMethod = auto (Session::*)(ParamsReader& params) -> nlohmann::json;

  //! The method for a name; null for a command.
  [[nodiscard]] static auto FindOwnMethod(std::string_view name) -> OwnMethod;
  [[nodiscard]] auto Subscribe(ParamsReader& params) -> nlohmann::json;
  [[nodiscard]] auto Unsubscribe(ParamsReader& params) -> nlohmann::json;
  // NOLINTNEXTLINE(readability-make-member-function-const) - as the others
  [[nodiscard]] auto ReadEvents(ParamsReader& params) -> nlohmann::json;
  [[nodiscard]] auto CancelRequest(ParamsReader& params) -> nlohmann::json;

  Services services_;
  std::shared_ptr<Connection> connection_;
  std::string client_;
  rpc::AnswerFormat format_;
  std::vector<std::string> topics_;
  //! The last event that was sent, or that came before the first topic.
  EventNumber cursor_;
  //! Commands in flight, by request id, for `rpc.cancel`.
  std::unordered_map<std::string, std::shared_ptr<co::Event>> in_flight_;
};

} // namespace oxygen::control::internal
