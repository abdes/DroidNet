//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <utility>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/ShaderReference.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/SceneSync/RuntimeMotionProducerModule.h>

namespace oxygen::scenesync {

namespace {

  auto BuildMaterialContractHash(const data::MaterialAsset& material)
    -> std::uint64_t
  {
    std::size_t seed = 0U;
    oxygen::HashCombine(seed, material.GetAssetKey());
    oxygen::HashCombine(seed, material.GetMaterialDomain());
    oxygen::HashCombine(seed, material.GetFlags());
    oxygen::HashCombine(seed, material.GetAlphaCutoff());

    material.HashTextureSampling(seed);

    for (const auto& shader : material.GetShaders()) {
      oxygen::HashCombine(seed, shader.GetShaderType());
      oxygen::HashCombine(seed, shader.GetSourcePath());
      oxygen::HashCombine(seed, shader.GetEntryPoint());
      oxygen::HashCombine(seed, shader.GetDefines());
      oxygen::HashCombine(seed, shader.GetShaderSourceHash());
    }

    return static_cast<std::uint64_t>(seed);
  }

  //! The shape whose part it is. Null when the part is not there any more.
  auto FindShape(
    const scene::Scene& scene, const RuntimeMaterialMotionKey& part)
    -> observer_ptr<const scene::detail::RenderableComponent>
  {
    using scene::detail::RenderableComponent;
    const auto node = scene.TryGetNodeImpl(part.node_handle);
    if (node == nullptr || !node->HasComponent<RenderableComponent>()) {
      return nullptr;
    }
    const auto& shape = node->GetComponent<RenderableComponent>();
    const auto& geometry = shape.GetGeometry();
    if (geometry == nullptr
      || geometry->GetAssetKey() != part.geometry_asset_key
      || part.lod_index.get() >= geometry->LodCount()) {
      return nullptr;
    }
    const auto& mesh = geometry->MeshAt(part.lod_index);
    return mesh != nullptr
        && part.submesh_index.get() < mesh->SubMeshes().size()
      ? observer_ptr { &shape }
      : nullptr;
  }

  auto BuildMaterialMotionState(const RuntimeMaterialMotionKey& part,
    const std::shared_ptr<const data::MaterialAsset>& material)
    -> PublishedRuntimeMaterialMotionState
  {
    auto state = PublishedRuntimeMaterialMotionState { .key = part };

    if (material) {
      state.resolved_material_asset_key = material->GetAssetKey();
      state.contract_hash = BuildMaterialContractHash(*material);
    }

    return state;
  }

  auto OverlayRuntimeMaterialMotionInput(
    PublishedRuntimeMaterialMotionState& state,
    const RuntimeMaterialMotionInputState& input) -> void
  {
    if (input.resolved_material_asset_key != data::AssetKey {}) {
      state.resolved_material_asset_key = input.resolved_material_asset_key;
    }
    if (input.contract_hash != 0U) {
      state.contract_hash = input.contract_hash;
    }
    state.has_runtime_wpo_input = input.has_runtime_wpo_input;
    state.has_runtime_motion_vector_input
      = input.has_runtime_motion_vector_input;
    state.capabilities = input.capabilities;
    state.wpo_parameter_block0 = input.wpo_parameter_block0;
    state.motion_vector_parameter_block0 = input.motion_vector_parameter_block0;
  }

} // namespace

RuntimeMotionProducerModule::RuntimeMotionProducerModule(
  const engine::ModulePriority priority)
  : priority_(priority)
{
}

auto RuntimeMotionProducerModule::OnSceneMutation(
  const observer_ptr<engine::FrameContext> /*context*/) -> co::Co<>
{
  // Current producer bookkeeping is intentionally minimal in the first parity
  // slice. The authoritative freeze/publication point remains kPublishViews.
  co_return;
}

auto RuntimeMotionProducerModule::OnPublishViews(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  if (context == nullptr) {
    co_return;
  }

  const auto scene = context->GetScene();
  if (scene == nullptr) {
    co_return;
  }

  PublishSnapshotForScene(*scene, context->GetFrameSequenceNumber());
  co_return;
}

auto RuntimeMotionProducerModule::OnShutdown() noexcept -> void
{
  {
    std::unique_lock lock(published_snapshots_mutex_);
    published_snapshots_.clear();
  }
  {
    std::unique_lock lock(runtime_material_inputs_mutex_);
    runtime_material_inputs_.clear();
  }
}

auto RuntimeMotionProducerModule::GetPublishedSnapshot(
  const observer_ptr<const scene::Scene> scene) const
  -> observer_ptr<const PublishedRuntimeMotionSnapshot>
{
  if (scene == nullptr) {
    return nullptr;
  }

  std::shared_lock lock(published_snapshots_mutex_);
  const auto it = published_snapshots_.find(scene.get());
  if (it == published_snapshots_.end()) {
    return nullptr;
  }
  return observer_ptr { &it->second };
}

auto RuntimeMotionProducerModule::UpsertMaterialMotionInput(
  const observer_ptr<const scene::Scene> scene,
  const RuntimeMaterialMotionInputState& state) -> void
{
  if (scene == nullptr) {
    return;
  }

  std::unique_lock lock(runtime_material_inputs_mutex_);
  runtime_material_inputs_[scene.get()].insert_or_assign(state.key, state);
}

auto RuntimeMotionProducerModule::RemoveMaterialMotionInput(
  const observer_ptr<const scene::Scene> scene,
  const RuntimeMaterialMotionKey& key) -> void
{
  if (scene == nullptr) {
    return;
  }

  std::unique_lock lock(runtime_material_inputs_mutex_);
  const auto scene_it = runtime_material_inputs_.find(scene.get());
  if (scene_it == runtime_material_inputs_.end()) {
    return;
  }
  scene_it->second.erase(key);
  if (scene_it->second.empty()) {
    runtime_material_inputs_.erase(scene_it);
  }
}

/*!
 It costs nothing for the parts of a scene that nobody gave a motion.
*/
auto RuntimeMotionProducerModule::PublishSnapshotForScene(
  const scene::Scene& scene, const frame::SequenceNumber frame_sequence) -> void
{
  auto snapshot = PublishedRuntimeMotionSnapshot {
    .frame_sequence = frame_sequence,
  };
  {
    const std::shared_lock lock(runtime_material_inputs_mutex_);
    if (const auto inputs = runtime_material_inputs_.find(&scene);
      inputs != runtime_material_inputs_.end()) {
      for (const auto& [part, input] : inputs->second) {
        const auto shape = FindShape(scene, part);
        if (shape == nullptr) {
          continue;
        }
        auto state = BuildMaterialMotionState(part,
          shape->ResolveSubmeshMaterial(part.lod_index, part.submesh_index));
        OverlayRuntimeMaterialMotionInput(state, input);
        snapshot.material_motion_states.push_back(std::move(state));
      }
    }
  }

  const std::unique_lock lock(published_snapshots_mutex_);
  published_snapshots_.insert_or_assign(&scene, std::move(snapshot));
}

} // namespace oxygen::scenesync
