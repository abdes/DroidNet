//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <string>

#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scripting/Api/Core/App.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api {

auto GetName(const Asking& now, const App& /*self*/) -> std::string
{
  return now.Engine().GetEngineConfig().application.name;
}

auto GetVersion(const Asking& now, const App& /*self*/) -> std::uint32_t
{
  return now.Engine().GetEngineConfig().application.version;
}

auto GetTargetFps(const Asking& now, const App& /*self*/) -> std::uint32_t
{
  return now.Engine().GetEngineConfig().target_fps;
}

auto GetMaxTargetFps(const Asking& /*now*/, const App& /*self*/)
  -> std::uint32_t
{
  return EngineConfig::kMaxTargetFps;
}

auto GetFrameCountLimit(const Asking& now, const App& /*self*/) -> std::uint32_t
{
  return now.Engine().GetEngineConfig().frame_count;
}

auto GetAssetLoaderEnabled(const Asking& now, const App& /*self*/) -> bool
{
  return now.Engine().GetEngineConfig().enable_asset_loader;
}

auto GetIsRunning(const Asking& now, const App& /*self*/) -> bool
{
  return now.Engine().IsRunning();
}

auto RequestStop(const Asking& now, const App& /*self*/) -> void
{
  now.Engine().Stop();
}

} // namespace oxygen::scripting::api
