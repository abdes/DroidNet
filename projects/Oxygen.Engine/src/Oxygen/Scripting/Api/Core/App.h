//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>

#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api {

//! What a script has as `oxygen.app`: the application that runs it.
class App {
public:
  auto operator==(const App&) const -> bool = default;
};

//! The application that runs the script.
inline constexpr App kApp {};

//! What the application is called.
auto GetName(const Asking& now, const App& self) -> std::string;

//! The version of the application.
auto GetVersion(const Asking& now, const App& self) -> std::uint32_t;

//! How many frames the engine tries to make in a second. 0 is without a limit.
auto GetTargetFps(const Asking& now, const App& self) -> std::uint32_t;

//! The largest number that the target can have.
auto GetMaxTargetFps(const Asking& now, const App& self) -> std::uint32_t;

//! After how many frames the application ends. 0 is never.
auto GetFrameCountLimit(const Asking& now, const App& self) -> std::uint32_t;

//! Whether scripts can load assets.
auto GetAssetLoaderEnabled(const Asking& now, const App& self) -> bool;

//! Whether the engine runs, and nobody has asked it to stop.
auto GetIsRunning(const Asking& now, const App& self) -> bool;

//! Asks the engine to stop. The present frame still comes to its end.
auto RequestStop(const Asking& now, const App& self) -> void;

} // namespace oxygen::scripting::api
