//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Uuid.h>
#include <Oxygen/Scripting/Bindings/BindingTable.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/Packs/Core/IdsBindings.h>

namespace oxygen::scripting::bindings {

namespace {
  constexpr int kLuaArg1 = 1;

  constexpr const char* kUuidMetatableName = "oxygen.uuid";
  constexpr const char* kHashMetatableName = "oxygen.hash";

  struct UuidUserdata {
    Uuid value;
  };

  struct HashUserdata {
    std::uint64_t value;
  };

  // --- Helper Functions ---

  auto ToUuid(lua_State* state, int index) -> observer_ptr<UuidUserdata>
  {
    void* data = lua_touserdata(state, index);
    if ((data != nullptr) && (lua_getmetatable(state, index) != 0)) {
      lua_getfield(state, LUA_REGISTRYINDEX, kUuidMetatableName);
      if (lua_rawequal(state, -1, -2) != 0) {
        lua_pop(state, 2);
        return observer_ptr { static_cast<UuidUserdata*>(data) };
      }
      lua_pop(state, 2);
    }

    return nullptr;
  }

  auto UuidToString(const Uuid& value) -> std::string
  {
    return oxygen::to_string(value);
  }

  auto ParseUuidString(const std::string_view text) -> std::optional<Uuid>
  {
    const auto parsed = Uuid::FromString(text);
    if (!parsed) {
      return std::nullopt;
    }
    return parsed.value();
  }

  auto PushUuid(lua_State* state, const Uuid& value) -> void
  {
    auto* data = static_cast<UuidUserdata*>(
      lua_newuserdata(state, sizeof(UuidUserdata)));
    data->value = value;
    luaL_getmetatable(state, kUuidMetatableName);
    lua_setmetatable(state, -2);
  }

  auto PushHash(lua_State* state, std::uint64_t value) -> void
  {
    auto* data = static_cast<HashUserdata*>(
      lua_newuserdata(state, sizeof(HashUserdata)));
    data->value = value;
    luaL_getmetatable(state, kHashMetatableName);
    lua_setmetatable(state, -2);
  }

  // --- UUID Bindings ---

  auto LuaUuidNew(lua_State* state) -> int
  {
    PushUuid(state, Uuid::Generate());
    return 1;
  }

  auto LuaUuidToString(lua_State* state) -> int
  {
    if (const auto u = ToUuid(state, kLuaArg1); u != nullptr) {
      std::string s = UuidToString(u->value);
      lua_pushlstring(state, s.c_str(), s.size());
      return 1;
    }
    luaL_error(state, "uuid.to_string expects uuid userdata");
  }

  auto LuaUuidFromString(lua_State* state) -> int
  {
    if (lua_type(state, kLuaArg1) != LUA_TSTRING) {
      luaL_argerror(state, kLuaArg1, "uuid string expected");
    }
    size_t len = 0;
    const char* str = lua_tolstring(state, kLuaArg1, &len);
    if (str == nullptr) {
      luaL_argerror(state, kLuaArg1, "uuid string expected");
    }

    if (const auto parsed = ParseUuidString(std::string_view(str, len));
      parsed.has_value()) {
      PushUuid(state, *parsed);
      return 1;
    }

    lua_pushnil(state);
    return 1;
  }

  auto LuaUuidIsValid(lua_State* state) -> int
  {
    if (ToUuid(state, kLuaArg1) != nullptr) {
      lua_pushboolean(state, 1);
      return 1;
    }
    size_t len = 0;
    const char* str = lua_tolstring(state, kLuaArg1, &len);
    if (str != nullptr) {
      const auto parsed = ParseUuidString(std::string_view(str, len));
      lua_pushboolean(state, parsed.has_value() ? 1 : 0);
      return 1;
    }
    lua_pushboolean(state, 0);
    return 1;
  }

  auto LuaUuidEq(lua_State* state) -> int
  {
    const auto a = ToUuid(state, 1);
    const auto b = ToUuid(state, 2);
    if (a != nullptr && b != nullptr) {
      lua_pushboolean(state, (a->value == b->value) ? 1 : 0);
    } else {
      lua_pushboolean(state, 0);
    }
    return 1;
  }

  // --- Hash Bindings ---

  auto CheckHash(lua_State* state, int index) -> std::uint64_t
  {
    void* data = lua_touserdata(state, index);
    if ((data != nullptr) && (lua_getmetatable(state, index) != 0)) {
      lua_getfield(state, LUA_REGISTRYINDEX, kHashMetatableName);
      if (lua_rawequal(state, -1, -2) != 0) {
        lua_pop(state, 2);
        return static_cast<HashUserdata*>(data)->value;
      }
      lua_pop(state, 2);
    }

    if (lua_isnumber(state, index) != 0) {
      const lua_Number number_value = lua_tonumber(state, index);
      const lua_Integer integer_value = lua_tointeger(state, index);
      if (static_cast<lua_Number>(integer_value) == number_value) {
        return static_cast<std::uint64_t>(integer_value);
      }
      luaL_argerror(
        state, index, "hash integer, hash userdata, or string expected");
    }
    if (lua_isstring(state, index) != 0) {
      size_t len = 0;
      const char* s = lua_tolstring(state, index, &len);
      if (s != nullptr) {
        return ComputeFNV1a64(s, len);
      }
    }
    luaL_argerror(state, index, "hash, number, or string expected");
  }

  auto LuaHash64(lua_State* state) -> int
  {
    if (lua_type(state, kLuaArg1) != LUA_TSTRING) {
      luaL_argerror(state, kLuaArg1, "string expected");
    }
    size_t len = 0;
    const char* s = lua_tolstring(state, kLuaArg1, &len);
    if (s != nullptr) {
      PushHash(state, ComputeFNV1a64(s, len));
      return 1;
    }
    luaL_argerror(state, kLuaArg1, "string expected");
  }

  auto LuaHashCombine64(lua_State* state) -> int
  {
    std::uint64_t seed = CheckHash(state, 1);
    std::uint64_t value = CheckHash(state, 2);

    HashCombine(seed, value);

    PushHash(state, seed);
    return 1;
  }

  auto LuaHashToString(lua_State* state) -> int
  {
    // For debugging
    uint64_t val = CheckHash(state, 1);
    std::string s = std::to_string(val);
    lua_pushlstring(state, s.c_str(), s.size());
    return 1;
  }

  auto LuaHashEq(lua_State* state) -> int
  {
    uint64_t a = CheckHash(state, 1);
    uint64_t b = CheckHash(state, 2);
    lua_pushboolean(state, (a == b) ? 1 : 0);
    return 1;
  }

  constexpr auto kUuidFunctions = std::to_array<BindingFunction>({
    { .name = "new", .function = LuaUuidNew, .signature = "() -> Uuid" },
    {
      .name = "is_valid",
      .function = LuaUuidIsValid,
      .signature = "(value: Uuid | string) -> boolean",
    },
    {
      .name = "to_string",
      .function = LuaUuidToString,
      .signature = "(id: Uuid) -> string",
    },
    {
      .name = "from_string",
      .function = LuaUuidFromString,
      .signature = "(text: string) -> Uuid?",
    },
  });

  constexpr auto kHashFunctions = std::to_array<BindingFunction>({
    {
      .name = "hash64",
      .function = LuaHash64,
      .signature = "(text: string) -> Hash",
    },
    {
      .name = "combine64",
      .function = LuaHashCombine64,
      .signature
      = "(seed: Hash | number | string, value: Hash | number | string) -> Hash",
    },
  });

  constexpr auto kUuidClasses = std::to_array<BindingClass>({
    { .name = "Uuid", .metatable = kUuidMetatableName },
  });

  constexpr auto kHashClasses = std::to_array<BindingClass>({
    { .name = "Hash", .metatable = kHashMetatableName },
  });

  constexpr auto kUuidDescription = std::to_array<BindingNamespaceDescription>({
    { .path = "uuid", .functions = kUuidFunctions, .classes = kUuidClasses },
  });

  constexpr auto kHashDescription = std::to_array<BindingNamespaceDescription>({
    { .path = "hash", .functions = kHashFunctions, .classes = kHashClasses },
  });

} // namespace

auto RegisterUuidBindings(lua_State* state, const int oxygen_table_index)
  -> void
{
  // Register Metatable
  if (luaL_newmetatable(state, kUuidMetatableName) != 0) {
    lua_pushcfunction(state, LuaUuidToString, "__tostring");
    lua_setfield(state, -2, "__tostring");
    lua_pushcfunction(state, LuaUuidEq, "__eq");
    lua_setfield(state, -2, "__eq");
  }
  lua_pop(state, 1);

  const int module_index
    = PushOxygenSubtable(state, oxygen_table_index, "uuid");

  RegisterFunctions(state, module_index, kUuidFunctions);
  lua_pop(state, 1);
}

auto DescribeUuidBindings() -> std::span<const BindingNamespaceDescription>
{
  return kUuidDescription;
}

auto RegisterHashBindings(lua_State* state, const int oxygen_table_index)
  -> void
{
  if (luaL_newmetatable(state, kHashMetatableName) != 0) {
    lua_pushcfunction(state, LuaHashToString, "__tostring");
    lua_setfield(state, -2, "__tostring");
    lua_pushcfunction(state, LuaHashEq, "__eq");
    lua_setfield(state, -2, "__eq");
  }
  lua_pop(state, 1);

  const int module_index
    = PushOxygenSubtable(state, oxygen_table_index, "hash");

  RegisterFunctions(state, module_index, kHashFunctions);
  lua_pop(state, 1);
}

auto DescribeHashBindings() -> std::span<const BindingNamespaceDescription>
{
  return kHashDescription;
}

} // namespace oxygen::scripting::bindings
