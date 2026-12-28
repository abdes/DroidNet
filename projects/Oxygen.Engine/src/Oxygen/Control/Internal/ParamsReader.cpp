//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Control/Internal/JsonRpc.h>
#include <Oxygen/Control/Internal/ParamsReader.h>

namespace oxygen::control::internal {

using nlohmann::json;

ParamsReader::ParamsReader(const json& params)
  : params_(params.is_object() ? params : json::object())
{
  if (!params.is_object() && !params.is_null()) {
    errors_.emplace_back("the parameters must be an object");
  }
}

auto ParamsReader::Text(const std::string_view name, std::string fallback)
  -> std::string
{
  const auto it = params_.find(name);
  if (it == params_.end()) {
    return fallback;
  }
  if (!it->is_string()) {
    errors_.push_back(fmt::format("{}: expected a string", name));
    return fallback;
  }
  return it->get<std::string>();
}

auto ParamsReader::Flag(const std::string_view name) -> bool
{
  const auto it = params_.find(name);
  if (it == params_.end()) {
    return false;
  }
  if (!it->is_boolean()) {
    errors_.push_back(fmt::format("{}: expected a boolean", name));
    return false;
  }
  return it->get<bool>();
}

auto ParamsReader::Count(const std::string_view name, const uint64_t fallback)
  -> uint64_t
{
  const auto it = params_.find(name);
  if (it == params_.end()) {
    return fallback;
  }
  if (!it->is_number_unsigned()) {
    errors_.push_back(
      fmt::format("{}: expected a whole number, not negative", name));
    return fallback;
  }
  return it->get<uint64_t>();
}

auto ParamsReader::Topics() -> std::vector<std::string>
{
  auto topics = std::vector<std::string> {};
  const auto it = params_.find("topics");
  if (it == params_.end()) {
    return topics;
  }
  const bool valid = it->is_array()
    && std::ranges::all_of(
      *it, [](const json& topic) -> bool { return topic.is_string(); });
  if (!valid) {
    errors_.emplace_back("topics: expected an array of strings");
    return topics;
  }
  for (const auto& topic : *it) {
    topics.push_back(topic.get<std::string>());
  }
  return topics;
}

auto ParamsReader::RequestId() -> std::string
{
  const auto it = params_.find("id");
  if (it == params_.end()) {
    return {};
  }
  if (!rpc::IsId(*it)) {
    errors_.emplace_back("id: expected a string or a number");
    return {};
  }
  return it->dump();
}

} // namespace oxygen::control::internal
