//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <cstdint>
#include <limits>
#include <random>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Scripting/Module/Dice.h>

namespace oxygen::scripting {

namespace {

  constexpr auto kWordBits = 32U;

  auto DiceOf(lua_State* state) -> Dice&
  {
    return *static_cast<Dice*>(lua_touserdata(state, lua_upvalueindex(1)));
  }

  //! A whole number from `lowest` on, one of `count`.
  auto PushOneOf(lua_State* state, const std::int64_t lowest,
    const std::uint64_t count) -> int
  {
    const auto thrown = (count * DiceOf(state).Throw()) >> kWordBits;
    lua_pushnumber(
      state, static_cast<double>(lowest + static_cast<std::int64_t>(thrown)));
    return 1;
  }

  //! `math.random()`, `math.random(highest)`, `math.random(lowest, highest)`.
  auto Random(lua_State* state) -> int
  {
    switch (lua_gettop(state)) {
    case 0: {
      auto& dice = DiceOf(state);
      const auto low = std::uint64_t { dice.Throw() };
      const auto high = std::uint64_t { dice.Throw() };
      lua_pushnumber(state,
        std::ldexp(static_cast<double>((high << kWordBits) | low),
          -std::numeric_limits<std::uint64_t>::digits));
      return 1;
    }
    case 1: {
      const auto highest = luaL_checkinteger(state, 1);
      luaL_argcheck(state, 1 <= highest, 1, "interval is empty");
      return PushOneOf(state, 1, static_cast<std::uint64_t>(highest));
    }
    case 2: {
      const auto lowest = std::int64_t { luaL_checkinteger(state, 1) };
      const auto highest = std::int64_t { luaL_checkinteger(state, 2) };
      luaL_argcheck(state, lowest <= highest, 2, "interval is empty");
      return PushOneOf(
        state, lowest, static_cast<std::uint64_t>(highest - lowest) + 1U);
    }
    default:
      luaL_error(state, "wrong number of arguments");
    }
  }

  //! `math.randomseed(seed)`.
  auto RandomSeed(lua_State* state) -> int
  {
    DiceOf(state).Seed(static_cast<std::uint64_t>(luaL_checkinteger(state, 1)));
    return 0;
  }

} // namespace

Dice::Dice()
{
  auto device = std::random_device {};
  Seed((std::uint64_t { device() } << kWordBits) | device());
}

auto Dice::Attach(lua_State* state) -> void
{
  lua_getglobal(state, LUA_MATHLIBNAME);
  const auto put
    = [&](const char* const name, const lua_CFunction function) -> void {
    lua_pushlightuserdata(state, this);
    lua_pushcclosure(state, function, name, 1);
    lua_setfield(state, -2, name);
  };
  put("random", &Random);
  put("randomseed", &RandomSeed);
  lua_pop(state, 1);
}

auto Dice::BeginTick(const std::uint64_t seed) -> void
{
  is_in_tick_ = true;
  Seed(seed);
}

auto Dice::EndTick() -> void { is_in_tick_ = false; }

//! This is SplitMix64. Of its 64 bits, the upper half is given.
auto Dice::Throw() -> std::uint32_t
{
  auto& state = is_in_tick_ ? rules_ : show_;
  state += 0x9E3779B97F4A7C15ULL;
  auto mixed = state;
  mixed = (mixed ^ (mixed >> 30U)) * 0xBF58476D1CE4E5B9ULL;
  mixed = (mixed ^ (mixed >> 27U)) * 0x94D049BB133111EBULL;
  return static_cast<std::uint32_t>((mixed ^ (mixed >> 31U)) >> kWordBits);
}

auto Dice::Seed(const std::uint64_t seed) -> void
{
  (is_in_tick_ ? rules_ : show_) = seed;
}

} // namespace oxygen::scripting
