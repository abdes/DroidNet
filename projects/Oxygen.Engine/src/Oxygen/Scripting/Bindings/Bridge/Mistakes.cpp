//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <span>
#include <string>
#include <string_view>

#include <fmt/format.h>
#include <lua.h>
#include <lualib.h>

#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Scripting/Analysis/SimilarName.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/ScriptPhase.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>

namespace oxygen::scripting::bindings::bridge {

auto WrongType(const StackValue& value, const std::string_view expected)
  -> api::Mistake
{
  return {
    .subject = {},
    .message
    = fmt::format("must be {}, and not {}", expected, value.TypeName()),
  };
}

auto UnknownName(const std::string_view name, const std::string_view expected,
  const std::span<const std::string_view> known) -> api::Mistake
{
  const auto meant = FindSimilarName(name, known);
  return {
    .subject = std::string(name),
    .message = fmt::format("is not {}{}", expected,
      meant.empty() ? "" : fmt::format(". Did you mean '{}'?", meant)),
  };
}

auto NotAllowed(const core::PhaseId phase,
  const std::span<const core::PhaseId> allowed) -> api::Mistake
{
  auto names = std::string {};
  for (const auto each : allowed) {
    names += names.empty() ? "" : ", ";
    names += NameOfPhase(each);
  }
  return {
    .subject = {},
    .message
    = fmt::format("not allowed in {}, only in {}", NameOfPhase(phase), names),
  };
}

auto Within(const std::string_view name, api::Mistake mistake) -> api::Mistake
{
  const bool is_item = mistake.subject.starts_with('[');
  const auto* const separator = mistake.subject.empty() || is_item ? "" : ".";
  mistake.subject = fmt::format("{}{}{}", name, separator, mistake.subject);
  return mistake;
}

auto PushMistake(lua_State* state, const std::string_view where,
  const api::Mistake& mistake) -> void
{
  const auto text = mistake.subject.empty()
    ? fmt::format("{}: {}", where, mistake.message)
    : fmt::format("{}: '{}' {}", where, mistake.subject, mistake.message);
  luaL_where(state, 1);
  lua_pushlstring(state, text.data(), text.size());
  lua_concat(state, 2);
}

auto RaiseMistake(lua_State* state, const std::string_view where,
  const api::Mistake& mistake) -> void
{
  PushMistake(state, where, mistake);
  lua_error(state);
}

} // namespace oxygen::scripting::bindings::bridge
