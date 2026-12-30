//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <functional>
#include <memory>

#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/api_export.h>

namespace oxygen {
class AsyncEngine;
namespace engine {
  class EngineModule;
} // namespace engine
} // namespace oxygen

namespace oxygen::host {

//! Registers the application's modules once the engine runs.
using RegisterModules = std::function<void(AsyncEngine&, HostContext&)>;

//! Runs the platform, graphics and engine until the engine stops.
/*!
 `path_finder` says where the files of the program are. It must have a
 workspace: the program names it before anything runs.

 In order: creates the platform and loads the graphics backend; creates the
 command queues and the engine; activates and runs platform, graphics and
 engine; registers the input system, then the ImGui module unless headless,
 then the application's modules; stops the engine when the last window
 closes; tears everything down in reverse order.

 `config.lifetime` lets another thread end the program, and tells when it has
 started and when it ends. A program that is stopped while it starts registers
 nothing more, and ends with `EXIT_SUCCESS`.

 Exceptions, including those thrown by `register_modules`, are logged and
 turned into `EXIT_FAILURE`.

 \return the process exit code.
*/
OXGN_HOST_NDAPI auto RunHost(PathFinder path_finder, HostConfig config,
  const RegisterModules& register_modules) -> int;

//! Registers a module the application cannot run without.
/*!
 \throws std::runtime_error when the engine rejects the module.
*/
OXGN_HOST_API auto RegisterRequiredModule(
  AsyncEngine& engine, std::unique_ptr<engine::EngineModule> module) -> void;

} // namespace oxygen::host
