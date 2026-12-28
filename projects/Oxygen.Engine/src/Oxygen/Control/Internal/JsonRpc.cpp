//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Control/Internal/JsonRpc.h>

namespace oxygen::control::internal::rpc {

using nlohmann::json;

namespace {

  //! How deep a message may nest. JSON values are copied, written and destroyed
  //! recursively, so an endless nesting would exhaust the stack.
  constexpr std::size_t kMaxNesting = 64U;

  //! Whether no array or object in `text` lies deeper than `kMaxNesting`.
  auto IsNestingAllowed(const std::string_view text) -> bool
  {
    auto depth = std::size_t { 0U };
    bool in_string = false;
    bool escaped = false;
    for (const char c : text) {
      if (in_string) {
        if (escaped) {
          escaped = false;
        } else if (c == '\\') {
          escaped = true;
        } else if (c == '"') {
          in_string = false;
        }
      } else if (c == '"') {
        in_string = true;
      } else if (c == '[' || c == '{') {
        if (++depth > kMaxNesting) {
          return false;
        }
      } else if ((c == ']' || c == '}') && depth > 0U) {
        --depth;
      }
    }
    return true;
  }

  auto ErrorCodeFor(const commands::ExecutionStatus status) -> Error
  {
    switch (status) {
    case commands::ExecutionStatus::kNotFound:
      return Error::kMethodNotFound;
    case commands::ExecutionStatus::kInvalidArguments:
      return Error::kInvalidParams;
    case commands::ExecutionStatus::kDisabled:
      return Error::kCommandDisabled;
    case commands::ExecutionStatus::kDenied:
      return Error::kCommandDenied;
    case commands::ExecutionStatus::kCancelled:
      return Error::kCommandCancelled;
    case commands::ExecutionStatus::kOk:
    case commands::ExecutionStatus::kError:
    case commands::ExecutionStatus::kPending:
      break;
    }
    return Error::kCommandFailed;
  }

} // namespace

auto Parse(const std::string_view line) -> Result<Request, BadRequest>
{
  const auto unreadable = [] -> BadRequest {
    return {
      .id = nullptr,
      .error = Error::kParse,
      .reason = fmt::format(
        "not valid JSON, or nested deeper than {} levels", kMaxNesting),
    };
  };
  if (!IsNestingAllowed(line)) {
    return Err(unreadable());
  }
  const auto message = json::parse(line, nullptr, false);
  if (message.is_discarded()) {
    return Err(unreadable());
  }
  const auto member = [&message](const char* const name) -> json {
    return message.is_object() ? message.value(name, json {}) : json {};
  };
  auto id = member("id");
  const auto method = member("method");
  if (member("jsonrpc") != "2.0" || !method.is_string() || !IsId(id)) {
    return Err(BadRequest {
      .id = IsId(id) ? std::move(id) : json {},
      .error = Error::kInvalidRequest,
      .reason = "not a JSON-RPC 2.0 request",
    });
  }
  return Ok(Request {
    .id = std::move(id),
    .method = method.get<std::string>(),
    .params = member("params"),
  });
}

auto IsNotification(const Request& request) -> bool
{
  return request.id.is_null();
}

auto IsId(const json& value) -> bool
{
  return value.is_string() || value.is_number() || value.is_null();
}

auto Reply(const json& id, json result) -> json
{
  return {
    { "jsonrpc", "2.0" },
    { "id", id },
    { "result", std::move(result) },
  };
}

auto Fail(const json& id, const Error error, std::string message, json data)
  -> json
{
  auto described = json {
    { "code", std::to_underlying(error) },
    { "message", std::move(message) },
  };
  if (!data.is_null()) {
    described["data"] = std::move(data);
  }
  return {
    { "jsonrpc", "2.0" },
    { "id", id },
    { "error", std::move(described) },
  };
}

auto FailParams(const Request& request, const std::vector<std::string>& errors)
  -> json
{
  return Fail(request.id, Error::kInvalidParams,
    fmt::format("{}: {}", request.method, fmt::join(errors, "; ")));
}

auto ReplyResult(const Request& request, const commands::CommandResult& result,
  const AnswerFormat format) -> json
{
  const auto wants_json = format == AnswerFormat::kJson;
  if (result.status == commands::ExecutionStatus::kOk) {
    auto told = json::object();
    if (wants_json && !result.data.is_null()) {
      told["data"] = result.data;
    } else if (!wants_json && !result.output.empty()) {
      told["output"] = result.output;
    }
    return Reply(request.id, std::move(told));
  }
  auto told = json::object();
  if (wants_json && result.data.is_object()) {
    told = result.data;
  } else if (wants_json && !result.data.is_null()) {
    told["details"] = result.data;
  } else if (!wants_json && !result.output.empty()) {
    told["output"] = result.output;
  }
  told["status"] = commands::to_string(result.status);
  return Fail(
    request.id, ErrorCodeFor(result.status), result.error, std::move(told));
}

auto Notify(const std::string_view method, json params) -> json
{
  return {
    { "jsonrpc", "2.0" },
    { "method", method },
    { "params", std::move(params) },
  };
}

} // namespace oxygen::control::internal::rpc
