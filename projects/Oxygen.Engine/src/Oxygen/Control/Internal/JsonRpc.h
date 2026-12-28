//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>

//! The messages of JSON-RPC 2.0, as the control server reads and writes them.
namespace oxygen::control::internal::rpc {

//! The numbers of errors: those of JSON-RPC 2.0, and the server's own for the
//! outcomes of commands.
enum class Error : int32_t { // NOLINT(performance-enum-size) - it is sent
  kParse = -32700,
  kInvalidRequest = -32600,
  kMethodNotFound = -32601,
  kInvalidParams = -32602,
  kCommandFailed = -32000,
  kCommandDisabled = -32001,
  kCommandDenied = -32002,
  kCommandCancelled = -32003,
};

struct Request {
  //! A string or a number; null for a notification, which gets no answer.
  nlohmann::json id;
  std::string method;
  nlohmann::json params;
};

//! What is wrong with a line that is no request.
struct BadRequest {
  //! The id it would have had, or null.
  nlohmann::json id;
  Error error { Error::kInvalidRequest };
  std::string reason;
};

[[nodiscard]] auto Parse(std::string_view line) -> Result<Request, BadRequest>;

[[nodiscard]] auto IsNotification(const Request& request) -> bool;

//! Whether a value can be the id of a request.
[[nodiscard]] auto IsId(const nlohmann::json& value) -> bool;

//! The answer when it went well.
[[nodiscard]] auto Reply(const nlohmann::json& id, nlohmann::json result)
  -> nlohmann::json;

//! The answer when it did not.
[[nodiscard]] auto Fail(const nlohmann::json& id, Error error,
  std::string message, nlohmann::json data = nullptr) -> nlohmann::json;

//! The answer to wrong parameters, with all that is wrong.
[[nodiscard]] auto FailParams(const Request& request,
  const std::vector<std::string>& errors) -> nlohmann::json;

//! In which form a client gets what a command has to tell.
enum class AnswerFormat : std::uint8_t {
  kText,
  kJson,
};

//! The answer to a command that has ended, well or not: `output` with its text,
//! or `data` with its values. A command that has nothing to tell has neither.
[[nodiscard]] auto ReplyResult(const Request& request,
  const commands::CommandResult& result, AnswerFormat format) -> nlohmann::json;

//! The message that tells a client of something it has not asked for.
[[nodiscard]] auto Notify(std::string_view method, nlohmann::json params)
  -> nlohmann::json;

} // namespace oxygen::control::internal::rpc
