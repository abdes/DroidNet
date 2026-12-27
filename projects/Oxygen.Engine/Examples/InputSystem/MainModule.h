//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <string_view>

#include "DemoShell/DemoShell.h"
#include "DemoShell/Runtime/DemoModuleBase.h"
#include "DemoShell/Runtime/MainViewState.h"
#include "InputSystem/InputDebugPanel.h"
#include <glm/glm.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/SceneStage.h>
#include <Oxygen/Platform/Window.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::vortex {
struct CompositionView;
} // namespace oxygen::vortex

namespace oxygen::examples::ui {
class CameraRigController;
}

namespace oxygen::examples::input_system {

//! Main module for the InputSystem demo.
/*!
  Demonstrates the Oxygen InputSystem with actions, mappings, and triggers:
  Space jumps (Shift+Space jumps higher) on the ground, and rises in the
  swimming mode that `input.swimming` toggles.

  @see DemoShell, DemoModuleBase
*/
class MainModule final : public DemoModuleBase {
  OXYGEN_TYPED(MainModule)

public:
  using Base = DemoModuleBase;

  explicit MainModule(const host::HostContext& host);

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "MainModule";
  }

  [[nodiscard]] auto GetPriority() const noexcept
    -> engine::ModulePriority override
  {
    constexpr engine::ModulePriority kPriority { 500 };
    return kPriority;
  }

  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> engine::ModulePhaseMask override
  {
    return kDemoPhases | engine::MakeModuleMask<core::PhaseId::kGameplay>();
  }

  [[nodiscard]] auto IsCritical() const noexcept -> bool override
  {
    return true; // Critical module
  }

  ~MainModule() override = default;

  OXYGEN_MAKE_NON_COPYABLE(MainModule);
  OXYGEN_MAKE_NON_MOVABLE(MainModule);

  auto OnAttachedImpl(observer_ptr<IAsyncEngine> engine) noexcept
    -> std::unique_ptr<DemoShell> override;
  void OnShutdown() noexcept override;

  auto OnSceneMutation(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;
  auto OnGameplay(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;

protected:
  [[nodiscard]] auto BuildWindowProperties() const
    -> platform::window::Properties override;
  auto InstallInput(engine::InputSystem& input) -> void override;
  auto OnScenePublished(engine::FrameContext& context) -> void override;
  auto BuildViews(engine::FrameContext& context, host::HostViews& views)
    -> void override;

private:
  auto StageInitialScene() -> void;
  auto CreateInput() -> void;
  //! Switches between the ground and the swimming mapping contexts.
  auto SetSwimmingMode(bool swimming) -> void;

  host::ActiveScene active_scene_;
  scene::SceneNode sphere_node_;
  scene::SceneNode main_camera_ {};
  scene::SceneNode sun_light_node_ {};

  // Hosted view
  ViewId main_view_id_ { kInvalidViewId };
  MainViewState main_view_state_;

  // Input actions
  std::shared_ptr<input::Action> shift_action_;
  std::shared_ptr<input::Action> jump_action_;
  std::shared_ptr<input::Action> jump_higher_action_;
  std::shared_ptr<input::Action> swim_up_action_;

  // Mapping contexts
  std::shared_ptr<input::InputMappingContext> modifier_keys_ctx_;
  std::shared_ptr<input::InputMappingContext> ground_movement_ctx_;
  std::shared_ptr<input::InputMappingContext> swimming_ctx_;

  // NOLINTBEGIN(*-magic-numbers)
  // Simple physics (Z is up in Oxygen)
  glm::vec3 sphere_base_pos_ { 0.0F, -5.0F, 0.0F }; // Forward along -Y
  bool sphere_in_air_ { false };
  float sphere_vel_z_ { 0.0F };
  float gravity_ { -9.81F };
  float jump_impulse_ { 4.5F };
  float jump_higher_impulse_ { 7.0F };

  // Demo mode
  bool swimming_mode_ { false };
  float swim_up_speed_ { 2.5F };
  bool pending_ground_reset_ { false };
  // NOLINTEND(*-magic-numbers)

  std::shared_ptr<InputDebugPanel> input_debug_panel_;
};

} // namespace oxygen::examples::input_system
