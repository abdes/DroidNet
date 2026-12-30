//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from App.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/App.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kOxygenApp
  = ConstantNames<&oxygen::scripting::api::kApp> {
      .name = "app",
      .comment = "The application that runs the script.",
    };

inline constexpr auto kAppGetName
  = FunctionNames<For<const oxygen::scripting::api::App &>(&oxygen::scripting::api::GetName)> {
      .name = "name",
      .full_name = "App.name",
      .parameters = { "self" },
      .comment = "What the application is called.",
    };

inline constexpr auto kAppGetVersion
  = FunctionNames<For<const oxygen::scripting::api::App &>(&oxygen::scripting::api::GetVersion)> {
      .name = "version",
      .full_name = "App.version",
      .parameters = { "self" },
      .comment = "The version of the application.",
    };

inline constexpr auto kAppGetTargetFps
  = FunctionNames<For<const oxygen::scripting::api::App &>(&oxygen::scripting::api::GetTargetFps)> {
      .name = "target_fps",
      .full_name = "App.target_fps",
      .parameters = { "self" },
      .comment = "How many frames the engine tries to make in a second. 0 is without a limit.",
    };

inline constexpr auto kAppGetMaxTargetFps
  = FunctionNames<For<const oxygen::scripting::api::App &>(&oxygen::scripting::api::GetMaxTargetFps)> {
      .name = "max_target_fps",
      .full_name = "App.max_target_fps",
      .parameters = { "self" },
      .comment = "The largest number that the target can have.",
    };

inline constexpr auto kAppGetFrameCountLimit
  = FunctionNames<For<const oxygen::scripting::api::App &>(&oxygen::scripting::api::GetFrameCountLimit)> {
      .name = "frame_count_limit",
      .full_name = "App.frame_count_limit",
      .parameters = { "self" },
      .comment = "After how many frames the application ends. 0 is never.",
    };

inline constexpr auto kAppGetAssetLoaderEnabled
  = FunctionNames<For<const oxygen::scripting::api::App &>(&oxygen::scripting::api::GetAssetLoaderEnabled)> {
      .name = "asset_loader_enabled",
      .full_name = "App.asset_loader_enabled",
      .parameters = { "self" },
      .comment = "Whether scripts can load assets.",
    };

inline constexpr auto kAppGetIsRunning
  = FunctionNames<For<const oxygen::scripting::api::App &>(&oxygen::scripting::api::GetIsRunning)> {
      .name = "is_running",
      .full_name = "App.is_running",
      .parameters = { "self" },
      .comment = "Whether the engine runs, and nobody has asked it to stop.",
    };

inline constexpr auto kAppRequestStop
  = FunctionNames<For<const oxygen::scripting::api::App &>(&oxygen::scripting::api::RequestStop)> {
      .name = "request_stop",
      .full_name = "App:request_stop",
      .parameters = { "self" },
      .comment = "Asks the engine to stop. The present frame still comes to its end.",
    };

//! What `App.h` declares.
struct CoreApp {
  static constexpr const char* kPath = "";
  static constexpr auto kMembers = std::tuple {
    Constant<kOxygenApp> {},
    Property<kAppGetName> {},
    Property<kAppGetVersion> {},
    Property<kAppGetTargetFps> {},
    Property<kAppGetMaxTargetFps> {},
    Property<kAppGetFrameCountLimit> {},
    Property<kAppGetAssetLoaderEnabled> {},
    Property<kAppGetIsRunning> {},
    Function<kAppRequestStop> {},
  };
};

} // namespace oxygen::scripting::api
