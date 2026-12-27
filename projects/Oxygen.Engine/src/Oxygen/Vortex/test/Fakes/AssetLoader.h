//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ContentMounts.h>
#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/InputActionAsset.h>
#include <Oxygen/Data/InputMappingContextAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/ScriptResource.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/Vortex/test/Fixtures/TexturePayloads.h>

namespace oxygen::vortex::testing {

class FakeAssetLoader final : public content::IAssetLoader {
public:
  FakeAssetLoader() = default;
  ~FakeAssetLoader() override = default;

  OXYGEN_MAKE_NON_COPYABLE(FakeAssetLoader)
  OXYGEN_DEFAULT_MOVABLE(FakeAssetLoader)

  void StartLoadTexture(content::ResourceKey key,
    std::function<void(std::shared_ptr<data::TextureResource>)> on_complete)
    override
  {
    if (const auto held = held_textures_.find(key);
      held != held_textures_.end()) {
      held->second.push_back(std::move(on_complete));
      return;
    }

    const auto it = textures_.find(key);
    if (it != textures_.end()) {
      on_complete(it->second);
      return;
    }

    const auto cooked = cooked_payloads_.find(key);
    if (cooked != cooked_payloads_.end()) {
      const auto decoded = DecodeCookedTexturePayload(std::span {
        cooked->second,
      });
      textures_.insert_or_assign(key, decoded);
      on_complete(decoded);
      return;
    }

    on_complete(nullptr);
  }

  void StartLoadTexture(
    content::CookedResourceData<data::TextureResource> cooked,
    TextureCallback on_complete) override
  {
    auto decoded = DecodeCookedTexturePayload(cooked.bytes);
    cooked_payloads_.insert_or_assign(cooked.key,
      std::vector<uint8_t>(cooked.bytes.begin(), cooked.bytes.end()));
    textures_.insert_or_assign(cooked.key, decoded);
    on_complete(std::move(decoded));
  }

  void StartLoadBuffer(
    content::ResourceKey /*key*/, BufferCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadBuffer(
    content::CookedResourceData<data::BufferResource> /*cooked*/,
    BufferCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadMaterialAsset(const data::AssetKey& /*key*/,
    data::SourceKey /*source_key*/, const content::LoadRequest& /*request*/,
    MaterialCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadMaterialAsset(
    const data::AssetKey& /*key*/, MaterialCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadGeometryAsset(const data::AssetKey& /*key*/,
    data::SourceKey /*source_key*/, const content::LoadRequest& /*request*/,
    GeometryCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadGeometryAsset(
    const data::AssetKey& /*key*/, GeometryCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadScene(const data::AssetKey& /*key*/,
    data::SourceKey /*source_key*/, const content::LoadRequest& /*request*/,
    SceneCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadScene(
    const data::AssetKey& /*key*/, SceneCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadScriptAsset(const data::AssetKey& /*key*/,
    data::SourceKey /*source_key*/, const content::LoadRequest& /*request*/,
    ScriptCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadScriptAsset(
    const data::AssetKey& /*key*/, ScriptCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadInputMappingContextAsset(const data::AssetKey& /*key*/,
    InputMappingContextCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadPhysicsSceneAsset(const data::AssetKey& /*key*/,
    data::SourceKey /*source_key*/, const content::LoadRequest& /*request*/,
    PhysicsSceneCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadPhysicsSceneAsset(
    const data::AssetKey& /*key*/, PhysicsSceneCallback on_complete) override
  {
    on_complete(nullptr);
  }

  void StartLoadPhysicsResource(
    content::ResourceKey /*key*/, PhysicsResourceCallback on_complete) override
  {
    on_complete(nullptr);
  }

  auto AddPakFile(const std::filesystem::path& /*path*/) -> void override { }

  auto AddLooseCookedRoot(const std::filesystem::path& /*path*/)
    -> void override
  {
  }

  auto DoMountLooseCookedGeneration(const std::filesystem::path& /*path*/,
    std::optional<data::SourceKey> /*replaces*/) -> data::SourceKey override
  {
    throw std::logic_error("GPU test loader does not mount disk generations");
  }
  auto RetireLooseCookedGeneration(data::SourceKey /*source_key*/)
    -> bool override
  {
    return false;
  }

  [[nodiscard]] auto UnmetRequirements(data::SourceKey /*source_key*/) const
    -> std::vector<content::FailedRequirement> override
  {
    return {};
  }

  auto ClearMounts() -> void override { }
  auto WaitForPendingLoadsAsync() -> co::Co<> override { co_return; }
  auto PrepareMountsAsync(std::vector<content::ContentMount> /*mounts*/)
    -> co::Co<content::PreparedMountSet> override
  {
    throw std::logic_error("Renderer test loader does not prepare disk mounts");
  }
  auto CommitPreparedMounts(content::PreparedMountSet&& prepared)
    -> content::MountRetirement override
  {
    static_cast<void>(std::move(prepared));
    throw std::logic_error("Renderer test loader does not commit disk mounts");
  }

  auto TrimCache() -> void override { textures_.clear(); }
  auto ProcessPendingReleases() -> void override { }

  auto SetResidencyPolicy(const content::ResidencyPolicy& policy)
    -> void override
  {
    residency_policy_ = policy;
  }

  [[nodiscard]] auto GetResidencyPolicy() const noexcept
    -> content::ResidencyPolicy override
  {
    return residency_policy_;
  }

  [[nodiscard]] auto QueryResidencyPolicyState() const
    -> content::ResidencyPolicyState override
  {
    return content::ResidencyPolicyState {
      .policy = residency_policy_,
    };
  }

  [[nodiscard]] auto EnumerateMountedScenes() const
    -> std::vector<MountedSceneEntry> override
  {
    return {};
  }

  [[nodiscard]] auto EnumerateMountedInputContextsAsync()
    -> co::Co<std::vector<MountedInputContextEntry>> override
  {
    co_return std::vector<MountedInputContextEntry> {};
  }

  [[nodiscard]] auto ReadMountedSceneHierarchyAsync(data::AssetKey /*key*/)
    -> co::Co<std::optional<SceneHierarchy>> override
  {
    co_return std::nullopt;
  }

  [[nodiscard]] auto ReadMountedSceneNodeAsync(
    data::AssetKey /*key*/, std::vector<data::NodeId> /*path*/)
    -> co::Co<std::optional<SceneNodeValues>> override
  {
    co_return std::nullopt;
  }

  auto StartReadMountedSceneHierarchy(const data::AssetKey& /*key*/,
    SceneHierarchyCallback on_complete) -> void override
  {
    on_complete(std::nullopt);
  }

  auto StartReadMountedSceneNode(const data::AssetKey& /*key*/,
    std::vector<data::NodeId> /*path*/, SceneNodeValuesCallback on_complete)
    -> void override
  {
    on_complete(std::nullopt);
  }

  [[nodiscard]] auto EnumerateMountedSources() const
    -> std::vector<MountedSourceEntry> override
  {
    return {};
  }

  auto RegisterConsoleBindings(
    observer_ptr<console::Console> /*console*/) noexcept -> void override
  {
  }

  auto ApplyConsoleCVars(const console::Console& /*console*/) -> void override
  {
  }

  [[nodiscard]] auto PeekTexture(content::ResourceKey key) const
    -> observer_ptr<const data::TextureResource> override
  {
    const auto found = textures_.find(key);
    return observer_ptr<const data::TextureResource> {
      found != textures_.end() ? found->second.get() : nullptr
    };
  }

  [[nodiscard]] auto GetTexture(content::ResourceKey key)
    -> std::shared_ptr<data::TextureResource> override
  {
    const auto it = textures_.find(key);
    return it == textures_.end() ? nullptr : it->second;
  }

  [[nodiscard]] auto GetBuffer(content::ResourceKey /*key*/)
    -> std::shared_ptr<data::BufferResource> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetMaterialAsset(
    const data::AssetKey& /*key*/, const data::Asset& /*context*/)
    -> std::shared_ptr<data::MaterialAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetMaterialAsset(const data::AssetKey& /*key*/)
    -> std::shared_ptr<data::MaterialAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetGeometryAsset(
    const data::AssetKey& /*key*/, const data::Asset& /*context*/)
    -> std::shared_ptr<data::GeometryAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetGeometryAsset(const data::AssetKey& /*key*/)
    -> std::shared_ptr<data::GeometryAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetScriptAsset(
    const data::AssetKey& /*key*/, const data::Asset& /*context*/)
    -> std::shared_ptr<data::ScriptAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetScriptAsset(const data::AssetKey& /*key*/)
    -> std::shared_ptr<data::ScriptAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetScriptResource(content::ResourceKey /*key*/)
    -> std::shared_ptr<data::ScriptResource> override
  {
    return nullptr;
  }

  auto LoadScriptResourceAsync(content::ResourceKey /*key*/)
    -> co::Co<std::shared_ptr<data::ScriptResource>> override
  {
    co_return nullptr;
  }

  [[nodiscard]] auto ResolveTextureResourceKey(
    std::string_view /*virtual_path*/)
    -> std::optional<content::ResourceKey> override
  {
    return std::nullopt;
  }

  auto MakeTextureResourceKey(oxygen::data::SourceKey /*source_key*/,
    oxygen::data::pak::core::ResourceIndexT /*resource_index*/)
    -> std::optional<oxygen::content::ResourceKey> override
  {
    return std::nullopt;
  }

  [[nodiscard]] auto MakeTextureResourceKeyForAsset(
    const data::Asset& /*context_asset*/,
    data::ResourceReferenceIndex /*resource_index*/)
    -> std::optional<content::ResourceKey> override
  {
    return std::nullopt;
  }

  [[nodiscard]] auto MakeScriptResourceKeyForAsset(
    const data::Asset& /*context_asset*/,
    data::ResourceReferenceIndex /*resource_index*/)
    -> std::optional<content::ResourceKey> override
  {
    return std::nullopt;
  }

  [[nodiscard]] auto GetPhysicsSceneAsset(const data::AssetKey& /*key*/)
    -> std::shared_ptr<data::PhysicsSceneAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetPhysicsResource(content::ResourceKey /*key*/)
    -> std::shared_ptr<data::PhysicsResource> override
  {
    return nullptr;
  }

  auto LoadPhysicsResourceAsync(content::ResourceKey /*key*/)
    -> co::Co<std::shared_ptr<data::PhysicsResource>> override
  {
    co_return nullptr;
  }

  [[nodiscard]] auto MakePhysicsResourceKey(data::SourceKey /*source_key*/,
    data::pak::core::ResourceIndexT /*resource_index*/)
    -> std::optional<content::ResourceKey> override
  {
    return std::nullopt;
  }

  [[nodiscard]] auto MakePhysicsResourceKeyForAsset(
    const data::Asset& /*context_asset*/,
    data::pak::core::ResourceIndexT /*resource_index*/)
    -> std::optional<content::ResourceKey> override
  {
    return std::nullopt;
  }

  [[nodiscard]] auto MakePhysicsResourceKeyForAsset(
    const data::Asset& /*context_asset*/,
    const data::AssetKey& /*resource_asset_key*/)
    -> std::optional<content::ResourceKey> override
  {
    return std::nullopt;
  }

  [[nodiscard]] auto ReadCollisionShapeForAsset(
    const data::Asset& /*context_asset*/,
    const data::AssetKey& /*shape_asset_key*/) const
    -> std::optional<content::CollisionShapeData> override
  {
    return std::nullopt;
  }

  [[nodiscard]] auto ReadPhysicsMaterialAssetDescForAsset(
    const data::Asset& /*context_asset*/,
    const data::AssetKey& /*material_asset_key*/) const
    -> std::optional<data::pak::physics::PhysicsMaterialAssetDesc> override
  {
    return std::nullopt;
  }

  [[nodiscard]] auto GetInputActionAsset(
    const data::AssetKey& /*key*/, const data::Asset& /*context*/)
    -> std::shared_ptr<data::InputActionAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetInputActionAsset(const data::AssetKey& /*key*/)
    -> std::shared_ptr<data::InputActionAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetInputMappingContextAsset(const data::AssetKey& /*key*/)
    -> std::shared_ptr<data::InputMappingContextAsset> override
  {
    return nullptr;
  }

  [[nodiscard]] auto GetHydratedScriptSlots(
    const data::SceneAsset& /*scene_asset*/,
    const data::pak::scripting::ScriptingComponentRecord& /*component*/) const
    -> std::vector<HydratedScriptSlot> override
  {
    return {};
  }

  [[nodiscard]] auto FindPhysicsSidecarAssetKeyForScene(
    const data::Asset& /*scene_asset*/) const
    -> std::optional<data::AssetKey> override
  {
    return std::nullopt;
  }

  [[nodiscard]] auto HasTexture(content::ResourceKey key) const noexcept
    -> bool override
  {
    return textures_.contains(key);
  }

  [[nodiscard]] auto HasBuffer(content::ResourceKey /*key*/) const noexcept
    -> bool override
  {
    return false;
  }

  [[nodiscard]] auto HasMaterialAsset(const data::AssetKey& key) const noexcept
    -> bool override
  {
    return loaded_assets_.contains(key);
  }

  [[nodiscard]] auto HasGeometryAsset(const data::AssetKey& key) const noexcept
    -> bool override
  {
    return loaded_assets_.contains(key);
  }

  [[nodiscard]] auto HasScriptAsset(
    const data::AssetKey& /*key*/) const noexcept -> bool override
  {
    return false;
  }

  [[nodiscard]] auto HasPhysicsSceneAsset(
    const data::AssetKey& /*key*/) const noexcept -> bool override
  {
    return false;
  }

  void StartLoadCollisionShapeAsset(
    const data::AssetKey& /*key*/, CollisionShapeCallback on_complete) override
  {
    on_complete(nullptr);
  }
  [[nodiscard]] auto GetCollisionShapeAsset(const data::AssetKey& /*key*/)
    -> std::shared_ptr<data::CollisionShapeAsset> override
  {
    return nullptr;
  }
  [[nodiscard]] auto HasCollisionShapeAsset(
    const data::AssetKey& /*key*/) const noexcept -> bool override
  {
    return false;
  }

  [[nodiscard]] auto HasInputActionAsset(
    const data::AssetKey& /*key*/) const noexcept -> bool override
  {
    return false;
  }

  [[nodiscard]] auto HasInputMappingContextAsset(
    const data::AssetKey& /*key*/) const noexcept -> bool override
  {
    return false;
  }

  auto PinResource(content::ResourceKey /*key*/)
    -> content::ResidencyPin override
  {
    return {};
  }

  auto PinAsset(const data::AssetKey& /*key*/) -> content::ResidencyPin override
  {
    return {};
  }

  auto SubscribeResourceEvictions(TypeId resource_type, EvictionHandler handler)
    -> EvictionSubscription override
  {
    const content::EvictionSubscriptionId id { next_subscription_id_++ };
    eviction_handlers_[resource_type].insert_or_assign(id, std::move(handler));
    return MakeEvictionSubscription(resource_type, id,
      observer_ptr<IAssetLoader> {
        this,
      },
      eviction_alive_token_);
  }

  [[nodiscard]] auto MintSyntheticTextureKey() -> content::ResourceKey override
  {
    return content::ResourceKey {
      next_key_++,
    };
  }

  [[nodiscard]] auto MintSyntheticBufferKey() -> content::ResourceKey override
  {
    return content::ResourceKey {
      next_key_++,
    };
  }

  [[nodiscard]] auto MintSyntheticScriptKey() -> content::ResourceKey override
  {
    return content::ResourceKey {
      next_key_++,
    };
  }

  auto SetTexture(content::ResourceKey key,
    const std::shared_ptr<data::TextureResource>& texture) -> void
  {
    textures_.insert_or_assign(key, texture);
  }

  //! Registers a synthetic texture of `shape` whose texels come from `texel`.
  /*!
   @return The texture's key.
  */
  [[nodiscard]] auto AddSyntheticTexture(const SyntheticTextureShape& shape,
    const SyntheticTexel& texel) -> content::ResourceKey
  {
    const auto key = MintSyntheticTextureKey();
    SetTexture(key, MakeSyntheticTexture(shape, texel));
    return key;
  }

  auto SetCookedTexturePayload(
    content::ResourceKey key, std::span<const std::uint8_t> payload) -> void
  {
    cooked_payloads_.insert_or_assign(
      key, std::vector<uint8_t>(payload.begin(), payload.end()));
  }

  auto SetLoadFailure(content::ResourceKey key) -> void
  {
    textures_.insert_or_assign(key, nullptr);
  }

  //! Mints a texture key whose loads stay in flight until
  //! CompleteHeldTexture, the way a real asynchronous load is still pending
  //! in the frame that requested it.
  [[nodiscard]] auto MintHeldTextureKey() -> content::ResourceKey
  {
    const auto key = MintSyntheticTextureKey();
    held_textures_.try_emplace(key);
    return key;
  }

  //! Completes every held load of `key` with `texture` (null fails them);
  //! later loads of the key complete immediately with the same result.
  auto CompleteHeldTexture(content::ResourceKey key,
    const std::shared_ptr<data::TextureResource>& texture) -> void
  {
    const auto held = held_textures_.find(key);
    if (held == held_textures_.end()) {
      return;
    }
    auto callbacks = std::move(held->second);
    held_textures_.erase(held);
    textures_.insert_or_assign(key, texture);
    for (auto& callback : callbacks) {
      callback(texture);
    }
  }

  [[nodiscard]] auto PreloadCookedTexture(std::span<const std::uint8_t> payload)
    -> content::ResourceKey
  {
    const auto key = MintSyntheticTextureKey();
    PreloadCookedTexture(key, payload);
    return key;
  }

  auto PreloadCookedTexture(
    content::ResourceKey key, std::span<const std::uint8_t> payload) -> void
  {
    const auto decoded = DecodeCookedTexturePayload(payload);
    if (decoded == nullptr) {
      throw std::runtime_error("DecodeCookedTexturePayload failed");
    }
    cooked_payloads_.insert_or_assign(
      key, std::vector<uint8_t>(payload.begin(), payload.end()));
    SetTexture(key, decoded);
  }

  auto EmitTextureEviction(
    content::ResourceKey key, content::EvictionReason reason) -> void
  {
    textures_.erase(key);
    EmitResourceEviction(key, data::TextureResource::ClassTypeId(), reason);
  }

  //! Has the loader know an asset, until its eviction.
  auto SetAssetLoaded(const data::AssetKey& key) -> void
  {
    loaded_assets_.insert(key);
  }

  auto EmitGeometryAssetEviction(
    const data::AssetKey& key, content::EvictionReason reason) -> void
  {
    EmitAssetEviction(key, data::GeometryAsset::ClassTypeId(), reason);
  }

  auto EmitMaterialAssetEviction(
    const data::AssetKey& key, content::EvictionReason reason) -> void
  {
    EmitAssetEviction(key, data::MaterialAsset::ClassTypeId(), reason);
  }

private:
  // Signature is prescribed by IAssetLoader.
  void UnsubscribeResourceEvictions(
    TypeId resource_type, content::EvictionSubscriptionId id) noexcept override
  {
    const auto it = eviction_handlers_.find(resource_type);
    if (it == eviction_handlers_.end()) {
      return;
    }
    it->second.erase(id);
  }

  auto EmitResourceEviction(content::ResourceKey key, TypeId type_id,
    content::EvictionReason reason) -> void
  {
    const auto it = eviction_handlers_.find(type_id);
    if (it == eviction_handlers_.end()) {
      return;
    }

    content::EvictionEvent event {
      .key = key,
      .type_id = type_id,
      .reason = reason,
    };

    for (const auto& [id, handler] : it->second) {
      (void)id;
      handler(event);
    }
  }

  auto EmitAssetEviction(const data::AssetKey& asset_key, TypeId type_id,
    content::EvictionReason reason) -> void
  {
    loaded_assets_.erase(asset_key);
    const auto it = eviction_handlers_.find(type_id);
    if (it == eviction_handlers_.end()) {
      return;
    }

    content::EvictionEvent event {
      .asset_key = asset_key,
      .key = content::ResourceKey {},
      .type_id = type_id,
      .reason = reason,
    };

    for (const auto& [id, handler] : it->second) {
      (void)id;
      handler(event);
    }
  }

  std::unordered_map<content::ResourceKey,
    std::shared_ptr<data::TextureResource>>
    textures_;
  std::unordered_map<content::ResourceKey, std::vector<uint8_t>>
    cooked_payloads_;
  std::unordered_map<content::ResourceKey,
    std::vector<std::function<void(std::shared_ptr<data::TextureResource>)>>>
    held_textures_;
  std::unordered_set<data::AssetKey> loaded_assets_;
  std::unordered_map<TypeId,
    std::unordered_map<content::EvictionSubscriptionId, EvictionHandler>>
    eviction_handlers_;
  std::uint64_t next_subscription_id_ {
    1U,
  };
  std::shared_ptr<int> eviction_alive_token_ {
    std::make_shared<int>(0),
  };
  std::uint64_t next_key_ {
    1U,
  };
  content::ResidencyPolicy residency_policy_ {};
};

} // namespace oxygen::vortex::testing
