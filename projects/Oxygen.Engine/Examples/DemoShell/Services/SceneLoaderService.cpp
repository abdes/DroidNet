//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "DemoShell/Services/SceneLoaderService.h"
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Core/Transforms/NodeFrame.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Engine/Scripting/IScriptCompilationService.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/Scene/Camera/Orthographic.h> // IWYU pragma: keep
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/SceneInstantiation/SceneInstantiation.h>
#include <Oxygen/Scripting/Attachment/SceneScriptAttachment.h>
#include <Oxygen/Scripting/Resolver/ScriptSourceResolver.h>

namespace oxygen::examples {

namespace {

  constexpr std::string_view kSceneName = "RenderScene";

} // namespace

SceneLoaderService::SceneLoaderService(content::IAssetLoader& loader,
  const Extent<uint32_t> viewport, std::filesystem::path source_pak_path,
  observer_ptr<scripting::IScriptCompilationService> compilation_service,
  PathFinder path_finder)
  : loader_(observer_ptr { &loader })
  , extent_(viewport)
  , source_pak_path_(std::move(source_pak_path))
  , path_finder_(std::move(path_finder))
  , compilation_service_(compilation_service)
  , source_resolver_(
      std::make_unique<scripting::ScriptSourceResolver>(path_finder_))
{
}

SceneLoaderService::~SceneLoaderService()
{
  LOG_F(INFO, "SceneLoader: Destroying loader.");
}

void SceneLoaderService::StartLoad(const data::AssetKey& key)
{
  LOG_F(INFO, "SceneLoader: Starting load for scene key: {}",
    oxygen::data::to_string(key));

  if (!source_pak_path_.empty()) {
    // Refresh the source resolver to ensure we pick up any changes on disk
    // since the last load.
    LOG_F(INFO, "SceneLoader: Refreshing script sources from: {}",
      source_pak_path_.string());

    // Recreate the resolver to clear any internal caches.
    source_resolver_
      = std::make_unique<scripting::ScriptSourceResolver>(path_finder_);
  }

  swap_.scene_key = key;
  swap_.asset.reset();
  ready_ = false;
  failed_ = false;
  consumed_ = false;
  // Start loading the scene asset
  load_scope_ = loader_->BeginLoadScope();
  loader_->StartLoadScene(key, content::LoadRequest { .scope = load_scope_ },
    [weak_self = weak_from_this()](
      std::shared_ptr<data::SceneAsset> asset) -> void {
      if (auto self = weak_self.lock()) {
        self->OnSceneLoaded(std::move(asset));
      }
    });
}

void SceneLoaderService::MarkConsumed()
{
  consumed_ = true;
  swap_.asset.reset();
  runtime_nodes_.clear();
  active_camera_ = {};
  linger_frames_ = 2;
}

auto SceneLoaderService::Tick() -> bool
{
  if (consumed_) {
    if (linger_frames_ > 0) {
      linger_frames_--;
      return false;
    }
    return true;
  }
  return false;
}

void SceneLoaderService::OnSceneLoaded(std::shared_ptr<data::SceneAsset> asset)
{
  if (!asset) {
    LOG_F(ERROR, "SceneLoader: Failed to load scene asset");
    failed_ = true;
    return;
  }
  LOG_F(INFO, "SceneLoader: Scene asset loaded.");
  runtime_nodes_.clear();
  active_camera_ = {};
  swap_.asset = std::move(asset);
  ready_ = true;
  failed_ = false;
}

// NOLINTBEGIN(*-avoid-reference-coroutine-parameters)
// The caller awaits at once and owns the referenced arguments.
auto SceneLoaderService::BuildSceneAsync(scene::Scene& scene,
  std::shared_ptr<const data::SceneAsset> asset) -> co::Co<BuiltScene>
// NOLINTEND(*-avoid-reference-coroutine-parameters)
{
  LOG_F(INFO, "SceneLoader: Instantiating runtime scene '{}'", kSceneName);
  scene.CollectMutationsStart();

  runtime_nodes_.clear();
  active_camera_ = {};

  LogSceneSummary(*asset);
  auto physics = co_await physics::LoadScenePhysics(
    loader_, asset, content::LoadRequest { .scope = std::move(load_scope_) });
  if (physics.has_error()) {
    throw std::runtime_error(physics.error().message);
  }
  const auto scripts = scripting::SceneScriptAttachment(
    *loader_, *source_resolver_, compilation_service_);
  auto instance = co_await instantiation::Instantiate(
    instantiation::SceneInstantiationRequest {
      .asset = std::move(asset),
      .target = observer_ptr { &scene },
      .scripts = observer_ptr { &scripts },
    },
    *loader_);
  // Instantiation has already logged each issue.
  runtime_nodes_ = instance.nodes;
  if (const auto active = scene.ActiveCamera(); active.has_value()) {
    active_camera_ = *active;
  }
  EnsureCameraAndViewport(scene);
  LogSceneHierarchy(scene);

  LOG_F(INFO, "SceneLoader: Runtime scene instantiation complete.");
  co_return BuiltScene {
    .camera = std::move(active_camera_),
    .input_contexts = std::move(instance.input_contexts),
    .nodes = std::move(instance.nodes),
    .physics = physics.move_value(),
  };
}

void SceneLoaderService::LogSceneSummary(const data::SceneAsset& asset) const
{
  using data::pak::world::DirectionalLightRecord;
  using data::pak::world::LocalFogVolumeRecord;
  using data::pak::world::OrthographicCameraRecord;
  using data::pak::world::PerspectiveCameraRecord;
  using data::pak::world::PointLightRecord;
  using data::pak::world::RenderableRecord;
  using data::pak::world::SpotLightRecord;

  const auto nodes = asset.GetNodes();

  LOG_F(INFO,
    "SceneLoader: Scene summary: nodes={} renderables={} "
    "perspective_cameras={} orthographic_cameras={} "
    "directional_lights={} point_lights={} spot_lights={} "
    "local_fog_volumes={}",
    nodes.size(), asset.GetComponents<RenderableRecord>().size(),
    asset.GetComponents<PerspectiveCameraRecord>().size(),
    asset.GetComponents<OrthographicCameraRecord>().size(),
    asset.GetComponents<DirectionalLightRecord>().size(),
    asset.GetComponents<PointLightRecord>().size(),
    asset.GetComponents<SpotLightRecord>().size(),
    asset.GetComponents<LocalFogVolumeRecord>().size());
}

void SceneLoaderService::EnsureCameraAndViewport(scene::Scene& scene)
{
  const ViewPort viewport {
    .top_left_x = 0.0F,
    .top_left_y = 0.0F,
    .width = static_cast<float>(extent_.width),
    .height = static_cast<float>(extent_.height),
    .min_depth = 0.0F,
    .max_depth = 1.0F,
  };

  if (!active_camera_.IsAlive()) {
    active_camera_ = scene.CreateNode("MainCamera");
    constexpr glm::vec3 cam_pos(10.0F, 10.0F, 10.0F);
    constexpr glm::vec3 cam_target(0.0F, 0.0F, 0.0F);
    auto tf = active_camera_.GetTransform();
    tf.SetLocalPosition(cam_pos);
    tf.SetLocalRotation(
      transforms::LookRotation({ .forward = cam_target - cam_pos }));
    const auto handle = active_camera_.GetHandle();
    const bool already_tracked = std::ranges::any_of(
      runtime_nodes_, [&](const scene::SceneNode& node) -> bool {
        return node.IsAlive() && node.GetHandle() == handle;
      });
    if (!already_tracked) {
      runtime_nodes_.push_back(active_camera_);
    }
    LOG_F(INFO, "SceneLoader: No camera in scene; created fallback camera '{}'",
      active_camera_.GetName().c_str());
  }

  if (!active_camera_.HasCamera()) {
    active_camera_.GetCamera<scene::PerspectiveCamera>().Attach();
  }
  // The demo views through its fallback camera like an authored one.
  (void)scene.SetActiveCamera(active_camera_);

  active_camera_.VisitCamera([&](auto camera, const auto& /*now*/) -> bool {
    return camera.SetViewport(viewport);
  });
}

void SceneLoaderService::LogSceneHierarchy(const scene::Scene& scene)
{
  LOG_F(1, "SceneLoader: Runtime scene hierarchy:");
  std::unordered_set<scene::NodeHandle> visited_nodes;
  visited_nodes.reserve(runtime_nodes_.size());
  const auto PrintNodeLine
    = [](scene::SceneNode& node, const int depth) -> void {
    const std::string indent(static_cast<size_t>(depth * 2), ' ');
    const bool has_renderable = node.GetRenderable().HasGeometry();
    const bool has_camera = node.HasCamera();
    const bool has_light = node.HasLight();
    LOG_F(1, "{}- {}{}{}{}", indent, node.GetName().c_str(),
      has_renderable ? " [R]" : "", has_camera ? " [C]" : "",
      has_light ? " [L]" : "");
  };

  const auto PrintSubtree
    = [&](const auto& self, scene::SceneNode node, const int depth) -> void {
    if (!node.IsAlive()) {
      return;
    }

    visited_nodes.insert(node.GetHandle());
    PrintNodeLine(node, depth);

    auto child = node.GetFirstChild();
    while (child) {
      self(self, *child, depth + 1);
      child = child->GetNextSibling();
    }
  };

  for (auto& root : scene.GetRootNodes()) {
    PrintSubtree(PrintSubtree, root, 0);
  }

  // Instanced scenes add nodes beyond the scene's own, so compare against
  // every node of the runtime scene: a gap means nodes hang off no root.
  if (visited_nodes.size() != scene.GetNodeCount()) {
    LOG_F(WARNING, "SceneLoader: Hierarchy traversal visited {} of {} nodes.",
      visited_nodes.size(), scene.GetNodeCount());
    for (auto& node : runtime_nodes_) {
      if (!node.IsAlive() || visited_nodes.contains(node.GetHandle())) {
        continue;
      }

      const bool has_renderable = node.GetRenderable().HasGeometry();
      const bool has_camera = node.HasCamera();
      const bool has_light = node.HasLight();
      LOG_F(WARNING, "SceneLoader: Unvisited node: {}{}{}{}",
        node.GetName().c_str(), has_renderable ? " [R]" : "",
        has_camera ? " [C]" : "", has_light ? " [L]" : "");
    }
  } else {
    LOG_F(INFO, "SceneLoader: Hierarchy traversal covered all {} nodes.",
      runtime_nodes_.size());
  }
}

} // namespace oxygen::examples
