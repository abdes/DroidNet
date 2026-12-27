//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Content/InputContextHydration.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::data {
class SceneAsset;
} // namespace oxygen::data

namespace oxygen::scripting {
class IScriptCompilationService;
class IScriptSourceResolver;
} // namespace oxygen::scripting

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::physics {
class CookedScenePhysics;
} // namespace oxygen::physics

namespace oxygen::examples {

//! Result payload for a completed scene load.
struct PendingSceneSwap {
  std::shared_ptr<data::SceneAsset> asset;
  data::AssetKey scene_key;
};

//! What a scene built for the stage brings with it.
struct BuiltScene {
  //! The camera to view through.
  scene::SceneNode camera;
  //! The input contexts the scene starts with once it is active.
  std::vector<content::StartingInputContext> input_contexts;
  //! The nodes of the scene, by their index in its file.
  std::vector<scene::SceneNode> nodes;
  //! The physics of the scene, to be started by the physics module; null when
  //! it has none.
  std::shared_ptr<const physics::CookedScenePhysics> physics;
};

//! Async scene loading and instantiation service.
/*!
 Builds a runtime scene graph from a scene asset and exposes a swap payload
 once loading completes.

 @note This service is UI-agnostic and designed to be reused across demo
       modules.
*/
class SceneLoaderService
  : public std::enable_shared_from_this<SceneLoaderService> {
public:
  //! Create the service with the asset loader and initial viewport size.
  SceneLoaderService(content::IAssetLoader& loader, Extent<uint32_t> viewport,
    std::filesystem::path source_pak_path,
    observer_ptr<scripting::IScriptCompilationService> compilation_service,
    PathFinder path_finder);
  //! Destroy the loader service.
  ~SceneLoaderService();

  OXYGEN_MAKE_NON_COPYABLE(SceneLoaderService)
  OXYGEN_DEFAULT_MOVABLE(SceneLoaderService)

  //! Begin loading the scene associated with the asset key.
  void StartLoad(const data::AssetKey& key);

  //! Returns true once the loader has a swap payload ready to consume.
  [[nodiscard]] auto IsReady() const -> bool { return ready_ && !consumed_; }
  //! Returns true if the load failed.
  [[nodiscard]] auto IsFailed() const -> bool { return failed_; }
  //! Returns true after the payload has been consumed.
  [[nodiscard]] auto IsConsumed() const -> bool { return consumed_; }

  //! Take the pending swap payload.
  auto GetResult() -> PendingSceneSwap { return std::move(swap_); }

  //! Build the runtime scene from a loaded asset.
  //! Instantiates `asset` into `scene` (engine scene instantiation with
  //! scripts) and returns the camera to view through, a fallback camera when
  //! the scene has none, with the input contexts the scene starts with and its
  //! physics, loaded and not started. Throws when the physics does not load.
  auto BuildSceneAsync(scene::Scene& scene,
    std::shared_ptr<const data::SceneAsset> asset) -> co::Co<BuiltScene>;

  //! Mark the result as consumed and begin cleanup.
  void MarkConsumed();
  //! Tick cleanup and return true once it can be destroyed.
  auto Tick() -> bool;

private:
  //! Handle completion of the async scene load.
  void OnSceneLoaded(std::shared_ptr<data::SceneAsset> asset);

  //! Ensure active camera is valid and viewport is applied.
  void EnsureCameraAndViewport(scene::Scene& scene);
  //! Log a summary of scene contents.
  void LogSceneSummary(const data::SceneAsset& asset) const;
  //! Log the runtime scene hierarchy.
  void LogSceneHierarchy(const scene::Scene& scene);

  observer_ptr<content::IAssetLoader> loader_;
  Extent<uint32_t> extent_ {};

  // Stored execution context for reloading
  std::filesystem::path source_pak_path_;
  PathFinder path_finder_;

  PendingSceneSwap swap_ {};
  //! What was mounted when the load began; the physics comes from it too.
  content::ContentLoadScope load_scope_;
  std::vector<scene::SceneNode> runtime_nodes_;
  scene::SceneNode active_camera_;
  bool ready_ { false };
  bool failed_ { false };
  bool consumed_ { false };
  int linger_frames_ { 0 };

  observer_ptr<scripting::IScriptCompilationService> compilation_service_;
  std::unique_ptr<scripting::IScriptSourceResolver> source_resolver_;
};

} // namespace oxygen::examples
