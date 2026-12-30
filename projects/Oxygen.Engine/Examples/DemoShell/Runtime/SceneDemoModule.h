//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "DemoShell/DemoShell.h"
#include "DemoShell/Runtime/ContentMountApplier.h"
#include "DemoShell/Runtime/DemoModuleBase.h"
#include "DemoShell/Runtime/MainViewState.h"
#include "DemoShell/UI/ContentVm.h"
#include <glm/vec3.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ContentMounts.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Data/CookedSource.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/SceneStage.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Window.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen {
class IAsyncEngine;
namespace engine {
  class FrameContext;
}
namespace data {
  class SceneAsset;
}
namespace physics {
  class CookedScenePhysics;
}
} // namespace oxygen

namespace oxygen::examples {
class SceneLoaderService;
class SkyboxService;
} // namespace oxygen::examples

namespace oxygen::examples {

//! What is loaded or proven at startup, from the command line.
struct SceneDemoOptions {
  //! A pak to play from. The settings remember it in place of all sources that
  //! they name. Without it, the content is what the settings name.
  std::filesystem::path pak;
  //! Whether a person can mount and import content, in the Content Loader.
  bool has_content_loader { true };
  //! A cooked scene to load: name, virtual path, stem or key.
  std::string scene_name;
  //! A cubemap the startup scene's environment uses.
  std::string skybox_path;
  bool preview_sun_enabled { false };
  std::optional<int> environment_profile;
  //! Disables then re-enables the static sky light at these frames.
  bool sky_light_lifecycle_proof_enabled { false };
  std::uint32_t sky_light_lifecycle_disable_frame { 0U };
  std::uint32_t sky_light_lifecycle_enable_frame { 0U };
};

//! Plays a cooked scene: mounts its content, loads it, starts its physics and
//! its input, and shows it through its active camera.
/*!
 The scene is the one of the options, or what a person chooses in the Content
 Loader. A program adds what it is about, and says with `MainViewArea` where in
 the window the scene is shown.
*/
class SceneDemoModule : public DemoModuleBase {
  OXYGEN_TYPED(SceneDemoModule)
public:
  using Base = DemoModuleBase;

  SceneDemoModule(const host::HostContext& host, SceneDemoOptions options);

  [[nodiscard]] auto GetPriority() const noexcept
    -> oxygen::engine::ModulePriority override
  {
    constexpr oxygen::engine::ModulePriority kPriority { 500 };
    return kPriority;
  }

  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> oxygen::engine::ModulePhaseMask override
  {
    return kDemoPhases;
  }

  ~SceneDemoModule() override;

  OXYGEN_MAKE_NON_COPYABLE(SceneDemoModule);
  OXYGEN_MAKE_NON_MOVABLE(SceneDemoModule);

  auto OnAttachedImpl(
    oxygen::observer_ptr<oxygen::IAsyncEngine> engine) noexcept
    -> std::unique_ptr<DemoShell> override;
  void OnShutdown() noexcept override;

  auto OnFrameStart(observer_ptr<oxygen::engine::FrameContext> context)
    -> void override;
  auto OnSceneMutation(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;

protected:
  [[nodiscard]] auto BuildWindowProperties() const
    -> platform::window::Properties override;
  //! Where the scene is shown. An unset one covers the window.
  [[nodiscard]] virtual auto MainViewArea() -> ViewPort { return {}; }
  auto OnScenePublished(engine::FrameContext& context) -> void override;
  auto BuildViews(engine::FrameContext& context, host::HostViews& views)
    -> void override;

  [[nodiscard]] auto MainViewId() const -> ViewId { return main_view_id_; }
  [[nodiscard]] auto StartupOptions() const -> const SceneDemoOptions&
  {
    return startup_;
  }
  //! The scene that is shown; none for the empty one of the start.
  [[nodiscard]] auto CurrentSceneKey() const
    -> const std::optional<data::AssetKey>&
  {
    return current_scene_key_;
  }
  [[nodiscard]] auto CurrentSceneAsset() const
    -> const std::shared_ptr<data::SceneAsset>&
  {
    return active_scene_asset_pin_;
  }
  //! The scene that is being loaded.
  [[nodiscard]] auto LoadingSceneKey() const
    -> const std::optional<data::AssetKey>&
  {
    return active_scene_load_key_;
  }

private:
  //! Applies the content panel's latest mount list once no scene loads.
  auto ApplyPendingMounts() -> co::Co<>;
  //! Mounts the generations model imports published, in order.
  auto MountPendingGenerations() -> void;
  auto ReleaseCurrentSceneAsset(const char* reason) -> void;

  auto ResetMainViewState(observer_ptr<engine::FrameContext> context = nullptr)
    -> void;
  auto ClearSceneRuntime(observer_ptr<engine::FrameContext> context = nullptr)
    -> void;
  auto StageFallbackScene() -> void;
  auto ReplaceWithFallbackScene(observer_ptr<engine::FrameContext> context)
    -> void;
  auto StartStagedPhysics(observer_ptr<engine::FrameContext> context) -> void;

  auto ApplySkyLightLifecycleProofToggle(
    oxygen::scene::Scene& scene, frame::SequenceNumber frame) -> void;

  struct SceneLoadRequest {
    data::AssetKey key;
    data::CookedSourceKind source_kind { data::CookedSourceKind::kLooseCooked };
    std::filesystem::path source_path;
    std::string scene_name;
  };
  struct StagedPhysics {
    std::vector<scene::SceneNode> nodes;
    std::shared_ptr<const physics::CookedScenePhysics> physics;
  };

  SceneDemoOptions startup_;

  // Scene and rendering.
  ViewId main_view_id_ { kInvalidViewId };
  scene::SceneNode main_camera_;
  std::optional<data::AssetKey> current_scene_key_;
  std::shared_ptr<data::SceneAsset> active_scene_asset_pin_;
  std::optional<data::AssetKey> active_scene_load_key_;
  host::ActiveScene active_scene_;
  MainViewState main_view_state_;

  std::shared_ptr<oxygen::examples::SceneLoaderService> scene_loader_;
  bool scene_load_cancel_requested_ { false };
  //! The physics of the staged scene, which starts when it is published.
  std::optional<StagedPhysics> staged_physics_;

  // Content and scene state
  std::optional<data::AssetKey> last_released_scene_key_;
  Extent<uint32_t> last_viewport_;

  // Content panel requests, applied in OnSceneMutation.
  //! The mount list to apply, lowest precedence first; the latest wins.
  std::optional<std::vector<content::ContentMount>> pending_mounts_;
  std::deque<runtime::GenerationPublication> pending_generations_;
  std::optional<SceneLoadRequest> pending_scene_load_;
  std::optional<std::string> startup_scene_name_;
  bool startup_sky_light_lifecycle_disable_applied_ { false };
  bool startup_sky_light_lifecycle_enable_applied_ { false };
  bool startup_scene_load_requested_ { false };
  bool startup_scene_missing_logged_ { false };
  //! The examples' cooked root, added to the mount list for a startup scene
  //! that no mounted source holds.
  std::filesystem::path startup_cooked_root_;
  bool startup_cooked_root_added_ { false };
  bool pending_scene_clear_ { false };
  bool loaded_scene_active_ { false };
};

} // namespace oxygen::examples
