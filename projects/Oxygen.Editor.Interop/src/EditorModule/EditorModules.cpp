//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "pch.h"

#include <memory>
#include <utility>

#include <Oxygen/EditorInterface/Api.h>
#include <Oxygen/SceneSync/SceneObserverSyncModule.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>

#include <EditorModule/EditorModule.h>
#include <EditorModule/EditorModules.h>
#include <EditorModule/SurfaceRegistry.h>

namespace oxygen::interop::module {

  namespace {

    // The editor shows what the runtime renders, and its viewports use the
    // shadow debug views and GPU diagnostics: it takes every capability.
    constexpr auto kRendererCapabilities
      = vortex::RendererCapabilityFamily::kAll;

  } // namespace

  auto MakeEditorModules(std::shared_ptr<SurfaceRegistry> registry)
    -> oxygen::engine::interop::RegisterModules
  {
    return [registry = std::move(registry)](
             const oxygen::engine::interop::ModuleSetup& setup) -> void {
      setup.add(std::make_unique<scenesync::SceneObserverSyncModule>(
        engine::kSceneObserverSyncModulePriority));
      LOG_F(INFO, "The editor's renderer has the capabilities: {}",
        vortex::to_string(kRendererCapabilities));
      setup.add(std::make_unique<vortex::Renderer>(
        setup.graphics, setup.renderer, kRendererCapabilities));
      setup.add(std::make_unique<EditorModule>(registry));
    };
  }

} // namespace oxygen::interop::module
