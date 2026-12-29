//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdlib>
#include <utility>

#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/BackendModule.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/RunHost.h>
#include <Oxygen/ImGui/ImGuiModule.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

using oxygen::AsyncEngine;
using oxygen::PathFinder;
using oxygen::PathFinderConfig;
using oxygen::host::HostConfig;
using oxygen::host::HostContext;
using oxygen::host::RunHost;

class WindowlessHostTest : public oxygen::testing::TempDirTest { };

//! A program without a window has the graphics card all the same, and no debug
//! UI.
NOLINT_TEST_F(WindowlessHostTest, AProgramWithoutAWindowUsesTheGraphicsCard)
{
  auto config = HostConfig {};
  config.platform.headless = true;
  config.backend = oxygen::graphics::BackendType::kDirect3D12;
  config.engine.application.name = "Harbour";
  config.engine.frame_count = 3U;
  const auto path_finder = PathFinder {
    PathFinderConfig::Create()
      .WithUserDataFolder(TempDir())
      .WithWorkspace(PathFinderConfig::DefaultWorkspace("Harbour"))
      .BuildShared(),
    TempDir(),
  };
  auto has_graphics = false;
  auto has_debug_ui = true;

  const auto exit_code = RunHost(path_finder, std::move(config),
    [&](AsyncEngine& engine, const HostContext& host) -> void {
      const auto graphics = host.gfx_weak.lock();
      has_graphics = graphics && graphics->IsRunning();
      has_debug_ui = engine.GetModule<oxygen::imgui::ImGuiModule>().has_value();
    });

  EXPECT_EQ(exit_code, EXIT_SUCCESS);
  EXPECT_TRUE(has_graphics);
  EXPECT_FALSE(has_debug_ui);
}

} // namespace
