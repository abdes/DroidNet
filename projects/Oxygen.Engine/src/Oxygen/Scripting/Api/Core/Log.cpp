//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <fmt/format.h>
#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scripting/Api/Core/Log.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>

namespace oxygen::scripting::api::log {

namespace {

  constexpr std::string_view kConsoleCommand = "__oxgn_lua_log";

  enum class Level : std::uint8_t {
    kTrace,
    kDebug,
    kInfo,
    kWarn,
    kError,
  };

  auto NameOf(const Level level) -> std::string_view
  {
    switch (level) {
    case Level::kTrace:
      return "trace";
    case Level::kDebug:
      return "debug";
    case Level::kInfo:
      return "info";
    case Level::kWarn:
      return "warn";
    case Level::kError:
      return "error";
    }
    return "info";
  }

  //! All arguments as `tostring` has them, with a space between.
  auto JoinArguments(lua_State* state) -> std::string
  {
    const int count = lua_gettop(state);
    lua_getglobal(state, "tostring");
    if (lua_isfunction(state, -1) == 0) {
      luaL_error(state, "global tostring must be a function");
    }
    auto text = std::string {};
    for (int argument = 1; argument <= count; ++argument) {
      text += argument > 1 ? " " : "";
      lua_pushvalue(state, -1);
      lua_pushvalue(state, argument);
      if (lua_pcall(state, 1, 1, 0) == LUA_OK) {
        auto length = std::size_t { 0 };
        const auto* const part = lua_tolstring(state, -1, &length);
        text += part != nullptr ? std::string_view(part, length)
                                : std::string_view {};
      } else {
        text += "<tostring error>";
      }
      lua_pop(state, 1); // the result, or the error
    }
    lua_pop(state, 1); // tostring
    return text;
  }

  auto WriteToEngineLog(const Level level, const std::string_view text) -> void
  {
    switch (level) {
    case Level::kTrace:
      DLOG_F(3, "[lua.{}] {}", NameOf(level), text);
      break;
    case Level::kDebug:
      DLOG_F(2, "[lua.{}] {}", NameOf(level), text);
      break;
    case Level::kInfo:
      // Script output, so it reaches release builds and log listeners.
      LOG_F(INFO, "[lua.{}] {}", NameOf(level), text);
      break;
    case Level::kWarn:
      LOG_F(WARNING, "[lua.{}] {}", NameOf(level), text);
      break;
    case Level::kError:
      LOG_F(ERROR, "[lua.{}] {}", NameOf(level), text);
      break;
    }
  }

  auto RegisterConsoleCommand(commands::CommandRegistry& registry) -> void
  {
    if (registry.Find(kConsoleCommand) != nullptr) {
      return;
    }
    static_cast<void>(registry.Register(commands::CommandDefinition {
      .name = std::string(kConsoleCommand),
      .label = "Script Log",
      .help = "Internal sink that echoes oxygen.log output to the console",
      .params = {
        commands::CommandParam {
          .name = "level",
          .type = commands::ParamType::kString,
          .required = true,
        },
        commands::CommandParam {
          .name = "message",
          .type = commands::ParamType::kString,
          .required = true,
          .rest_of_line = true,
        },
      },
      .handler = [](const commands::CommandArgs& args,
                   const commands::CommandContext&) -> commands::CommandResult {
        return commands::CommandResult::Success("[lua."
          + args.GetString("level") + "] " + args.GetString("message"));
      },
    }));
  }

  auto WriteToConsole(IAsyncEngine& engine, const Level level,
    const std::string_view text) -> void
  {
    RegisterConsoleCommand(engine.GetCommands());
    auto quoted = std::string {};
    quoted.reserve(text.size());
    for (const char letter : text) {
      if (letter == '\\' || letter == '"') {
        quoted.push_back('\\');
      }
      quoted.push_back(letter);
    }
    static_cast<void>(engine.GetConsole().Execute(
      fmt::format("{} {} \"{}\"", kConsoleCommand, NameOf(level), quoted),
      { .source = commands::CommandSource::kAutomation }));
  }

  //! What the log leaves out is not worth the text, nor a console command.
  auto IsWritten(const Level level) -> bool
  {
    if (level != Level::kTrace && level != Level::kDebug) {
      return true;
    }
    // The same question as `DLOG_F` asks.
    const auto verbosity = level == Level::kTrace ? 3 : 2;
    return LOGURU_DEBUG_LOGGING != 0
      && loguru::check_module_fast(LOGURU_GET_TU_CACHE(), verbosity, __FILE__);
  }

  auto Write(lua_State* state, const Level level) -> int
  {
    if (!IsWritten(level)) {
      return 0;
    }
    const auto text = JoinArguments(state);
    WriteToEngineLog(level, text);
    if (const auto engine = bindings::GetActiveEngine(state)) {
      WriteToConsole(*engine, level, text);
    }
    return 0;
  }

} // namespace

auto Trace(lua_State* state) -> int { return Write(state, Level::kTrace); }

auto Debug(lua_State* state) -> int { return Write(state, Level::kDebug); }

auto Info(lua_State* state) -> int { return Write(state, Level::kInfo); }

auto Warn(lua_State* state) -> int { return Write(state, Level::kWarn); }

auto Error(lua_State* state) -> int { return Write(state, Level::kError); }

} // namespace oxygen::scripting::api::log
