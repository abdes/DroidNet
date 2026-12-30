//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>

#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/EditorInterface/EditorEngineConfig.h>
#include <Oxygen/EditorInterface/EngineContext.h>
#include <Oxygen/EditorInterface/api_export.h>

namespace oxygen {
class Graphics;
namespace engine {
  class EngineModule;
} // namespace engine
namespace graphics {
  class Surface;
} // namespace graphics
} // namespace oxygen

namespace oxygen::engine::interop {

struct LoggingConfig {
  // Log verbosity must be between Verbosity_OFF (-9) and Verbosity_MAX (+9)
  int verbosity { -9 }; // Verbosity_OFF
  // Whether to use colored logs
  bool is_colored { false };
  // Comma-separated list of vmodule patterns to set per-file verbosity levels.
  // Can be `nullptr`, in which case no vmodule overrides are applied.
  const char* vmodules { nullptr };
};

//! What a program needs to add its modules to the engine.
struct ModuleSetup {
  std::weak_ptr<Graphics> graphics;
  //! The renderer configuration of the program, with the queue for uploads
  //! filled in when the program has named none.
  RendererConfig renderer;
  //! Adds a module that the program cannot run without. Throws when the engine
  //! refuses it.
  std::function<void(std::unique_ptr<EngineModule>)> add;
};

//! Adds the modules of the program. The input system is there already.
using RegisterModules = std::function<void(const ModuleSetup&)>;

OXGN_EI_API auto ConfigureLogging(const LoggingConfig& config) -> bool;
OXGN_EI_API auto LogInfoMessage(const char* message) -> void;

//! Prepares a run of the engine. Nothing is started or checked.
OXGN_EI_NDAPI auto CreateEngine(EditorEngineConfig config)
  -> std::unique_ptr<EngineContext>;

//! Runs the engine on this thread, and returns when it has ended. Everything is
//! released by then.
/*!
 A context runs once. `register_modules` and `on_started` are called on this
 thread, when their time has come. `on_started` must not throw. It is not called
 when the engine was stopped before its start was over, which is no failure.

 \throws std::runtime_error with the reason when the engine could not start, or
 has ended with a failure.
*/
OXGN_EI_API auto RunEngine(const std::shared_ptr<EngineContext>& ctx,
  const RegisterModules& register_modules,
  const std::function<void()>& on_started) -> void;

//! Ends the run, from any thread and at any time: before, during and after it,
//! and as often as one likes. Does nothing without a context.
OXGN_EI_API auto StopEngine(const std::shared_ptr<EngineContext>& ctx) -> void;

//! Limits the frames per second of the running engine; 0 is no limit. The
//! engine takes the value at its next frame, and at most its maximum.
OXGN_EI_API auto SetTargetFps(
  const std::shared_ptr<EngineContext>& ctx, uint32_t fps) -> void;

//! Turns graphics vsync on or off for every presented surface of the running
//! engine, which takes the value at its next frame.
OXGN_EI_API auto SetVSyncEnabled(
  const std::shared_ptr<EngineContext>& ctx, bool enabled) -> void;

//! Returns a copy of the configuration that the running engine has now, or of
//! the one that it will be started with.
OXGN_EI_NDAPI auto GetEngineConfig(const std::shared_ptr<EngineContext>& ctx)
  -> EngineConfig;

//! Creates a surface that another program can show, and gives its swap chain.
//! Returns null when the engine does not run.
OXGN_EI_NDAPI auto CreateCompositionSurface(
  const std::shared_ptr<EngineContext>& ctx, void** swap_chain_out)
  -> std::shared_ptr<graphics::Surface>;

OXGN_EI_API auto RequestCompositionSurfaceResize(
  const std::shared_ptr<graphics::Surface>& surface, uint32_t width,
  uint32_t height) -> void;

} // namespace oxygen::engine::interop
