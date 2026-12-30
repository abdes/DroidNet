//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/Bridge/TypeDefinitions.h>
#include <Oxygen/Scripting/Bindings/DefinitionComment.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Changes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/MayLeaveOut.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Settings.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

//! \file
//! The only code that knows both C++ and Luau types. To offer a new type to
//! scripts, write a conversion for it here, and nothing else.

namespace oxygen::scripting::bindings::bridge {

template <typename T> using ReadResult = Result<T, api::Mistake>;

//! How a C++ type becomes a value of Luau, and back.
/*!
 - `Read(value)` returns what a script has given, or what is wrong with it. It
   raises no error, and leaves the stack as it was.
 - `Write(state, value)` pushes one value. Only a refusal has a second one.
 - `Matches(value)` says whether a value has the type at all. Only the types of
 a `std::variant` need it.
 - `Describe(types, origin)` returns the type in the definitions. When this has
   a name, or holds types that have one, it adds them to `types`.

 A type that scripts only get needs no `Read`, and one that they only give no
 `Write`. A type without a conversion does not compile in the script API.
*/
template <typename T> struct Conversion;

template <typename T>
concept Described = requires(TypeDefinitions& types) {
  {
    Conversion<T>::Describe(types, Origin::kScript)
  } -> std::same_as<std::string>;
};

template <typename T>
concept Readable = Described<T> && requires(const StackValue& value) {
  { Conversion<T>::Read(value) } -> std::same_as<ReadResult<T>>;
};

template <typename T>
concept Writable = Described<T> && requires(lua_State* state, const T& value) {
  Conversion<T>::Write(state, value);
};

//=== Simple values ===-----------------------------------------------------//

// Each conversion says its type as a `std::string`, since most have to make it.
// NOLINTBEGIN(modernize-use-string-view)

template <> struct Conversion<bool> {
  static auto Matches(const StackValue& value) -> bool
  {
    return value.Is(LUA_TBOOLEAN);
  }

  static auto Read(const StackValue& value) -> ReadResult<bool>
  {
    if (!value.Is(LUA_TBOOLEAN)) {
      return Err(WrongType(value, "true or false"));
    }
    return Ok(lua_toboolean(value.State(), value.Index()) != 0);
  }

  static auto Write(lua_State* state, const bool value) -> void
  {
    lua_pushboolean(state, value ? 1 : 0);
  }

  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "boolean";
  }
};

template <std::floating_point T> struct Conversion<T> {
  static auto Matches(const StackValue& value) -> bool
  {
    return value.Is(LUA_TNUMBER);
  }

  static auto Read(const StackValue& value) -> ReadResult<T>
  {
    if (!value.Is(LUA_TNUMBER)) {
      return Err(WrongType(value, "a number"));
    }
    // A number that is too large for T becomes infinite here.
    const auto number = static_cast<T>(value.Number());
    if (!std::isfinite(number)) {
      return Err(api::Mistake { .subject = {}, .message = "must be finite" });
    }
    return Ok(number);
  }

  static auto Write(lua_State* state, const T value) -> void
  {
    lua_pushnumber(state, static_cast<double>(value));
  }

  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "number";
  }
};

//! Whole numbers that a number of Luau holds exactly.
template <std::integral T>
  requires(sizeof(T) <= sizeof(std::uint32_t))
struct Conversion<T> {
  static auto Read(const StackValue& value) -> ReadResult<T>
  {
    if (!value.Is(LUA_TNUMBER)) {
      return Err(WrongType(value, "a whole number"));
    }
    constexpr auto kLeast = std::numeric_limits<T>::min();
    constexpr auto kLargest = std::numeric_limits<T>::max();
    const auto number = value.Number();
    const bool is_whole = std::trunc(number) == number;
    const bool is_in_range = number >= static_cast<double>(kLeast)
      && number <= static_cast<double>(kLargest);
    if (!is_whole || !is_in_range) {
      return Err(api::Mistake {
        .subject = {},
        .message
        = fmt::format("must be a whole number from {} to {}", kLeast, kLargest),
      });
    }
    return Ok(static_cast<T>(number));
  }

  static auto Write(lua_State* state, const T value) -> void
  {
    lua_pushnumber(state, static_cast<double>(value));
  }

  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "number";
  }
};

template <> struct Conversion<Vec3> {
  static auto Matches(const StackValue& value) -> bool
  {
    return value.Is(LUA_TVECTOR);
  }

  static auto Read(const StackValue& value) -> ReadResult<Vec3>
  {
    const auto* const vector = lua_tovector(value.State(), value.Index());
    if (vector == nullptr) {
      return Err(WrongType(value, "a vector"));
    }
    // NOLINTNEXTLINE(*-pro-bounds-pointer-arithmetic): Luau gives a pointer.
    const auto read = Vec3 { vector[0], vector[1], vector[2] };
    if (!std::isfinite(read.x) || !std::isfinite(read.y)
      || !std::isfinite(read.z)) {
      return Err(api::Mistake { .subject = {}, .message = "must be finite" });
    }
    return Ok(read);
  }

  static auto Write(lua_State* state, const Vec3& value) -> void
  {
    lua_pushvector(state, value.x, value.y, value.z);
  }

  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "vector";
  }
};

template <> struct Conversion<std::string_view> {
  static auto Write(lua_State* state, const std::string_view value) -> void
  {
    lua_pushlstring(state, value.data(), value.size());
  }

  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "string";
  }
};

template <> struct Conversion<std::string> : Conversion<std::string_view> {
  static auto Matches(const StackValue& value) -> bool
  {
    return value.Is(LUA_TSTRING);
  }

  static auto Read(const StackValue& value) -> ReadResult<std::string>
  {
    if (!value.Is(LUA_TSTRING)) {
      return Err(WrongType(value, "a string"));
    }
    return Ok(std::string(value.Text()));
  }
};

//! What a function gives back that returns nothing.
struct NoAnswer { };

template <> struct Conversion<NoAnswer> {
  static auto Write(lua_State* /*state*/, NoAnswer /*value*/) -> void { }

  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "()";
  }
};

template <api::ChoiceType T> struct Conversion<T> {
  static auto Read(const StackValue& value) -> ReadResult<T>
  {
    if (!value.Is(LUA_TSTRING)) {
      return Err(WrongType(value, "one of " + JoinWords(", ")));
    }
    for (const auto& word : api::Words<T>::kAll) {
      if (word.text == value.Text()) {
        return Ok(word.value);
      }
    }
    return Err(api::Mistake {
      .subject = {},
      .message = fmt::format(
        "must be one of {}, and not \"{}\"", JoinWords(", "), value.Text()),
    });
  }

  static auto Write(lua_State* state, const T value) -> void
  {
    for (const auto& word : api::Words<T>::kAll) {
      if (word.value == value) {
        lua_pushlstring(state, word.text.data(), word.text.size());
        return;
      }
    }
    lua_pushnil(state); // a value that the enumeration does not have
  }

  static auto Describe(TypeDefinitions& types, Origin /*origin*/) -> std::string
  {
    return types.Add(
      api::Words<T>::kName, [] -> std::string { return JoinWords(" | "); });
  }

private:
  static auto JoinWords(const std::string_view separator) -> std::string
  {
    auto text = std::string {};
    for (const auto& word : api::Words<T>::kAll) {
      text += text.empty() ? std::string_view {} : separator;
      text += fmt::format("\"{}\"", word.text);
    }
    return text;
  }
};

// NOLINTEND(modernize-use-string-view)

//=== Values that hold others ===-------------------------------------------//

template <typename T> struct Conversion<std::optional<T>> {
  static auto Read(const StackValue& value) -> ReadResult<std::optional<T>>
    requires Readable<T>
  {
    if (value.IsNil()) {
      return Ok(std::optional<T> {});
    }
    auto read = Conversion<T>::Read(value);
    if (!read) {
      return Err(std::move(read).error());
    }
    return Ok(std::optional<T> { *std::move(read) });
  }

  static auto Write(lua_State* state, const std::optional<T>& value) -> void
    requires Writable<T>
  {
    if (value) {
      Conversion<T>::Write(state, *value);
    } else {
      lua_pushnil(state);
    }
  }

  static auto Describe(TypeDefinitions& types, const Origin origin)
    -> std::string
    requires Described<T>
  {
    return Conversion<T>::Describe(types, origin) + "?";
  }
};

//! The definitions do not speak of what is gone.
template <typename T> struct Conversion<api::WhileThere<T>> {
  static auto Write(lua_State* state, const api::WhileThere<T>& value) -> void
    requires Writable<T>
  {
    Conversion<std::optional<T>>::Write(state, value);
  }

  static auto Describe(TypeDefinitions& types, const Origin origin)
    -> std::string
    requires Described<T>
  {
    return Conversion<T>::Describe(types, origin);
  }
};

template <typename T> struct Conversion<api::MayLeaveOut<T>> {
  static auto Read(const StackValue& value) -> ReadResult<api::MayLeaveOut<T>>
    requires Readable<T>
  {
    if (value.IsLeftOut()) {
      return Ok(api::MayLeaveOut<T> {});
    }
    if (value.IsNil()) {
      return Err(api::Mistake {
        .subject = {},
        .message = "is nil. Give a value, or leave it out",
      });
    }
    auto read = Conversion<T>::Read(value);
    if (!read) {
      return Err(std::move(read).error());
    }
    return Ok(api::MayLeaveOut<T> { *std::move(read) });
  }

  //! Luau has no type for it, so the definitions cannot tell it from `nil`.
  static auto Describe(TypeDefinitions& types, const Origin origin)
    -> std::string
    requires Described<T>
  {
    return Conversion<std::optional<T>>::Describe(types, origin);
  }
};

//! What a function gives back that can be refused: its value, or `nil` and the
//! reason. Without a value it is `true`, or `false` and the reason.
template <typename T> struct Conversion<Result<T, api::Refusal>> {
  static constexpr bool kHasValue = !std::is_void_v<T>;

  static auto Write(lua_State* state, const Result<T, api::Refusal>& answer)
    -> void
  {
    if (answer) {
      if constexpr (kHasValue) {
        Conversion<T>::Write(state, *answer);
      } else {
        lua_pushboolean(state, 1);
      }
      return;
    }
    if constexpr (kHasValue) {
      lua_pushnil(state);
    } else {
      lua_pushboolean(state, 0);
    }
    const auto why = answer.error().why;
    lua_pushlstring(state, why.data(), why.size());
  }

  //! A script reads the reason only when there is no value, so the definitions
  //! say that it is there.
  static auto Describe(TypeDefinitions& types, const Origin origin)
    -> std::string
  {
    if constexpr (kHasValue) {
      return fmt::format(
        "({}?, string)", Conversion<T>::Describe(types, origin));
    } else {
      return "(boolean, string)";
    }
  }
};

//! One of several types, which look different in Luau. `ScriptView` can give
//! the definitions a name for it.
template <typename... Types>
  requires(!api::SettingsType<std::variant<Types...>>)
struct Conversion<std::variant<Types...>> {
  using Variant = std::variant<Types...>;

  static auto Read(const StackValue& value) -> ReadResult<Variant>
    requires(Readable<Types> && ...)
  {
    auto read = std::optional<ReadResult<Variant>> {};
    const auto read_as
      = [&]<typename T>(std::type_identity<T> /*type*/) -> bool {
      if (!Conversion<T>::Matches(value)) {
        return false;
      }
      auto one = Conversion<T>::Read(value);
      if (one) {
        read.emplace(Ok(Variant { std::in_place_type<T>, *std::move(one) }));
      } else {
        read.emplace(Err(std::move(one).error()));
      }
      return true;
    };
    static_cast<void>((read_as(std::type_identity<Types> {}) || ...));
    if (read) {
      return *std::move(read);
    }
    auto types = TypeDefinitions {};
    return Err(WrongType(value, "a " + JoinTypes(types, Origin::kScript)));
  }

  static auto Write(lua_State* state, const Variant& value) -> void
    requires(Writable<Types> && ...)
  {
    std::visit(
      [state](const auto& one) -> void {
        Conversion<std::remove_cvref_t<decltype(one)>>::Write(state, one);
      },
      value);
  }

  static auto Describe(TypeDefinitions& types, const Origin origin)
    -> std::string
    requires(Described<Types> && ...)
  {
    if constexpr (requires { api::ScriptView<Variant>::kName; }) {
      return types.Add(api::ScriptView<Variant>::kName,
        [&] -> std::string { return JoinTypes(types, origin); });
    } else {
      return JoinTypes(types, origin);
    }
  }

private:
  static auto JoinTypes(TypeDefinitions& types, const Origin origin)
    -> std::string
  {
    auto text = std::string {};
    ((text += (text.empty() ? "" : " | ")
         + Conversion<Types>::Describe(types, origin)),
      ...);
    return text;
  }
};

//! A list of a fixed length. What a script gets cannot be changed, since that
//! would change nothing in the engine.
template <typename T, std::size_t kSize>
struct Conversion<std::array<T, kSize>> {
  static auto Read(const StackValue& value) -> ReadResult<std::array<T, kSize>>
    requires Readable<T>
  {
    if (!value.Is(LUA_TTABLE)) {
      return Err(WrongType(value, "a list"));
    }
    const auto length = lua_objlen(value.State(), value.Index());
    if (std::cmp_not_equal(length, kSize)) {
      return Err(api::Mistake {
        .subject = {},
        .message
        = fmt::format("must have {} values, and not {}", kSize, length),
      });
    }
    auto items = std::array<T, kSize> {};
    for (auto position = 1; auto& item : items) {
      lua_rawgeti(value.State(), value.Index(), position);
      auto read = Conversion<T>::Read(StackValue { value.State(), -1 });
      lua_pop(value.State(), 1);
      if (!read) {
        return Err(
          Within(fmt::format("[{}]", position), std::move(read).error()));
      }
      item = *std::move(read);
      ++position;
    }
    return Ok(std::move(items));
  }

  static auto Write(lua_State* state, const std::array<T, kSize>& value) -> void
    requires Writable<T>
  {
    lua_createtable(state, static_cast<int>(kSize), 0);
    for (auto position = 1; const auto& item : value) {
      Conversion<T>::Write(state, item);
      lua_rawseti(state, -2, position);
      ++position;
    }
    lua_setreadonly(state, -1, 1);
  }

  static auto Describe(TypeDefinitions& types, const Origin origin)
    -> std::string
    requires Described<T>
  {
    return fmt::format("{{ {} }}", Conversion<T>::Describe(types, origin));
  }
};

//! A list of any length. What a script gets cannot be changed, for the same
//! reason.
template <typename T> struct Conversion<std::vector<T>> {
  static auto Matches(const StackValue& value) -> bool
  {
    return value.Is(LUA_TTABLE);
  }

  static auto Read(const StackValue& value) -> ReadResult<std::vector<T>>
    requires Readable<T>
  {
    if (!value.Is(LUA_TTABLE)) {
      return Err(WrongType(value, "a list"));
    }
    auto* const state = value.State();
    const auto length = lua_objlen(state, value.Index());
    auto items = std::vector<T> {};
    items.reserve(static_cast<std::size_t>(length));
    for (auto position = 1; position <= length; ++position) {
      lua_rawgeti(state, value.Index(), position);
      auto read = Conversion<T>::Read(StackValue { state, -1 });
      lua_pop(state, 1);
      if (!read) {
        return Err(
          Within(fmt::format("[{}]", position), std::move(read).error()));
      }
      items.push_back(*std::move(read));
    }
    return Ok(std::move(items));
  }

  static auto Write(lua_State* state, const std::vector<T>& value) -> void
    requires Writable<T>
  {
    lua_createtable(state, static_cast<int>(value.size()), 0);
    for (auto position = 1; const auto& item : value) {
      Conversion<T>::Write(state, item);
      lua_rawseti(state, -2, position);
      ++position;
    }
    lua_setreadonly(state, -1, 1);
  }

  static auto Describe(TypeDefinitions& types, const Origin origin)
    -> std::string
    requires Described<T>
  {
    return fmt::format("{{ {} }}", Conversion<T>::Describe(types, origin));
  }
};

//=== Settings ===----------------------------------------------------------//

//! The settings that a table names. An unknown name in it is a mistake.
template <typename Settings> struct Conversion<api::Changes<Settings>> {
  using Changes = api::Changes<Settings>;

  static auto Read(const StackValue& value) -> ReadResult<Changes>
  {
    if (!value.Is(LUA_TTABLE)) {
      return Err(WrongType(value, "a table"));
    }
    auto* const state = value.State();
    auto changes = Changes {};
    lua_pushnil(state);
    while (lua_next(state, value.Index()) != 0) {
      auto mistake = ReadEntry(
        StackValue { state, -2 }, StackValue { state, -1 }, changes);
      if (mistake) {
        lua_pop(state, 2); // key and value
        return Err(*std::move(mistake));
      }
      lua_pop(state, 1); // value
    }
    return Ok(std::move(changes));
  }

  static auto Describe(TypeDefinitions& types, Origin /*origin*/) -> std::string
  {
    return types.Add(std::string(Name()) + "Input", [&types] -> std::string {
      return Conversion::DescribeSettings(types, Origin::kScript);
    });
  }

  //! The settings between braces, one on each line, with their comments.
  static auto DescribeSettings(TypeDefinitions& types, const Origin origin)
    -> std::string
  {
    auto text = std::string { "{\n" };
    api::ForEachSetting<Settings>([&](const auto index) -> void {
      using Setting = api::SettingAt<Settings, index()>;
      using Value = Setting::Value;
      const bool can_be_missing = origin == Origin::kScript;
      text += DefinitionComment(Setting::kComment, "  ");
      auto type = Conversion<Value>::Describe(types, origin);
      if (can_be_missing && !type.ends_with('?')) {
        type += '?';
      }
      text += fmt::format("  {}: {},\n", Setting::kName, type);
    });
    return text + "}";
  }

  static constexpr auto Name() -> std::string_view
  {
    if constexpr (requires { api::Fields<Settings>::kName; }) {
      return api::Fields<Settings>::kName;
    } else {
      return api::ScriptView<Settings>::kName;
    }
  }

private:
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): as in Luau.
  static auto ReadEntry(const StackValue& key, const StackValue& value,
    Changes& changes) -> std::optional<api::Mistake>
  {
    if (!key.Is(LUA_TSTRING)) {
      return api::Mistake {
        .subject = {},
        .message = fmt::format("must name each setting of {}", Name()),
      };
    }
    const auto name = key.Text();
    const auto found = api::FindSetting<Settings>(name);
    if (found == api::kSettingCount<Settings>) {
      return UnknownName(name, fmt::format("a setting of {}", Name()),
        api::kSettingNames<Settings>);
    }
    auto mistake = std::optional<api::Mistake> {};
    api::ForEachSetting<Settings>([&](const auto index) -> void {
      if (index() != found) {
        return;
      }
      auto& change = changes.template At<index()>();
      using Change = std::remove_reference_t<decltype(change)>::value_type;
      auto read = Conversion<Change>::Read(value);
      if (read) {
        change = *std::move(read);
      } else {
        mistake = Within(name, std::move(read).error());
      }
    });
    return mistake;
  }
};

//! A struct as a whole. What a script does not name has its usual value. What
//! a script gets cannot be changed, since that would change nothing in the
//! engine.
template <api::SettingsType Settings> struct Conversion<Settings> {
  using Changes = Conversion<api::Changes<Settings>>;

  static auto Read(const StackValue& value) -> ReadResult<Settings>
  {
    const auto changes = Changes::Read(value);
    if (!changes) {
      return Err(changes.error());
    }
    auto settings = Settings {};
    if (auto mistake = changes->ApplyTo(settings)) {
      return Err(*std::move(mistake));
    }
    return Ok(std::move(settings));
  }

  static auto Write(lua_State* state, const Settings& settings) -> void
  {
    lua_createtable(state, 0, static_cast<int>(api::kSettingCount<Settings>));
    api::ForEachSetting<Settings>([&](const auto index) -> void {
      using Setting = api::SettingAt<Settings, index()>;
      Setting::Access(settings, [state](const auto& value) -> void {
        Conversion<std::remove_cvref_t<decltype(value)>>::Write(state, value);
        lua_setfield(state, -2, Setting::kName);
      });
    });
    lua_setreadonly(state, -1, 1);
  }

  static auto Describe(TypeDefinitions& types, const Origin origin)
    -> std::string
  {
    if (origin == Origin::kScript) {
      return Changes::Describe(types, origin);
    }
    return types.Add(std::string(Changes::Name()), [&types] -> std::string {
      return Changes::DescribeSettings(types, Origin::kEngine);
    });
  }
};

} // namespace oxygen::scripting::bindings::bridge
