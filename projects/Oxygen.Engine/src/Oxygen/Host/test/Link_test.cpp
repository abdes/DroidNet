//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdlib>
#include <memory>

#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Host/GpuWorkOverlay.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/HostModule.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/Host/HostWindow.h>
#include <Oxygen/Host/RunHost.h>
#include <Oxygen/Host/RuntimeCli.h>
#include <Oxygen/Host/SceneStage.h>
#include <Oxygen/Host/ViewPublisher.h>

auto main(int /*argc*/, char** /*argv*/) -> int
{
  const oxygen::host::SceneStage stage;
  const oxygen::host::HostViews views;
  const oxygen::host::GpuWorkOverlay overlay;
  const std::unique_ptr<oxygen::host::HostWindow> window;
  const std::unique_ptr<oxygen::host::ViewPublisher> publisher;
  const oxygen::host::RegisterModules no_modules;
  auto config = oxygen::host::HostConfig {};
  const auto cli = oxygen::host::RuntimeCliState { .resolution = "640x480" };
  oxygen::host::ApplyRuntimeCli(cli,
    oxygen::host::MakePathFinder(cli, oxygen::PathFinderConfig {}), config);

  const auto has_types
    = oxygen::host::HostModule::ClassTypeId() != oxygen::kInvalidTypeId;
  return stage.TryGetScene() == nullptr && !views.main && !overlay.Position()
      && !window && !publisher && !no_modules && config.window.resolution
      && has_types
    ? EXIT_SUCCESS
    : EXIT_FAILURE;
}
