//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/Bridge/TypeDefinitions.h>
#include <Oxygen/Scripting/Bindings/ScriptPhase.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Callback.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>

//! \file
//! How scripts give a function that listens, and what they say about it.

namespace oxygen::scripting::bindings::bridge {

template <typename Value> struct Conversion<api::Callback<Value>> {
  static auto Read(const StackValue& value) -> ReadResult<api::Callback<Value>>
  {
    if (!value.Is(LUA_TFUNCTION)) {
      return Err(WrongType(value, "a function"));
    }
    return Ok(api::Callback<Value> { value.Index() });
  }

  static auto Describe(TypeDefinitions& types, Origin /*origin*/) -> std::string
  {
    return fmt::format(
      "(value: {}) -> ()", Conversion<Value>::Describe(types, Origin::kEngine));
  }
};

//! Reads a function whose arguments only the declaration of a script knows.
template <typename CallbackType>
auto ReadCallback(const StackValue& value) -> ReadResult<CallbackType>
{
  if (!value.Is(LUA_TFUNCTION)) {
    return Err(WrongType(value, "a function"));
  }
  return Ok(CallbackType { value.Index() });
}

template <> struct Conversion<api::MessageCallback> {
  static auto Read(const StackValue& value) -> ReadResult<api::MessageCallback>
  {
    return ReadCallback<api::MessageCallback>(value);
  }

  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "(message: any, who: SceneNode) -> ()";
  }
};

template <> struct Conversion<api::ChangeCallback> {
  static auto Read(const StackValue& value) -> ReadResult<api::ChangeCallback>
  {
    return ReadCallback<api::ChangeCallback>(value);
  }

  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "(value: any, who: SceneNode) -> ()";
  }
};

//! Reads a phase as scripts call it, such as `gameplay`.
inline auto ReadPhase(const StackValue& value) -> ReadResult<core::PhaseId>
{
  const auto name = Conversion<std::string>::Read(value);
  if (!name) {
    return Err(name.error());
  }
  const auto phase = FindPhase(*name);
  if (!phase) {
    return Err(api::Mistake {
      .subject = {},
      .message = "is not a phase in which scripts run",
    });
  }
  return Ok(*phase);
}

template <> struct Conversion<api::ListenOptions> {
  static constexpr auto kPhase = std::string_view { "phase" };
  static constexpr auto kPriority = std::string_view { "priority" };

  static auto Read(const StackValue& value) -> ReadResult<api::ListenOptions>
  {
    if (!value.Is(LUA_TTABLE)) {
      return Err(WrongType(value, "a table"));
    }
    auto* const state = value.State();
    auto options = api::ListenOptions {};
    lua_pushnil(state);
    while (lua_next(state, value.Index()) != 0) {
      auto mistake = ReadEntry(
        StackValue { state, -2 }, StackValue { state, -1 }, options);
      if (mistake) {
        lua_pop(state, 2); // key and value
        return Err(*std::move(mistake));
      }
      lua_pop(state, 1); // value
    }
    return Ok(options);
  }

  //! `Core/Events.h` defines it.
  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "EventListenOptions";
  }

private:
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): as in Luau.
  static auto ReadEntry(const StackValue& key, const StackValue& value,
    api::ListenOptions& options) -> std::optional<api::Mistake>
  {
    const auto name = key.Is(LUA_TSTRING) ? key.Text() : key.TypeName();
    if (name == kPhase) {
      const auto phase = ReadPhase(value);
      if (!phase) {
        return Within(name, phase.error());
      }
      options.phase = *phase;
      return std::nullopt;
    }
    if (name == kPriority) {
      const auto priority = Conversion<int>::Read(value);
      if (!priority) {
        return Within(name, priority.error());
      }
      options.priority = *priority;
      return std::nullopt;
    }
    return UnknownName(name, "an option", std::array { kPhase, kPriority });
  }
};

template <> struct Conversion<api::SendOptions> {
  static constexpr auto kPhase = std::string_view { "phase" };

  static auto Read(const StackValue& value) -> ReadResult<api::SendOptions>
  {
    if (!value.Is(LUA_TTABLE)) {
      return Err(WrongType(value, "a table"));
    }
    auto* const state = value.State();
    auto options = api::SendOptions {};
    lua_pushnil(state);
    while (lua_next(state, value.Index()) != 0) {
      const auto key = StackValue { state, -2 };
      const auto name = key.Is(LUA_TSTRING) ? key.Text() : key.TypeName();
      const auto phase = ReadPhase(StackValue { state, -1 });
      auto mistake = std::optional<api::Mistake> {};
      if (name != kPhase) {
        mistake = UnknownName(name, "an option", std::array { kPhase });
      } else if (!phase) {
        mistake = Within(name, phase.error());
      } else {
        options.phase = *phase;
      }
      if (mistake) {
        lua_pop(state, 2); // key and value
        return Err(*std::move(mistake));
      }
      lua_pop(state, 1); // value
    }
    return Ok(options);
  }

  //! `Core/Events.h` defines it.
  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "EventSendOptions";
  }
};

} // namespace oxygen::scripting::bindings::bridge
