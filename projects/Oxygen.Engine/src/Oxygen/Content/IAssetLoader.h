//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Content/CollisionShapeData.h>
#include <Oxygen/Content/ContentMounts.h>
#include <Oxygen/Content/DependencyRequirementError.h>
#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Content/ResidencyPin.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Content/ResourceTypeList.h>
#include <Oxygen/Content/api_export.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/CollisionShapeAsset.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/InputActionAsset.h>
#include <Oxygen/Data/InputMappingContextAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/SourceKey.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/OxCo/Co.h>

namespace oxygen::console {
class Console;
} // namespace oxygen::console

namespace oxygen::commands {
class CommandRegistry;
} // namespace oxygen::commands

namespace oxygen::content {

//! Identifies one eviction or script-reload subscription; zero means none.
using EvictionSubscriptionId = NamedType<uint64_t,
  struct EvictionSubscriptionIdTag, DefaultInitialized, Comparable, Hashable>;

//! Cooked bytes input for decoding a resource from an in-memory buffer.
/*!
 Provides a typed wrapper over a cooked byte payload plus the `ResourceKey`
 identity under which the decoded result will be cached.

 Buffer-provided loads are treated as *ad hoc inputs*: they do not require a
 mounted content source and are not enumerable through the loader.

 @tparam T The resource type (must satisfy PakResource).
*/
template <PakResource T> struct CookedResourceData final {
  //! Cache identity for the decoded resource.
  ResourceKey key {};

  //! Cooked bytes required to decode `T`.
  std::span<const uint8_t> bytes;
};

//! Minimal texture loading interface for renderer subsystems.
/*!
 This interface intentionally exposes only the callback-based texture loading
 entrypoint that renderer systems require.

 The primary production implementation is `content::AssetLoader`, but tests can
 supply fakes that return deterministic CPU-side `data::TextureResource`
 payloads without requiring coroutine activation.
*/
class IAssetLoader {
public:
  //! Capture one layer view for related loads. Source-invariant providers need
  //! no state.
  [[nodiscard]] virtual auto BeginLoadScope() -> ContentLoadScope { return {}; }

  //! How many loads have begun since the loader was made, each asset and each
  //! resource for itself, and how many of them have ended.
  /*!
   What an asset needs is known when its file is there, so `begun` grows while a
   scene is loaded. Whoever shows how far it is compares with an earlier count.
  */
  struct LoadCounts final {
    uint64_t begun { 0 };
    uint64_t ended { 0 };
  };
  [[nodiscard]] virtual auto GetLoadCounts() const noexcept -> LoadCounts
  {
    return {};
  }

  enum class ContentSourceKind : uint8_t {
    kPak = 0,
    kLooseCooked = 1,
  };

  struct MountedSceneEntry final {
    data::AssetKey scene_key;
    data::SourceKey source_key {};
    data::SourceInstanceId source_id { 0 };
    ContentSourceKind source_kind { ContentSourceKind::kPak };
    std::filesystem::path source_path;
    //! Empty when the source holds the scene without one.
    std::string virtual_path;
  };

  struct MountedInputContextEntry final {
    data::AssetKey asset_key;
    data::SourceKey source_key {};
    std::string name;
    data::pak::input::InputMappingContextFlags flags {
      data::pak::input::InputMappingContextFlags::kNone,
    };
    int32_t default_priority { 0 };
  };

  struct MountedSourceEntry final {
    data::SourceKey source_key {};
    data::SourceInstanceId source_id { 0 };
    ContentSourceKind source_kind { ContentSourceKind::kPak };
    std::filesystem::path source_path;
  };

  //! An asset a property of a mounted scene's node names.
  struct SceneNodeAsset final {
    data::AssetKey key;
    //! The asset's virtual path in the mounted source that provides it;
    //! empty when no mounted source provides the asset.
    std::string virtual_path;

    auto operator==(const SceneNodeAsset&) const -> bool = default;
  };

  //! A node of a mounted scene's hierarchy: one of the scene's own nodes, or
  //! one an instance of it brings in, at any depth.
  struct SceneHierarchyNode final {
    //! The node IDs from the scene read down to the node, shallowest first:
    //! every ID but the last names an instance root.
    std::vector<data::NodeId> path;
    std::string name;
    //! The parent's index in `SceneHierarchy::nodes`; none for a root of the
    //! scene read.
    std::optional<uint32_t> parent;
    //! The scene whose descriptor defines the node.
    data::AssetKey scene_key;
    //! The scene the node instances, when it is an instance root.
    std::optional<data::AssetKey> instance;
    //! The geometry the node renders, with the changes of every scene that
    //! instances its own applied; none for a node that renders nothing.
    std::optional<SceneNodeAsset> geometry;
    //! Whether the node has a camera, perspective or orthographic.
    bool camera { false };
  };

  //! Why part of a scene's hierarchy could not be read.
  enum class SceneHierarchyIssueCode : uint8_t {
    //! An instanced scene is not in the mounted content, or its descriptor
    //! cannot be read.
    kSceneUnavailable = 0,
    //! An instanced scene instances, directly or not, the scene it is in.
    kCycle = 1,
  };

  //! A part of a scene's hierarchy that could not be read; the rest is.
  struct SceneHierarchyIssue final {
    SceneHierarchyIssueCode code { SceneHierarchyIssueCode::kSceneUnavailable };
    //! The instance root the issue is on, as its index in
    //! `SceneHierarchy::nodes`, when there is one.
    std::optional<uint32_t> node;
    //! The instanced scene the issue names.
    data::AssetKey scene_key;
  };

  //! The hierarchy of a mounted scene with every scene it instances, as the
  //! scene composes them.
  struct SceneHierarchy final {
    data::AssetKey scene_key;
    //! The scene's own nodes in descriptor order, then each instance's nodes,
    //! depth first.
    std::vector<SceneHierarchyNode> nodes;
    std::vector<SceneHierarchyIssue> issues;
  };

  //! A property value in the schema's units: a bool, an int32 (an int, or the
  //! wire value of an enum member), a float, the three floats of a vec3 (a
  //! rotation as X-Y-Z Euler angles, in degrees), an asset, or
  //! a LOD policy.
  using SceneNodeValue = std::variant<bool, std::int32_t, float,
    std::array<float, 3>, SceneNodeAsset, data::pak::geometry::LodPolicyRecord>;

  //! One property of a mounted scene's node and its effective value.
  struct SceneNodeProperty final {
    data::schema::OverrideId override_id = data::schema::OverrideId::kInvalid;
    //! The surface of a surface property; nil otherwise.
    data::SurfaceId part_id;
    //! The geometry layout revision a surface property was resolved against;
    //! zero otherwise.
    base::Sha256Digest layout_revision {};
    SceneNodeValue value;
  };

  //! The effective values of a node of a mounted scene's composition.
  struct SceneNodeValues final {
    std::string name;
    //! The geometry the node renders, when it has a renderable.
    std::optional<SceneNodeAsset> geometry;
    //! Every property the node's records hold, then the geometry values it
    //! replaces, each with every change of the composition applied.
    std::vector<SceneNodeProperty> properties;
  };

  struct HydratedScriptSlot final {
    data::AssetKey script_asset_key;
    data::pak::scripting::ScriptSlotFlags flags {
      data::pak::scripting::ScriptSlotFlags::kNone,
    };
    int32_t execution_order { 0 };
    //! The slot's parameter overrides, decoded with the scene's strings.
    data::ScriptParameters params;
  };

  IAssetLoader() = default;
  virtual ~IAssetLoader() = default;

  OXYGEN_MAKE_NON_COPYABLE(IAssetLoader)
  OXYGEN_DEFAULT_MOVABLE(IAssetLoader)

  using TextureCallback
    = std::function<void(std::shared_ptr<data::TextureResource>)>;
  using BufferCallback
    = std::function<void(std::shared_ptr<data::BufferResource>)>;
  using MaterialCallback
    = std::function<void(std::shared_ptr<data::MaterialAsset>)>;
  using GeometryCallback
    = std::function<void(std::shared_ptr<data::GeometryAsset>)>;
  using SceneCallback = std::function<void(std::shared_ptr<data::SceneAsset>)>;
  using ScriptCallback
    = std::function<void(std::shared_ptr<data::ScriptAsset>)>;
  using InputMappingContextCallback
    = std::function<void(std::shared_ptr<data::InputMappingContextAsset>)>;
  using CollisionShapeCallback
    = std::function<void(std::shared_ptr<data::CollisionShapeAsset>)>;
  using PhysicsSceneCallback
    = std::function<void(std::shared_ptr<data::PhysicsSceneAsset>)>;
  using PhysicsResourceCallback
    = std::function<void(std::shared_ptr<data::PhysicsResource>)>;
  using EvictionHandler = std::function<void(const EvictionEvent&)>;

  //! RAII handle for resource eviction subscriptions.
  class EvictionSubscription {
  public:
    EvictionSubscription() noexcept = default;

    ~EvictionSubscription() noexcept { Cancel(); }

    OXYGEN_MAKE_NON_COPYABLE(EvictionSubscription)

    EvictionSubscription(EvictionSubscription&& other) noexcept
      : id_(other.id_)
      , resource_type_(other.resource_type_)
      , owner_(other.owner_)
      , alive_token_(std::move(other.alive_token_))
    {
      other.id_ = EvictionSubscriptionId {};
      other.resource_type_ = kInvalidTypeId;
      other.owner_ = nullptr;
      other.alive_token_.reset();
    }

    auto operator=(EvictionSubscription&& other) noexcept
      -> EvictionSubscription&
    {
      if (this != &other) {
        Cancel();
        id_ = other.id_;
        resource_type_ = other.resource_type_;
        owner_ = other.owner_;
        alive_token_ = std::move(other.alive_token_);
        other.id_ = EvictionSubscriptionId {};
        other.resource_type_ = kInvalidTypeId;
        other.owner_ = nullptr;
        other.alive_token_.reset();
      }
      return *this;
    }

    //! Cancel this subscription early.
    void Cancel() noexcept
    {
      if (id_ == EvictionSubscriptionId {} || !owner_) {
        return;
      }
      if (alive_token_.expired()) {
        id_ = EvictionSubscriptionId {};
        resource_type_ = kInvalidTypeId;
        owner_ = nullptr;
        return;
      }
      owner_->UnsubscribeResourceEvictions(resource_type_, id_);
      id_ = EvictionSubscriptionId {};
      resource_type_ = kInvalidTypeId;
      owner_ = nullptr;
    }

  private:
    friend class IAssetLoader;
    EvictionSubscriptionId id_;
    TypeId resource_type_ { kInvalidTypeId };
    observer_ptr<IAssetLoader> owner_ { nullptr };
    std::weak_ptr<int> alive_token_;
  };

  //! Resolve a texture descriptor by its virtual path in the mounted sources,
  //! newest mount first; a mount that deletes it hides the lower ones. An
  //! absent path returns nullopt; a non-canonical path,
  //! or a malformed or stale descriptor, throws. Call on the loader's owning
  //! thread before StartLoadTexture.
  [[nodiscard]] virtual auto ResolveTextureResourceKey(
    std::string_view virtual_path) -> std::optional<ResourceKey> = 0;

  //! Resolve a nonzero texture index in a uniquely mounted source. Missing,
  //! ambiguous sources and out-of-range indices return nullopt. The resulting
  //! identity remains reloadable while its source opening is readable. A
  //! mutable refresh revokes old reads; retained immutable generations remain
  //! readable.
  [[nodiscard]] virtual auto MakeTextureResourceKey(
    data::SourceKey source_key, data::pak::core::ResourceIndexT resource_index)
    -> std::optional<ResourceKey> = 0;

  //! The texture a loaded asset's texture field shows: the one the asset's
  //! load holds, an entry of its owning source's texture table or a texture
  //! of another source named by key; a later mount never rebinds it. A field
  //! naming a texture the load could not hold shows `ResourceKey::kError`, as
  //! the load warned; a field naming no texture returns nullopt.
  [[nodiscard]] virtual auto MakeTextureResourceKeyForAsset(
    const data::Asset& context_asset,
    data::ResourceReferenceIndex resource_index)
    -> std::optional<ResourceKey> = 0;

  //! Begin loading a texture resource and invoke `on_complete` on completion.
  virtual void StartLoadTexture(ResourceKey key, TextureCallback on_complete)
    = 0;
  virtual void StartLoadTexture(
    ResourceKey key, const LoadRequest& request, TextureCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadTexture(key, std::move(on_complete));
  }

  //! Decode a texture resource from caller-provided cooked bytes.
  virtual void StartLoadTexture(
    CookedResourceData<data::TextureResource> cooked,
    TextureCallback on_complete) = 0;
  virtual void StartLoadTexture(
    CookedResourceData<data::TextureResource> cooked,
    const LoadRequest& request, TextureCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadTexture(cooked, std::move(on_complete));
  }

  //! Begin loading a buffer resource and invoke `on_complete` on completion.
  virtual void StartLoadBuffer(ResourceKey key, BufferCallback on_complete) = 0;
  virtual void StartLoadBuffer(
    ResourceKey key, const LoadRequest& request, BufferCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadBuffer(key, std::move(on_complete));
  }

  //! Decode a buffer resource from caller-provided cooked bytes.
  virtual void StartLoadBuffer(CookedResourceData<data::BufferResource> cooked,
    BufferCallback on_complete) = 0;
  virtual void StartLoadBuffer(CookedResourceData<data::BufferResource> cooked,
    const LoadRequest& request, BufferCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadBuffer(cooked, std::move(on_complete));
  }

  //! Begin loading a material asset and invoke `on_complete` on completion.
  virtual void StartLoadMaterialAsset(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    MaterialCallback on_complete) = 0;
  virtual void StartLoadMaterialAsset(
    const data::AssetKey& key, MaterialCallback on_complete) = 0;
  virtual void StartLoadMaterialAsset(const data::AssetKey& key,
    const LoadRequest& request, MaterialCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadMaterialAsset(key, std::move(on_complete));
  }

  //! Begin loading a geometry asset and invoke `on_complete` on completion.
  virtual void StartLoadGeometryAsset(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    GeometryCallback on_complete) = 0;
  virtual void StartLoadGeometryAsset(
    const data::AssetKey& key, GeometryCallback on_complete) = 0;
  virtual void StartLoadGeometryAsset(const data::AssetKey& key,
    const LoadRequest& request, GeometryCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadGeometryAsset(key, std::move(on_complete));
  }

  //! Begin loading a scene asset and invoke `on_complete` on completion.
  virtual void StartLoadScene(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    SceneCallback on_complete) = 0;
  virtual void StartLoadScene(
    const data::AssetKey& key, SceneCallback on_complete) = 0;
  virtual void StartLoadScene(const data::AssetKey& key,
    const LoadRequest& request, SceneCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadScene(key, std::move(on_complete));
  }

  //! Loads a scene, and gives null when that fails.
  /*!
   The caller can be called off while it waits. The load then completes for
   nobody.
  */
  OXGN_CNTT_NDAPI auto LoadSceneAsync(data::AssetKey key,
    LoadRequest request = {}) -> co::Co<std::shared_ptr<data::SceneAsset>>;
  //! The same for the physics of a scene.
  OXGN_CNTT_NDAPI auto LoadPhysicsSceneAsync(
    data::AssetKey key, LoadRequest request = {})
    -> co::Co<std::shared_ptr<data::PhysicsSceneAsset>>;
  //! The same for an input mapping context, with the actions that it maps.
  OXGN_CNTT_NDAPI auto LoadInputMappingContextAsync(data::AssetKey key)
    -> co::Co<std::shared_ptr<data::InputMappingContextAsset>>;

  //! Begin loading a physics scene sidecar and invoke `on_complete` on
  //! completion.
  virtual void StartLoadPhysicsSceneAsset(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    PhysicsSceneCallback on_complete) = 0;
  virtual void StartLoadPhysicsSceneAsset(
    const data::AssetKey& key, PhysicsSceneCallback on_complete) = 0;
  virtual void StartLoadPhysicsSceneAsset(const data::AssetKey& key,
    const LoadRequest& request, PhysicsSceneCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadPhysicsSceneAsset(key, std::move(on_complete));
  }
  //! Begin loading a physics resource and invoke `on_complete` on completion.
  virtual void StartLoadPhysicsResource(
    ResourceKey key, PhysicsResourceCallback on_complete) = 0;
  virtual void StartLoadPhysicsResource(ResourceKey key,
    const LoadRequest& request, PhysicsResourceCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadPhysicsResource(key, std::move(on_complete));
  }

  //! Begin loading a script asset and invoke `on_complete` on completion.
  virtual void StartLoadScriptAsset(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    ScriptCallback on_complete) = 0;
  virtual void StartLoadScriptAsset(
    const data::AssetKey& key, ScriptCallback on_complete) = 0;
  virtual void StartLoadScriptAsset(const data::AssetKey& key,
    const LoadRequest& request, ScriptCallback on_complete)
  {
    static_cast<void>(request);
    StartLoadScriptAsset(key, std::move(on_complete));
  }

  //! Begin loading an input mapping context asset, with the input action
  //! assets it maps, and invoke `on_complete` on completion.
  virtual void StartLoadInputMappingContextAsset(
    const data::AssetKey& key, InputMappingContextCallback on_complete) = 0;

  //! Begin loading a collision shape with its prepared data, and invoke
  //! `on_complete` on completion.
  virtual void StartLoadCollisionShapeAsset(
    const data::AssetKey& key, CollisionShapeCallback on_complete) = 0;

  //! Mount a pak file for asset loading, on the calling thread: a verified
  //! mount computes the pak's CRC32 there. `PrepareMountsAsync` awaits it.
  /*!
   @throw data::CookedFormatError When the pak does not exist (`kAbsent`) or its
     bytes are refused.
   @throw std::system_error When it cannot be read otherwise.
   @throw DependencyRequirementError When the layers below it do not meet its
     requirements.
   @throw SourceKeyConflictError When another mounted source has its
     SourceKey.
  */
  virtual auto AddPakFile(const std::filesystem::path& path) -> void = 0;

  //! Mount a loose cooked content root for asset loading.
  /*!
   @throw data::CookedFormatError When the root holds no index (`kAbsent`) or
     its index is refused.
   @throw SourceKeyConflictError When another mounted source has its
     SourceKey.
  */
  virtual auto AddLooseCookedRoot(const std::filesystem::path& path) -> void
    = 0;

  //! Mount an immutable generation at the replaced source's priority.
  auto MountLooseCookedGeneration(const std::filesystem::path& path,
    std::optional<data::SourceKey> replaces = std::nullopt) -> data::SourceKey
  {
    return DoMountLooseCookedGeneration(path, replaces);
  }

  //! Exclude a generation from lookup; existing assets and loads in flight
  //! retain its storage. Returns false when no such generation is mounted.
  /*!
   @throw DependencyRequirementError When a pak mounted above it requires what
     only the generation provides; the generation stays mounted.
  */
  virtual auto RetireLooseCookedGeneration(data::SourceKey source_key) -> bool
    = 0;

  //! The requirements of the mounted loose root `source_key` on other mounts
  //! that the layers below it do not meet; empty for any other source.
  /*!
   A loose root mounts with unmet requirements, which are content being
   authored: a load of what one names fails as any missing reference does. A
   pak's unmet requirement refuses its mount instead.
  */
  [[nodiscard]] virtual auto UnmetRequirements(data::SourceKey source_key) const
    -> std::vector<FailedRequirement> = 0;

  //! Prepare a complete mount set off-thread without changing active
  //! precedence: loose cooked roots and pak files, lowest precedence first,
  //! with the engine content pak beneath them. Pak layering rules apply as for
  //! AddPakFile. The caller prevents new loads through commit; preparation owns
  //! its paths.
  [[nodiscard]] virtual auto PrepareMountsAsync(
    std::vector<ContentMount> mounts) -> co::Co<PreparedMountSet> = 0;

  //! Validate the candidate and detach old cache entries before swapping
  //! sources. Failure before the swap preserves active roots. No subscriber
  //! runs here. Retain the returned owner until peer resolvers have also
  //! switched.
  [[nodiscard]] virtual auto CommitPreparedMounts(PreparedMountSet&& prepared)
    -> MountRetirement = 0;

  //! Clear all mounted roots and pak files except the engine content pak, which
  //! stays beneath every other source. The engine pak is reopened first, so a
  //! failure to open it leaves every mount in place.
  virtual auto ClearMounts() -> void = 0;

  //! Await outstanding asset/resource reads before replacing mounted sources.
  /*!
   Must run on the owning thread while the loader is active. The caller must
   prevent new external load requests until source replacement finishes.
   Dependencies started by outstanding loads are included. Cancellation does
   not imply that reads have drained.
  */
  virtual auto WaitForPendingLoadsAsync() -> co::Co<> = 0;

  //! Clear cached assets/resources without unmounting sources.
  virtual auto TrimCache() -> void = 0;
  //! Process the routine bounded batch at engine frame start, including
  //! viewless frames.
  virtual auto ProcessPendingReleases() -> void = 0;

  //! Set runtime residency policy (budget/trim/priority defaults).
  virtual auto SetResidencyPolicy(const ResidencyPolicy& policy) -> void = 0;

  //! Read back active runtime residency policy.
  [[nodiscard]] virtual auto GetResidencyPolicy() const noexcept
    -> ResidencyPolicy = 0;

  //! Query runtime residency state from the active cache.
  [[nodiscard]] virtual auto QueryResidencyPolicyState() const
    -> ResidencyPolicyState = 0;

  //! Enumerate scene entries available from currently mounted sources.
  /*!
   Reads the mounted indexes only, never a descriptor.
  */
  [[nodiscard]] virtual auto EnumerateMountedScenes() const
    -> std::vector<MountedSceneEntry> = 0;

  //! Read the hierarchy of a mounted scene and of every scene it instances.
  /*!
   Reads only the scene descriptors, on the thread pool, through the mounts as
   they are when the read starts: no geometry, material, texture or other
   dependency is loaded and nothing is cached. Structure cannot be changed by
   an instance (instances change values only), so the hierarchy is the
   descriptors' own. An instanced scene that cannot be read, or that would
   make a cycle, is reported in `SceneHierarchy::issues` and contributes no
   nodes.

   @return The hierarchy, or none when `key` names no mounted, readable scene.
  */
  [[nodiscard]] virtual auto ReadMountedSceneHierarchyAsync(data::AssetKey key)
    -> co::Co<std::optional<SceneHierarchy>> = 0;

  //! Read the effective values of one node of a mounted scene's composition.
  /*!
   Composes the scene `key` names, as an instance of it would be, from the
   scene descriptors alone, as `ReadMountedSceneHierarchyAsync` reads them,
   and returns the values of the node `path` names: one node ID per nesting
   level, shallowest first, the first a node of the scene itself. Every change
   the scene and the scenes it instances make is applied; asset keys resolve
   to their virtual paths in the mounted content.

   @return The values, or none when `key` names no mounted, readable scene or
   `path` names no node of its composition, as below an instanced scene that
   cannot be read or that would make a cycle.
  */
  [[nodiscard]] virtual auto ReadMountedSceneNodeAsync(
    data::AssetKey key, std::vector<data::NodeId> path)
    -> co::Co<std::optional<SceneNodeValues>> = 0;

  using SceneHierarchyCallback
    = std::function<void(std::optional<SceneHierarchy>)>;
  using SceneNodeValuesCallback
    = std::function<void(std::optional<SceneNodeValues>)>;

  //! Callback bridge over `ReadMountedSceneHierarchyAsync`; the callback runs
  //! on the owning thread, with none when the read fails.
  virtual auto StartReadMountedSceneHierarchy(
    const data::AssetKey& key, SceneHierarchyCallback on_complete) -> void = 0;

  //! Callback bridge over `ReadMountedSceneNodeAsync`; the callback runs on
  //! the owning thread, with none when the read fails.
  virtual auto StartReadMountedSceneNode(const data::AssetKey& key,
    std::vector<data::NodeId> path, SceneNodeValuesCallback on_complete) -> void
    = 0;

  //! Enumerate input mapping-context entries from currently mounted sources.
  /*!
   Reads each effective context's descriptor on the thread pool. A context
   whose descriptor cannot be read is left out, with a warning.
  */
  [[nodiscard]] virtual auto EnumerateMountedInputContextsAsync()
    -> co::Co<std::vector<MountedInputContextEntry>> = 0;

  //! Enumerate mounted content sources.
  [[nodiscard]] virtual auto EnumerateMountedSources() const
    -> std::vector<MountedSourceEntry> = 0;

  //! Register content-owned commands/CVars (`cntt.*`).
  virtual auto RegisterConsoleBindings(
    observer_ptr<console::Console> console) noexcept -> void = 0;

  //! Apply content runtime CVar values at the engine-defined sync point.
  virtual auto ApplyConsoleCVars(const console::Console& console) -> void = 0;

  //! Get cached resource without triggering a load.
  //! Allocation-free inspection until the next loader mutation or suspension.
  [[nodiscard]] virtual auto PeekTexture(ResourceKey key) const
    -> observer_ptr<const data::TextureResource> = 0;

  [[nodiscard]] virtual auto GetTexture(ResourceKey key)
    -> std::shared_ptr<data::TextureResource> = 0;

  //! Get cached resource without triggering a load.
  [[nodiscard]] virtual auto GetBuffer(ResourceKey key)
    -> std::shared_ptr<data::BufferResource> = 0;

  //! Get cached asset without triggering a load.
  //! With a `context`, the asset that `context` bound when it loaded, or null
  //! when it bound none under `key`; the mounts of now play no part.
  [[nodiscard]] virtual auto GetMaterialAsset(const data::AssetKey& key,
    const data::Asset& context) -> std::shared_ptr<data::MaterialAsset> = 0;
  [[nodiscard]] virtual auto GetMaterialAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::MaterialAsset> = 0;

  //! Get cached asset without triggering a load.
  //! With a `context`, the asset that `context` bound when it loaded, or null
  //! when it bound none under `key`; the mounts of now play no part.
  [[nodiscard]] virtual auto GetGeometryAsset(const data::AssetKey& key,
    const data::Asset& context) -> std::shared_ptr<data::GeometryAsset> = 0;
  [[nodiscard]] virtual auto GetGeometryAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::GeometryAsset> = 0;

  //! Get cached asset without triggering a load.
  //! With a `context`, the asset that `context` bound when it loaded, or null
  //! when it bound none under `key`; the mounts of now play no part.
  [[nodiscard]] virtual auto GetScriptAsset(const data::AssetKey& key,
    const data::Asset& context) -> std::shared_ptr<data::ScriptAsset> = 0;
  [[nodiscard]] virtual auto GetScriptAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::ScriptAsset> = 0;
  //! Get cached script resource without triggering a load.
  [[nodiscard]] virtual auto GetScriptResource(ResourceKey key)
    -> std::shared_ptr<data::ScriptResource> = 0;
  //! Async script resource load.
  virtual auto LoadScriptResourceAsync(ResourceKey key)
    -> co::Co<std::shared_ptr<data::ScriptResource>> = 0;
  //! Build script resource key from a loaded asset's source and table index.
  [[nodiscard]] virtual auto MakeScriptResourceKeyForAsset(
    const data::Asset& context_asset,
    data::ResourceReferenceIndex resource_index)
    -> std::optional<ResourceKey> = 0;

  //! Get cached physics scene sidecar asset without triggering a load.
  [[nodiscard]] virtual auto GetPhysicsSceneAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::PhysicsSceneAsset> = 0;
  //! Get cached physics resource without triggering a load.
  [[nodiscard]] virtual auto GetPhysicsResource(ResourceKey key)
    -> std::shared_ptr<data::PhysicsResource> = 0;
  //! Async physics resource load.
  virtual auto LoadPhysicsResourceAsync(ResourceKey key)
    -> co::Co<std::shared_ptr<data::PhysicsResource>> = 0;
  //! Build physics resource key from source identity and table index.
  [[nodiscard]] virtual auto MakePhysicsResourceKey(
    data::SourceKey source_key, data::pak::core::ResourceIndexT resource_index)
    -> std::optional<ResourceKey> = 0;
  //! Build physics resource key from a loaded asset's source and table index.
  [[nodiscard]] virtual auto MakePhysicsResourceKeyForAsset(
    const data::Asset& context_asset,
    data::pak::core::ResourceIndexT resource_index)
    -> std::optional<ResourceKey> = 0;
  //! Build physics resource key from a loaded asset's source and resource
  //! asset key.
  [[nodiscard]] virtual auto MakePhysicsResourceKeyForAsset(
    const data::Asset& context_asset, const data::AssetKey& resource_asset_key)
    -> std::optional<ResourceKey> = 0;
  //! Read a collision shape, with its compound children, frozen in the
  //! context asset's bindings.
  [[nodiscard]] virtual auto ReadCollisionShapeForAsset(
    const data::Asset& context_asset,
    const data::AssetKey& shape_asset_key) const
    -> std::optional<CollisionShapeData> = 0;
  //! Read a physics material descriptor frozen in the context asset's bindings.
  [[nodiscard]] virtual auto ReadPhysicsMaterialAssetDescForAsset(
    const data::Asset& context_asset,
    const data::AssetKey& material_asset_key) const
    -> std::optional<data::pak::physics::PhysicsMaterialAssetDesc> = 0;
  //! The physics sidecar bound to a loaded scene.
  /*!
   The scene's load finds the one sidecar that targets it in the mounts the
   load captured, reading it off the owning thread, and freezes it in the
   scene's bindings; a later mount change does not alter it.

   @return The sidecar's key, or none when no sidecar targets the scene.
  */
  [[nodiscard]] virtual auto FindPhysicsSidecarAssetKeyForScene(
    const data::Asset& scene_asset) const -> std::optional<data::AssetKey> = 0;

  //! Get cached input action asset without triggering a load.
  [[nodiscard]] virtual auto GetInputActionAsset(const data::AssetKey& key,
    const data::Asset& context) -> std::shared_ptr<data::InputActionAsset> = 0;
  [[nodiscard]] virtual auto GetInputActionAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::InputActionAsset> = 0;

  //! Get cached input mapping context asset without triggering a load.
  [[nodiscard]] virtual auto GetInputMappingContextAsset(
    const data::AssetKey& key)
    -> std::shared_ptr<data::InputMappingContextAsset> = 0;

  //! Get cached collision shape if already loaded.
  [[nodiscard]] virtual auto GetCollisionShapeAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::CollisionShapeAsset> = 0;

  //! Hydrate script slots for one scripting component from the scene source.
  [[nodiscard]] virtual auto GetHydratedScriptSlots(
    const data::SceneAsset& scene_asset,
    const data::pak::scripting::ScriptingComponentRecord& component) const
    -> std::vector<HydratedScriptSlot> = 0;

  //! Check whether a texture resource is cached.
  [[nodiscard]] virtual auto HasTexture(ResourceKey key) const noexcept -> bool
    = 0;

  //! Check whether a buffer resource is cached.
  [[nodiscard]] virtual auto HasBuffer(ResourceKey key) const noexcept -> bool
    = 0;

  //! Check whether a material asset is cached.
  [[nodiscard]] virtual auto HasMaterialAsset(
    const data::AssetKey& key) const noexcept -> bool = 0;

  //! Check whether a geometry asset is cached.
  [[nodiscard]] virtual auto HasGeometryAsset(
    const data::AssetKey& key) const noexcept -> bool = 0;

  //! Check whether a script asset is cached.
  [[nodiscard]] virtual auto HasScriptAsset(
    const data::AssetKey& key) const noexcept -> bool = 0;

  //! Check whether a physics scene sidecar asset is cached.
  [[nodiscard]] virtual auto HasPhysicsSceneAsset(
    const data::AssetKey& key) const noexcept -> bool = 0;

  //! Check whether an input action asset is cached.
  [[nodiscard]] virtual auto HasInputActionAsset(
    const data::AssetKey& key) const noexcept -> bool = 0;

  //! Check whether an input mapping context asset is cached.
  [[nodiscard]] virtual auto HasInputMappingContextAsset(
    const data::AssetKey& key) const noexcept -> bool = 0;

  //! Check whether a collision shape is cached.
  [[nodiscard]] virtual auto HasCollisionShapeAsset(
    const data::AssetKey& key) const noexcept -> bool = 0;

  //! Retain residency independently of CPU-data ownership.
  [[nodiscard]] virtual auto PinResource(ResourceKey key) -> ResidencyPin = 0;
  [[nodiscard]] virtual auto PinAsset(const data::AssetKey& key) -> ResidencyPin
    = 0;

  //! Subscribe to eviction notifications for a resource or asset type.
  virtual auto SubscribeResourceEvictions(
    TypeId resource_type, EvictionHandler handler) -> EvictionSubscription = 0;

  //! Mint a synthetic texture key suitable for buffer-driven workflows.
  [[nodiscard]] virtual auto MintSyntheticTextureKey() -> ResourceKey = 0;

  //! Mint a synthetic buffer key suitable for buffer-driven workflows.
  [[nodiscard]] virtual auto MintSyntheticBufferKey() -> ResourceKey = 0;

  //! Mint a loader-owned key for caller-provided cooked script bytes.
  [[nodiscard]] virtual auto MintSyntheticScriptKey() -> ResourceKey = 0;

protected:
  //! Implements MountLooseCookedGeneration.
  virtual auto DoMountLooseCookedGeneration(const std::filesystem::path& path,
    std::optional<data::SourceKey> replaces) -> data::SourceKey = 0;

  virtual void UnsubscribeResourceEvictions(
    TypeId resource_type, EvictionSubscriptionId id) noexcept = 0;

  [[nodiscard]] auto MakeEvictionSubscription(TypeId resource_type,
    EvictionSubscriptionId id, observer_ptr<IAssetLoader> owner,
    const std::shared_ptr<int>& alive_token) -> EvictionSubscription
  {
    EvictionSubscription subscription;
    subscription.id_ = id;
    subscription.resource_type_ = resource_type;
    subscription.owner_ = owner;
    subscription.alive_token_ = alive_token;
    return subscription;
  }
};

} // namespace oxygen::content
