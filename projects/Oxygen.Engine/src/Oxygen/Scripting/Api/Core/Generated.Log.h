//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Log.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Log.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kLogTrace
  = LuauFunctionNames<&oxygen::scripting::api::log::Trace> {
      .name = "trace",
      .full_name = "oxygen.log.trace",
      .type = "(...any) -> ()",
      .comment = "Writes the values to the log, for following each step. Not in a release.",
    };

inline constexpr auto kLogDebug
  = LuauFunctionNames<&oxygen::scripting::api::log::Debug> {
      .name = "debug",
      .full_name = "oxygen.log.debug",
      .type = "(...any) -> ()",
      .comment = "Writes the values to the log, for finding a mistake. Not in a release.",
    };

inline constexpr auto kLogInfo
  = LuauFunctionNames<&oxygen::scripting::api::log::Info> {
      .name = "info",
      .full_name = "oxygen.log.info",
      .type = "(...any) -> ()",
      .comment = "Writes the values to the log, as information.",
    };

inline constexpr auto kLogWarn
  = LuauFunctionNames<&oxygen::scripting::api::log::Warn> {
      .name = "warn",
      .full_name = "oxygen.log.warn",
      .type = "(...any) -> ()",
      .comment = "Writes the values to the log, as a warning.",
    };

inline constexpr auto kLogError
  = LuauFunctionNames<&oxygen::scripting::api::log::Error> {
      .name = "error",
      .full_name = "oxygen.log.error",
      .type = "(...any) -> ()",
      .comment = "Writes the values to the log, as an error. The script goes on.",
    };

//! What `Log.h` declares.
struct CoreLog {
  static constexpr const char* kPath = "log";
  static constexpr auto kMembers = std::tuple {
    LuauFunction<kLogTrace> {},
    LuauFunction<kLogDebug> {},
    LuauFunction<kLogInfo> {},
    LuauFunction<kLogWarn> {},
    LuauFunction<kLogError> {},
  };
};

} // namespace oxygen::scripting::api
