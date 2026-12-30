//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scripting/Api/Scene/Game.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/RunCommand.h>

namespace oxygen::scripting::api {

namespace {

  //! Null for what belongs to one level only, such as a node.
  auto ToJson(const scene::GivenValue& given) -> nlohmann::json
  {
    return std::visit(
      [](const auto& value) -> nlohmann::json {
        using T = std::remove_cvref_t<decltype(value)>;
        if constexpr (std::is_same_v<T, bool> || std::is_same_v<T, double>
          || std::is_same_v<T, std::string>) {
          return value;
        } else if constexpr (std::is_same_v<T, Vec3>) {
          return nlohmann::json::array({ value.x, value.y, value.z });
        } else {
          return nullptr;
        }
      },
      given);
  }

  auto FromJson(const nlohmann::json& value) -> std::optional<scene::GivenValue>
  {
    if (value.is_boolean()) {
      return value.get<bool>();
    }
    if (value.is_number()) {
      return value.get<double>();
    }
    if (value.is_string()) {
      return value.get<std::string>();
    }
    if (value.is_array() && value.size() == 3U && value[0].is_number()
      && value[1].is_number() && value[2].is_number()) {
      return Vec3 { value[0].get<float>(), value[1].get<float>(),
        value[2].get<float>() };
    }
    return std::nullopt;
  }

} // namespace

auto Won(const Ruling& now, const Game& /*self*/,
  const std::optional<scene::GivenParams>& values) -> Result<bool, Mistake>
{
  auto brought = nlohmann::json::object();
  if (values) {
    for (const auto& [name, given] : values->Entries()) {
      auto value = ToJson(given);
      if (value.is_null()) {
        return Err(Mistake {
          .subject = name,
          .message = "belongs to this level, and cannot go to the next one",
        });
      }
      brought[name] = std::move(value);
    }
  }
  const auto result
    = RunCommand(now, "ngin.level.won", { { "brought", brought.dump() } });
  return Ok(result && result->status == commands::ExecutionStatus::kOk);
}

auto GetBrought(const Asking& now, const Game& /*self*/) -> scene::GivenParams
{
  auto params = scene::GivenParams {};
  const auto result
    = RunCommand(now, "ngin.level.brought", nlohmann::json::object());
  if (result && result->data.is_object()) {
    for (const auto& [name, value] : result->data.items()) {
      if (auto given = FromJson(value)) {
        params.Add(name, *std::move(given));
      }
    }
  }
  return params;
}

} // namespace oxygen::scripting::api
