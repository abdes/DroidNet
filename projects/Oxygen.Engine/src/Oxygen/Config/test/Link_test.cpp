//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdlib>
#include <filesystem>

#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Config/PlatformConfig.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Config/Workspace.h>

auto main(int /*argc*/, char** /*argv*/) -> int
{
  const auto engine_root = std::filesystem::current_path();
  const auto paths = oxygen::PathFinderConfig::Create()
                       .WithEngineRoot(engine_root)
                       .BuildShared();

  const oxygen::PlatformConfig platform { .headless = true };
  const oxygen::EngineConfig engine {
    .graphics = oxygen::GraphicsConfig { .headless = platform.headless },
  };
  const oxygen::RendererConfig renderer {
    .upload_queue_key = "universal",
  };

  const oxygen::PathFinder finder { paths, engine_root };
  return engine.graphics.headless && renderer.upload_queue_key == "universal"
      && finder.EngineRoot() == engine_root
    ? EXIT_SUCCESS
    : EXIT_FAILURE;
}
