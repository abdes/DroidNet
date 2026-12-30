//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <limits>
#include <string>
#include <string_view>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/OxCo/Co.h>

namespace oxygen {
class IAsyncEngine;
namespace console {
  class Console;
} // namespace console
namespace commands {
  class CommandRegistry;
} // namespace commands
} // namespace oxygen

namespace oxygen::engine {

struct FrameSnapshot;

//! Strong type for module execution priority (lower values = higher priority)
using ModulePriority = NamedType<std::uint32_t, struct ModulePriorityTag>;

constexpr ModulePriority kModulePriorityLowest { // Executes last
  (std::numeric_limits<std::uint32_t>::max)()
};

constexpr ModulePriority kModulePriorityHighest { // Executes first
  0U
};

// Reserved priorities for core engine modules. These values are publicly
// visible and enforced at registration time.
constexpr ModulePriority kRendererModulePriority { kModulePriorityLowest };
constexpr ModulePriority kImGuiModulePriority { 1000U };
// Scripting should run early so gameplay modules observe script state.
constexpr ModulePriority kScriptingModulePriority { 1U };
// Physics has its turn after all others in the phases that it shares.
constexpr ModulePriority kPhysicsModulePriority {
  (std::numeric_limits<std::uint32_t>::max)() - 2U
};
// Runtime motion producers freeze current authoritative deformation/material
// motion state late in ordered phases, immediately ahead of the renderer.
// The module must not rely on ordered execution in kSceneMutation because that
// phase is barriered concurrency.
constexpr ModulePriority kRuntimeMotionProducerModulePriority {
  (std::numeric_limits<std::uint32_t>::max)() - 3U
};
// Scene observer sync should run near the end, after mutators, but before
// renderer.
constexpr ModulePriority kSceneObserverSyncModulePriority {
  (std::numeric_limits<std::uint32_t>::max)() - 1U
};

// Alias the canonical PhaseMask from the phase registry for semantic clarity.
using ModulePhaseMask = core::PhaseMask;

// Constexpr helper to produce a ModulePhaseMask from a list of PhaseId
// values. Usage: `MakeModuleMask<PhaseId::kInput, PhaseId::kGameplay>()`.
template <core::PhaseId... Ids>
consteval auto MakeModuleMask() -> ModulePhaseMask
{
  return ((MakePhaseMask(Ids)) | ...);
}

// Module-facing interface. Module authors implement this interface and
// override only the phase handlers they need. Default implementations are
// no-ops. Lifecycle methods are present so modules can perform init/shutdown.
class EngineModule : public virtual Object {
public:
  EngineModule() = default;
  ~EngineModule() override = default;

  OXYGEN_MAKE_NON_COPYABLE(EngineModule)
  OXYGEN_MAKE_NON_MOVABLE(EngineModule)

  // Metadata
  [[nodiscard]] virtual auto GetName() const noexcept -> std::string_view = 0;
  [[nodiscard]] virtual auto GetPriority() const noexcept -> ModulePriority = 0;
  [[nodiscard]] virtual auto GetSupportedPhases() const noexcept
    -> ModulePhaseMask = 0;
  [[nodiscard]] virtual auto IsCritical() const noexcept -> bool
  {
    return false;
  }

  // Lifecycle management

  //! Called when a module is attached to the engine.
  /*!
   @return True if the module initialization after being attached to the
   engine was successful, false otherwise. When false is returned, the
   module will be unregistered and will no longer be used.
  */
  virtual auto OnAttached(observer_ptr<IAsyncEngine> /*engine*/) noexcept
    -> bool
  {
    return true;
  }

  //! Called when a module is being unregistered from the engine. Provides a
  //! hook for the module to perform cleanup.
  /*!
   This lifecycle hook is not allowed to fail. The module will be removed no
   matter what.
  */
  virtual auto OnShutdown() noexcept -> void { }

  virtual auto OnUnload() noexcept -> void { }

  //! True when the module keeps running `kGameplay` while the engine is
  //! paused.
  /*!
   A module that ticks when paused sees a zero game delta and the real
   physical delta, and owns the consequences: pause menus and audio are the
   intended users. `kFixedSimulation` never runs while paused.
  */
  [[nodiscard]] virtual auto TicksWhenPaused() const noexcept -> bool
  {
    return false;
  }

  //! Called when a play session begins, in priority order, before any
  //! module instantiates session content.
  /*!
   @return False aborts the session: modules that already began get
   `OnSessionEnd` in reverse order.
  */
  virtual auto OnSessionBegin(observer_ptr<IAsyncEngine> /*engine*/) noexcept
    -> bool
  {
    return true;
  }

  //! Called when a play session ends, in reverse priority order. The module
  //! releases everything it created or changed during the session.
  /*!
   The frame's scene is still alive and published. This hook is not allowed
   to fail. Process exit does not run it; `OnShutdown` covers that.
  */
  virtual auto OnSessionEnd(observer_ptr<IAsyncEngine> /*engine*/) noexcept
    -> void
  {
  }

  //! Called once when the module is attached so it can register console
  //! commands/CVars using its own namespace (for example `rndr.*`).
  virtual auto RegisterConsoleBindings(
    observer_ptr<console::Console> /*console*/) noexcept -> void
  {
  }

  //! Called once when the module is attached so it can register the commands
  //! it owns, in its own namespace.
  virtual auto RegisterCommands(
    observer_ptr<commands::CommandRegistry> /*commands*/) noexcept -> void
  {
  }

  //! Called at a deterministic engine sync point to apply module-owned CVar
  //! values to runtime state.
  virtual auto ApplyConsoleCVars(
    observer_ptr<const console::Console> /*console*/) noexcept -> void
  {
  }

  // === Module-facing phase handlers ===
  // Expose handlers for all phases except the explicitly engine-only ones:
  // kNetworkReconciliation, kRandomSeedManagement, kPresent, kBudgetAdapt.

  // Ordered phases
  virtual auto OnFrameStart(observer_ptr<FrameContext> /*context*/) -> void { }
  virtual auto OnFrameEnd(observer_ptr<FrameContext> /*context*/) -> void { }

  // Synchronous snapshot phase (modules participate; engine publishes last)
  // Must not spawn threads or coroutines; runs on the main thread.
  virtual auto OnSnapshot(observer_ptr<FrameContext> /*context*/) -> void { }

  virtual auto OnInput(observer_ptr<FrameContext> /*context*/) -> co::Co<>
  {
    co_return;
  }
  virtual auto OnNetworkReconciliation(observer_ptr<FrameContext> /*context*/)
    -> co::Co<>
  {
    co_return;
  }
  virtual auto OnFixedSimulation(observer_ptr<FrameContext> /*context*/)
    -> co::Co<>
  {
    co_return;
  }
  virtual auto OnFixedSceneMutation(observer_ptr<FrameContext> /*context*/)
    -> co::Co<>
  {
    co_return;
  }
  virtual auto OnPhysicsStep(observer_ptr<FrameContext> /*context*/) -> co::Co<>
  {
    co_return;
  }
  virtual auto OnGameplay(observer_ptr<FrameContext> /*context*/) -> co::Co<>
  {
    co_return;
  }
  virtual auto OnSceneMutation(observer_ptr<FrameContext> /*context*/)
    -> co::Co<>
  {
    co_return;
  }
  virtual auto OnTransformPropagation(observer_ptr<FrameContext> /*context*/)
    -> co::Co<>
  {
    co_return;
  }
  virtual auto OnPublishViews(observer_ptr<FrameContext> /*context*/)
    -> co::Co<>
  {
    co_return;
  }

  virtual auto OnPostParallel(observer_ptr<FrameContext> /*context*/)
    -> co::Co<>
  {
    co_return;
  }

  virtual auto OnGuiUpdate(observer_ptr<FrameContext> /*context*/) -> co::Co<>
  {
    co_return;
  }

  virtual auto OnFrameGraph(observer_ptr<FrameContext> /*context*/) -> co::Co<>
  {
    co_return;
  }
  // Pre-render: prepare frame-level and view-level render data (no command
  // recording). Runs in the new `kPreRender` phase.
  virtual auto OnPreRender(observer_ptr<FrameContext> /*context*/) -> co::Co<>
  {
    co_return;
  }

  // Render: record command lists and perform per-view render work. Runs in
  // the new `kRender` phase.
  virtual auto OnRender(observer_ptr<FrameContext> /*context*/) -> co::Co<>
  {
    co_return;
  }

  virtual auto OnCompositing(observer_ptr<FrameContext> /*context*/) -> co::Co<>
  {
    co_return;
  }

  // Parallel phase (snapshot-based)
  // Parallel phase (snapshot-based): modules receive a read-only
  // `FrameSnapshot` (a view over the authoritative GameState). Handlers
  // must not mutate GameState or EngineState directly; any per-job outputs
  // must be written into module-owned staging buffers (FrameState) and
  // integrated later during the ordered PostParallel phase.
  virtual auto OnParallelTasks(const UnifiedSnapshot& /*snapshot*/) -> co::Co<>
  {
    co_return;
  }

  virtual auto OnAsyncPoll(observer_ptr<FrameContext> /*context*/) -> co::Co<>
  {
    co_return;
  }

  virtual auto OnDetachedService(observer_ptr<FrameContext> /*context*/)
    -> co::Co<>
  {
    co_return;
  }

protected:
  //! Report an error with this module's name automatically set as the source
  //! key
  /*!
   This helper ensures that modules always report errors with proper
   attribution. All modules should use this method instead of calling
   FrameContext::ReportError directly.

   @param context The frame context to report the error to
   @param message The error message to report
   */
  auto ReportError(
    observer_ptr<FrameContext> context, std::string_view message) const -> void
  {
    context->ReportError(
      GetTypeId(), std::string { message }, std::string { GetName() });
  }

  //! Report a content failure without requesting removal of this module.
  auto ReportContentError(
    observer_ptr<FrameContext> context, std::string_view message) const -> void
  {
    context->ReportError(GetTypeId(), std::string { message },
      std::string { GetName() }, FrameErrorKind::kContentFailure);
  }
};

} // namespace oxygen::engine
