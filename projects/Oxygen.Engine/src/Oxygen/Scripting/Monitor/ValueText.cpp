//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include <fmt/format.h>
#include <lua.h>
#include <lualib.h>

#include <Oxygen/Scripting/Monitor/ValueText.h>

namespace oxygen::scripting {

namespace {

  constexpr auto kLongestText = std::size_t { 80 };
  constexpr auto kMostEntries = 8;

  auto Shortened(const std::string_view text) -> std::string
  {
    auto shown = std::string(text.substr(0, kLongestText));
    std::ranges::replace_if(
      shown,
      [](const char letter) -> bool { return letter < ' ' && letter >= 0; },
      ' ');
    return text.size() > kLongestText ? shown + "..." : shown;
  }

  auto TextAt(lua_State* state, const int index) -> std::string_view
  {
    auto length = std::size_t { 0 };
    const auto* const text = lua_tolstring(state, index, &length);
    return text != nullptr ? std::string_view { text, length }
                           : std::string_view {};
  }

  auto EntriesText(lua_State* state, const int table, const ValueDetail detail)
    -> std::string
  {
    if (lua_checkstack(state, 4) == 0) {
      return "{...}";
    }
    auto text = std::string {};
    auto count = 0;
    lua_pushnil(state);
    while (lua_next(state, table) != 0) {
      text += text.empty() ? " " : ", ";
      if (count++ == kMostEntries) {
        text += "...";
        lua_pop(state, 2); // value and key
        break;
      }
      if (lua_type(state, -2) == LUA_TSTRING) {
        text += Shortened(TextAt(state, -2)) + " = ";
      } else if (lua_type(state, -2) != LUA_TNUMBER) {
        text += "[" + ValueText(state, -2, detail) + "] = ";
      }
      // A table can hold itself, so a table in a table is not opened.
      text += lua_istable(state, -1) ? "{...}" : ValueText(state, -1, detail);
      lua_pop(state, 1); // value; the key finds the next one
    }
    return text.empty() ? "{}" : "{" + text + " }";
  }

  auto ObjectText(lua_State* state, const int index, const ValueDetail detail)
    -> std::string
  {
    if (detail == ValueDetail::kObjects
      && luaL_callmeta(state, index, "__tostring") != 0) {
      auto text = Shortened(TextAt(state, -1));
      lua_pop(state, 1);
      return text;
    }
    return luaL_typename(state, index);
  }

} // namespace

auto ValueText(lua_State* state, const int index, const ValueDetail detail)
  -> std::string
{
  const auto at = lua_absindex(state, index);
  switch (lua_type(state, at)) {
  case LUA_TNONE:
  case LUA_TNIL:
    return "nil";
  case LUA_TBOOLEAN:
    return lua_toboolean(state, at) != 0 ? "true" : "false";
  case LUA_TNUMBER:
    return fmt::format("{:.14g}", lua_tonumber(state, at));
  case LUA_TSTRING:
    return fmt::format("\"{}\"", Shortened(TextAt(state, at)));
  case LUA_TVECTOR: {
    const auto parts = std::span<const float, 3>(lua_tovector(state, at), 3);
    return fmt::format(
      "({:.7g}, {:.7g}, {:.7g})", parts[0], parts[1], parts[2]);
  }
  case LUA_TTABLE:
    return EntriesText(state, at, detail);
  case LUA_TUSERDATA:
    return ObjectText(state, at, detail);
  default:
    return lua_typename(state, lua_type(state, at));
  }
}

auto InSmallLetters(const std::string_view text) -> std::string
{
  auto small = std::string(text);
  std::ranges::transform(small, small.begin(), [](const char letter) -> char {
    return letter >= 'A' && letter <= 'Z'
      ? static_cast<char>(letter + ('a' - 'A'))
      : letter;
  });
  return small;
}

} // namespace oxygen::scripting
