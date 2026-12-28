//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Host/HostModule.h>
#include <Oxygen/Player/IPlayerListener.h>
#include <Oxygen/Player/LaunchFile.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsService.h>

namespace oxygen::physics {
class PhysicsModule;
} // namespace oxygen::physics

namespace oxygen::player {

class PlaySession;

//! The player, as the engine sees it: a game module.
/*!
 It plays the content of its launch file, one session at a time. The first
 session begins when the module is attached.

 The window shows the scene through its active camera, in each frame anew, or
 says why there is nothing to see. The listener is told the same.
*/
class PlayerModule final : public host::HostModule {
  OXYGEN_TYPED(PlayerModule)

public:
  //! `host` must outlive the module.
  PlayerModule(const host::HostContext& host, LaunchFile launch_file,
    std::string window_title, std::shared_ptr<IPlayerListener> listener);
  ~PlayerModule() override;

  OXYGEN_MAKE_NON_COPYABLE(PlayerModule)
  OXYGEN_MAKE_NON_MOVABLE(PlayerModule)

  //! Reads the launch file again, and plays its content in a new session.
  /*!
   @param scene The virtual path of the scene to play; that of the launch file
   when it is empty.
   @return The session, which begins with the next frame, or why there is none:
   another one has not ended, or the launch file is wrong.
  */
  [[nodiscard]] auto Play(const std::string& scene = {})
    -> Result<std::shared_ptr<PlaySession>, std::string>;

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "PlayerModule";
  }
  [[nodiscard]] auto GetPriority() const noexcept
    -> engine::ModulePriority override
  {
    return engine::ModulePriority { kPriority };
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> engine::ModulePhaseMask override
  {
    return kHostPhases;
  }
  [[nodiscard]] auto IsCritical() const noexcept -> bool override
  {
    return true;
  }

  auto OnShutdown() noexcept -> void override;
  auto OnSessionBegin(observer_ptr<IAsyncEngine> engine) noexcept
    -> bool override;
  auto OnSessionEnd(observer_ptr<IAsyncEngine> engine) noexcept
    -> void override;
  auto RegisterCommands(
    observer_ptr<commands::CommandRegistry> registry) noexcept -> void override;

  auto OnFrameStart(observer_ptr<engine::FrameContext> context)
    -> void override;
  auto OnGuiUpdate(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;

protected:
  auto OnHostAttached(observer_ptr<IAsyncEngine> engine) -> bool override;
  [[nodiscard]] auto BuildWindowProperties() const
    -> platform::window::Properties override;
  auto BuildViews(engine::FrameContext& context, host::HostViews& views)
    -> void override;
  [[nodiscard]] auto RetainInactiveView(ViewId view_id) const noexcept
    -> bool override;

private:
  //! Before the renderer, after input and scripting.
  static constexpr std::uint32_t kPriority = 500U;
  static constexpr vortex::CompositionView::ViewStateHandle kMainViewState {
    1U,
  };

  //! Ends a session that the engine will not begin: it was stopped before, or
  //! a module has refused it.
  auto EndWithdrawnSession() -> void;
  //! Shows the scene of a session once it plays, or ends the session when it
  //! has failed.
  auto UpdateSession() -> void;
  //! Takes the scene of a session that has ended off the stage.
  auto ClearStage() -> void;
  auto ReportPause() -> void;
  auto ReportGpuWork() -> void;
  auto NotifyDiscontinuity(vortex::ViewDiscontinuity reason) -> void;
  //! What the window says while there is no picture; empty when there is one.
  [[nodiscard]] auto Status() const -> std::string;

  LaunchFile launch_file_;
  std::string window_title_;
  //! Shared with the scripts that are still being compiled.
  std::shared_ptr<IPlayerListener> listener_;

  //! The last session, also after its end. Null before the first one. Shared
  //! with whoever waits for its outcome.
  std::shared_ptr<PlaySession> session_;
  //! What is wrong with the launch file; empty when the last "play" could read
  //! it.
  std::string launch_problem_;

  ViewId main_view_id_ { kInvalidViewId };
  scene::SceneNode last_camera_;

  observer_ptr<physics::PhysicsModule> physics_;
  observer_ptr<scripting::ScriptingModule> scripting_;
  scripting::ScriptDiagnosticHandlerId diagnostic_handler_ {};

  bool reported_pause_ { false };
  //! Makes the renderer measure, while the listener wants it.
  vortex::GpuTimelineLease gpu_work_lease_;
  std::uint64_t reported_gpu_work_ { 0U };
};

} // namespace oxygen::player
