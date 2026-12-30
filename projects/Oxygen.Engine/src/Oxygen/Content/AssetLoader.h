//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

// The header is consumed by the C++20 editor interop; dropping the empty
// lambda parameter list before specifiers needs C++23.
// NOLINTBEGIN(readability-redundant-lambda-parameter-list)

#include <atomic>
#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <Oxygen/Base/EnumIndexedArray.h>
#include <Oxygen/Base/Finally.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/TypeErased.h>
#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Content/ContentId.h>
#include <Oxygen/Content/ContentMounts.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/LoaderFunctions.h>
#include <Oxygen/Content/OperationCancelledException.h>
#include <Oxygen/Content/PakFile.h>
#include <Oxygen/Content/ResidencyPin.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Content/api_export.h>
#include <Oxygen/Core/AnyCache.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/RefCountedEviction.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/CollisionShapeAsset.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/InputActionAsset.h>
#include <Oxygen/Data/InputMappingContextAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/ScriptResource.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/Engine/Scripting/ScriptBytecodeBlob.h>
#include <Oxygen/OxCo/Awaitables.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/LiveObject.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Shared.h>
#include <Oxygen/OxCo/ThreadPool.h>

namespace asio {
class io_context;
} // namespace asio

namespace oxygen::serio {
class IoDriver;
} // namespace oxygen::serio

namespace oxygen::content {

namespace internal {
  class ContentIdentityRegistry;
  class ContentReleaseQueue;
  class ContentBindingBuilder;
  class ContentBindingBundle;
  class ContentSourceView;
  struct ContentAcquisition;
  struct SharedContentResult;
  class EvictionRegistry;
  class InFlightOperationTable;
  class PayloadBudget;
  struct PhysicsBindings;
  struct BoundPhysicsResource;
  class ResourceLoadPipeline;
  class ScriptQueryService;
  class IContentSource;
  struct ResourceRef;
  struct DependencyCollector;
} // namespace internal

//! Configuration and tuning parameters for AssetLoader.
/*!
 Provides construction-time configuration for AssetLoader. This keeps the
 runtime API surface minimal while allowing the engine to inject platform
 services (e.g. an async thread pool) and tune loader behavior.

 @note All fields are optional; unspecified fields use default behavior.
*/
struct AssetLoaderConfig final {
  //! Thread pool used for coroutine-based async load tasks.
  /*!
   When set, AssetLoader will schedule blocking IO and CPU decode work on
   this pool.

     @note Async load APIs require a thread pool. If unset, async loads fail
       fast rather than falling back to synchronous work.
  */
  observer_ptr<co::ThreadPool> thread_pool;

  //! The loop the loader's coroutines run on, which completes their IO.
  /*!
   When set, mounted sources open their payload files through an IO driver
   bound to it, and loads await payload reads without blocking the loop.
   Without it, awaited payload reads block the loop thread for each read: a
   unit test's loop or a tool, never the engine.
  */
  observer_ptr<asio::io_context> io_context;

  //! The payload bytes loads may hold in flight, read but not yet taken by
  //! their resources.
  /*!
   A load waits, in arrival order, until its payload fits; a payload larger
   than the budget loads alone.
  */
  uint64_t payload_budget_bytes { 256ULL * 1024ULL * 1024ULL };

  //! Enforce that offline loads must not perform GPU work.
  /*!
   When true, AssetLoader propagates a strict offline policy to loader
   functions via LoaderContext. Loaders must honor this by avoiding any GPU
    side effects when `context.work_offline` is true.

   @note Defaults to false (online).
  */
  bool work_offline { false };

  //! Enable hash-based integrity verification when mounting content sources.
  /*!
   When true, AssetLoader will ask mounted content sources to verify their
   integrity hashes (e.g. PAK CRC32, loose cooked SHA-256) during mount.

   @note Defaults to false to avoid the potentially expensive full-file hashing
     of large resource blobs during development.
  */
  bool verify_content_hashes { false };

  //! Path resolution service used for mapping disk changes to script assets
  //! and for locating the engine content pak; without the pak, `/Engine`
  //! assets are unavailable.
  std::optional<PathFinder> path_finder;

  //! Runtime residency policy (budget/trim/default-priority).
  ResidencyPolicy residency_policy {};
};

class AssetLoader : public oxygen::co::LiveObject, public IAssetLoader {
public:
  using IAssetLoader::BufferCallback;
  using IAssetLoader::EvictionHandler;
  using IAssetLoader::EvictionSubscription;
  using IAssetLoader::GeometryCallback;
  using IAssetLoader::MaterialCallback;
  using IAssetLoader::PhysicsSceneCallback;
  using IAssetLoader::SceneCallback;
  using IAssetLoader::ScriptCallback;
  using IAssetLoader::TextureCallback;

  enum class TypedLoadMetric : uint8_t {
    kFirst = 0,
    kRequests = kFirst,
    kCacheHits = 1,
    kCacheMisses = 2,
    kTasksDeduped = 3,
    kTasksSpawned = 4,
    kErrDecode = 5,
    kErrTypeMismatch = 6,
    kErrRetryFailed = 7,
    kErrCanceled = 8,
    kCount = 9,
  };
  enum class LoadTelemetryEvent : uint8_t {
    kFirst = 0,
    kRequest = kFirst,
    kCacheHit = 1,
    kCacheMiss = 2,
    kTasksDeduped = 3,
    kTasksSpawned = 4,
    kDecodeFailure = 5,
    kTypeMismatch = 6,
    kStoreRetryFailure = 7,
    kCancellation = 8,
    kCount = 9,
  };
  using TypedLoadTelemetry
    = oxygen::EnumIndexedArray<TypedLoadMetric, uint64_t>;

  struct InFlightTelemetry final {
    uint64_t find_calls { 0 };
    uint64_t find_hits { 0 };
    uint64_t insert_calls { 0 };
    uint64_t erase_calls { 0 };
    uint64_t clear_calls { 0 };
    std::size_t active_type_buckets { 0 };
    std::size_t active_operations { 0 };
  };

  struct TelemetryStats final {
    bool telemetry_enabled { true };

    struct PressureTelemetry final {
      uint64_t events_total { 0 };
      uint64_t events_forced { 0 };
      uint64_t events_soft { 0 };
      uint64_t resource_store_failed { 0 };
      uint64_t resource_store_over_budget { 0 };
      uint64_t asset_store_failed { 0 };
      uint64_t asset_store_succeeded { 0 };
    };

    struct TrimTelemetry final {
      uint64_t manual_attempts { 0 };
      uint64_t auto_attempts { 0 };
      uint64_t reclaimed_items { 0 };
      uint64_t reclaimed_bytes { 0 };
      uint64_t blocked_total { 0 };
      uint64_t pruned_live_branches { 0 };
      uint64_t blocked_priority_roots { 0 };
      uint64_t orphan_resources { 0 };
    };

    struct EvictionTelemetry final {
      uint64_t on_refcount_zero { 0 };
      uint64_t on_trim { 0 };
      uint64_t on_clear { 0 };
      uint64_t on_shutdown { 0 };
    };

    struct CacheTelemetry final {
      std::size_t entries { 0 };
      uint64_t consumed_budget { 0 };
      std::size_t checked_out_items { 0 };
      bool over_budget { false };
    };

    TypedLoadTelemetry material_assets {};
    TypedLoadTelemetry geometry_assets {};
    TypedLoadTelemetry scene_assets {};
    TypedLoadTelemetry physics_scene_assets {};
    TypedLoadTelemetry script_assets {};
    TypedLoadTelemetry input_action_assets {};
    TypedLoadTelemetry input_mapping_context_assets {};
    TypedLoadTelemetry collision_shape_assets {};

    TypedLoadTelemetry texture_resources {};
    TypedLoadTelemetry buffer_resources {};
    TypedLoadTelemetry script_resources {};
    TypedLoadTelemetry physics_resources {};

    PressureTelemetry pressure {};
    TrimTelemetry trim {};
    EvictionTelemetry eviction {};
    CacheTelemetry cache {};

    InFlightTelemetry in_flight {};
  };

  //! LiveObject contract
  OXGN_CNTT_NDAPI auto ActivateAsync(co::TaskStarted<> started)
    -> co::Co<> override;

  OXGN_CNTT_API void Run() override;

  OXGN_CNTT_API void Stop() override;

  OXGN_CNTT_NDAPI auto IsRunning() const -> bool override;

  //! Engine-only capability token is required for construction.
  OXGN_CNTT_API explicit AssetLoader(
    engine::EngineTag tag, const AssetLoaderConfig& config = {});
  OXGN_CNTT_API ~AssetLoader() override;

  OXYGEN_MAKE_NON_COPYABLE(AssetLoader)
  OXYGEN_MAKE_NON_MOVABLE(AssetLoader)

  OXGN_CNTT_API auto AddPakFile(const std::filesystem::path& path)
    -> void override;

  OXGN_CNTT_API auto AddLooseCookedRoot(const std::filesystem::path& path)
    -> void override;
  OXGN_CNTT_NDAPI auto BeginLoadScope() -> ContentLoadScope override;
  OXGN_CNTT_NDAPI auto GetLoadCounts() const noexcept -> LoadCounts override;

  OXGN_CNTT_API auto RetireLooseCookedGeneration(data::SourceKey source_key)
    -> bool override;
  OXGN_CNTT_NDAPI auto UnmetRequirements(data::SourceKey source_key) const
    -> std::vector<FailedRequirement> override;

  OXGN_CNTT_NDAPI auto PrepareMountsAsync(std::vector<ContentMount> mounts)
    -> co::Co<PreparedMountSet> override;
  OXGN_CNTT_NDAPI auto CommitPreparedMounts(PreparedMountSet&& prepared)
    -> MountRetirement override;

  //! Enable/disable hash verification for future mounts.
  /*!
   Controls whether newly mounted content sources verify integrity hashes.

   @note This does not retroactively re-verify already mounted sources.
    @note This is primarily intended for tooling and examples; production code
      should typically configure this via engine/service config.
  */
  OXGN_CNTT_API auto SetVerifyContentHashes(bool enable) -> void;

  OXGN_CNTT_NDAPI auto VerifyContentHashesEnabled() const noexcept -> bool;

  //! Clear all mounted roots and pak files except the engine content pak.
  OXGN_CNTT_API auto ClearMounts() -> void override;
  //! Drain started awaitable loads and accepted callback loads through
  //! publication and callback completion, including callback-enqueued work.
  OXGN_CNTT_API auto WaitForPendingLoadsAsync() -> co::Co<> override;
  //! Clear cached assets/resources without unmounting sources.
  OXGN_CNTT_API auto TrimCache() -> void override;
  OXGN_CNTT_API auto ProcessPendingReleases() -> void override;
  OXGN_CNTT_API auto SetResidencyPolicy(const ResidencyPolicy& policy)
    -> void override;
  [[nodiscard]] OXGN_CNTT_NDAPI auto GetResidencyPolicy() const noexcept
    -> ResidencyPolicy override;
  [[nodiscard]] OXGN_CNTT_NDAPI auto QueryResidencyPolicyState() const
    -> ResidencyPolicyState override;
  OXGN_CNTT_NDAPI auto EnumerateMountedScenes() const
    -> std::vector<IAssetLoader::MountedSceneEntry> override;
  OXGN_CNTT_NDAPI auto ReadMountedSceneHierarchyAsync(data::AssetKey key)
    -> co::Co<std::optional<IAssetLoader::SceneHierarchy>> override;
  OXGN_CNTT_NDAPI auto ReadMountedSceneNodeAsync(
    data::AssetKey key, std::vector<data::NodeId> path)
    -> co::Co<std::optional<IAssetLoader::SceneNodeValues>> override;
  OXGN_CNTT_API auto StartReadMountedSceneHierarchy(const data::AssetKey& key,
    SceneHierarchyCallback on_complete) -> void override;
  OXGN_CNTT_API auto StartReadMountedSceneNode(const data::AssetKey& key,
    std::vector<data::NodeId> path, SceneNodeValuesCallback on_complete)
    -> void override;
  OXGN_CNTT_NDAPI auto EnumerateMountedInputContextsAsync()
    -> co::Co<std::vector<IAssetLoader::MountedInputContextEntry>> override;
  OXGN_CNTT_NDAPI auto EnumerateMountedSources() const
    -> std::vector<IAssetLoader::MountedSourceEntry> override;
  OXGN_CNTT_API auto RegisterConsoleBindings(
    observer_ptr<console::Console> console) noexcept -> void override;
  OXGN_CNTT_API auto RegisterCommands(
    observer_ptr<commands::CommandRegistry> registry) noexcept -> void;
  OXGN_CNTT_API auto ApplyConsoleCVars(const console::Console& console)
    -> void override;
  [[nodiscard]] OXGN_CNTT_NDAPI auto GetTelemetryStats() const
    -> TelemetryStats;
  OXGN_CNTT_API auto ResetTelemetryStats() noexcept -> void;
  OXGN_CNTT_API auto SetTelemetryEnabled(bool enabled) -> void;
  [[nodiscard]] OXGN_CNTT_NDAPI auto IsTelemetryEnabled() const noexcept
    -> bool;

  //=== Asset Loading ===-----------------------------------------------------//

  //! Coroutine-based asset load by AssetKey.
  /*!
   Async-only API for assets.

   @tparam T The asset type (must satisfy IsTyped)
   @param key The asset key to load
   @return Shared pointer to the asset, or nullptr if not found

  */
  template <IsTyped T>
  auto LoadAssetAsync(data::AssetKey key) -> co::Co<std::shared_ptr<T>>
  {
    // Non-canonical convenience overload for call sites that do not classify
    // request intent/priority. Canonical execution uses the request-aware
    // overload.
    co_return co_await LoadAssetAsync<T>(key, LoadRequest {});
  }

  template <IsTyped T>
  auto LoadAssetAsync(data::AssetKey key, LoadRequest request)
    -> co::Co<std::shared_ptr<T>>
  {
    co_return co_await ExecuteAssetLoadAsync<T>(key, std::nullopt, request);
  }

  //! Read exactly this source, including a retained retired generation.
  template <IsTyped T>
  auto LoadAssetAsync(data::AssetKey key, data::SourceKey source_key,
    LoadRequest request = {}) -> co::Co<std::shared_ptr<T>>
  {
    request = AdmitAssetRequest(std::move(request));
    const auto source_id = ResolveScopedRoot(key, source_key, request.scope);
    if (!source_id) {
      co_return nullptr;
    }
    co_return co_await ExecuteAssetLoadAsync<T>(key, source_id, request);
  }

  //! Start an async asset load and invoke a callback on completion.
  /*!
   This is the callback bridge for non-coroutine callers.

   @tparam T The asset type (must satisfy IsTyped)
   @param key The asset key to load
   @param on_complete Callback invoked on the owning thread with the loaded
     asset (or nullptr on failure).
  */
  template <IsTyped T>
  void StartLoadAsset(const data::AssetKey& key,
    std::function<void(std::shared_ptr<T>)> on_complete)
  {
    // Non-canonical convenience wrapper for callers that do not pass an
    // explicit request classification. Canonical path is request-aware.
    StartLoadAsset<T>(key, LoadRequest {}, std::move(on_complete));
  }

  template <IsTyped T>
  void StartLoadAsset(const data::AssetKey& key, LoadRequest request,
    std::function<void(std::shared_ptr<T>)> on_complete)
  {
    StartAssetLoad<T>(
      key, std::nullopt, std::move(request), std::move(on_complete));
  }

  template <IsTyped T>
  void StartLoadAsset(const data::AssetKey& key, data::SourceKey source_key,
    LoadRequest request, std::function<void(std::shared_ptr<T>)> on_complete)
  {
    StartAssetLoad<T>(
      key, source_key, std::move(request), std::move(on_complete));
  }

  //! Acquire a cached asset. Each returned pointer owns one request usage.
  template <IsTyped T>
  auto GetAsset(const data::AssetKey& key) -> std::shared_ptr<T>
  {
    const auto identity = ResolveAssetIdentityForKey(key);
    return identity ? As<T>(AcquireCached(
                        T::ClassTypeId(), ContentId { identity->cache_key }))
                    : nullptr;
  }

  //! Acquire the parent's bound publication, including after cache
  //! invalidation.
  template <IsTyped T>
  auto GetAsset(const data::AssetKey& key, const data::Asset& context)
    -> std::shared_ptr<T>
  {
    return As<T>(AcquireBoundAsset(T::ClassTypeId(), key, context));
  }

  //! Borrow until the next loader mutation or suspension; creates no control.
  template <IsTyped T>
  auto PeekAsset(const data::AssetKey& key) const -> observer_ptr<const T>
  {
    AssertOwningThread();
    const auto identity = ResolveAssetIdentityForKey(key);
    return observer_ptr<const T> {
      identity ? content_cache_.Peek<T>(identity->cache_key).get() : nullptr,
    };
  }

  //! Check if asset is loaded in cache
  /*!
   Checks whether an asset is currently loaded in the cache.

   @tparam T The asset type (must satisfy IsTyped)
   @param key The asset key to check
   @return True if asset is cached, false otherwise

   @note Does not trigger loading or affect reference count
   @see LoadAssetAsync, GetAsset
  */
  template <IsTyped T> auto HasAsset(const data::AssetKey& key) const -> bool
  {
    const auto identity = ResolveAssetIdentityForKey(key);
    if (!identity.has_value()) {
      return false;
    }
    return content_cache_.Contains<T>(identity->cache_key);
  }

  OXGN_CNTT_NDAPI auto PinAsset(const data::AssetKey& key)
    -> ResidencyPin override;

  //! Subscribe to resource eviction notifications for a resource type.
  OXGN_CNTT_API auto SubscribeResourceEvictions(TypeId resource_type,
    EvictionHandler handler) -> EvictionSubscription override;

  //=== Resource Loading =====================================================//

  //! Intern a resource locator in an exact mounted PAK opening.
  //! Repeated requests reuse the same ID. New locators may allocate; refreshed
  //! openings always receive different IDs. Call on the loader's owner thread.
  template <PakResource T>
  auto MakeResourceKey(const PakFile& pak_file,
    data::pak::core::ResourceIndexT resource_index) -> ResourceKey
  {
    AssertOwningThread();
    auto pak_index = GetPakIndex(pak_file);
    auto resource_type_index
      = static_cast<uint16_t>(IndexOf<T, ResourceTypeList>::value);
    return InternResourceKey(pak_index, resource_type_index, resource_index);
  }

  //! Coroutine-based resource load by source-aware ResourceKey.
  //! Non-canonical convenience overload: for callers without explicit request
  //! classification. Canonical load path is request-aware.
  template <PakResource T>
  auto LoadResourceAsync(ResourceKey key) -> co::Co<std::shared_ptr<T>>;
  template <PakResource T>
  auto LoadResourceAsync(ResourceKey key, LoadRequest request)
    -> co::Co<std::shared_ptr<T>>;

  //! Coroutine-based resource decode from caller-provided cooked bytes.
  template <PakResource T>
  auto LoadResourceAsync(CookedResourceData<T> cooked)
    -> co::Co<std::shared_ptr<T>>
  {
    // Non-canonical convenience overload for cooked payload callers without
    // explicit request classification. Canonical load path is request-aware.
    co_return co_await LoadResourceAsync<T>(cooked, LoadRequest {});
  }

  template <PakResource T>
  auto LoadResourceAsync(CookedResourceData<T> cooked, LoadRequest request)
    -> co::Co<std::shared_ptr<T>>
  {
    auto decoded = co_await LoadResourceAsyncFromCookedErased(
      T::ClassTypeId(), cooked.key, cooked.bytes, request);
    co_return As<T>(decoded);
  }

  //! Coroutine-based convenience for texture loads.
  /*!
    Async-only API: returns the CPU-side decoded `TextureResource` on
    completion (or `nullptr` on failure). Implementations must not perform
    GPU work; GPU creation and upload belongs to the renderer.
  */
  OXGN_CNTT_API auto LoadTextureAsync(ResourceKey key)
    -> co::Co<std::shared_ptr<data::TextureResource>>;

  //! Coroutine-based convenience for decoding a texture from cooked bytes.
  OXGN_CNTT_API auto LoadTextureAsync(
    CookedResourceData<data::TextureResource> cooked)
    -> co::Co<std::shared_ptr<data::TextureResource>>;

  //! Convenience: schedule a texture load on the loader nursery and invoke
  //! `on_complete` on the engine thread when the CPU-side payload is ready.
  /*! Deprecated: prefer co_awaiting `LoadTextureAsync` directly when
      possible. This helper simply starts a coroutine inside the loader's
      nursery and will invoke the callback when complete. */
  OXGN_CNTT_API void StartLoadTexture(
    ResourceKey key, TextureCallback on_complete) override
  {
    // Non-canonical convenience wrapper for callers that do not classify load
    // intent/priority. Canonical path is the request-aware overload below.
    StartLoadTexture(key, LoadRequest {}, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadTexture(ResourceKey key,
    const LoadRequest& request, TextureCallback on_complete) override
  {
    StartLoadResource<data::TextureResource>(
      key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadTexture(
    CookedResourceData<data::TextureResource> cooked,
    TextureCallback on_complete) override
  {
    // Non-canonical convenience wrapper for callers that do not classify load
    // intent/priority. Canonical path is the request-aware overload below.
    StartLoadTexture(cooked, LoadRequest {}, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadTexture(
    CookedResourceData<data::TextureResource> cooked,
    const LoadRequest& request, TextureCallback on_complete) override
  {
    StartLoadResource<data::TextureResource>(
      cooked, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadBuffer(
    ResourceKey key, BufferCallback on_complete) override
  {
    // Non-canonical convenience wrapper for callers that do not classify load
    // intent/priority. Canonical path is the request-aware overload below.
    StartLoadBuffer(key, LoadRequest {}, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadBuffer(ResourceKey key,
    const LoadRequest& request, BufferCallback on_complete) override
  {
    StartLoadResource<data::BufferResource>(
      key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadBuffer(
    CookedResourceData<data::BufferResource> cooked,
    BufferCallback on_complete) override
  {
    // Non-canonical convenience wrapper for callers that do not classify load
    // intent/priority. Canonical path is the request-aware overload below.
    StartLoadBuffer(cooked, LoadRequest {}, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadBuffer(
    CookedResourceData<data::BufferResource> cooked, const LoadRequest& request,
    BufferCallback on_complete) override
  {
    StartLoadResource<data::BufferResource>(
      cooked, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadPhysicsResource(
    ResourceKey key, PhysicsResourceCallback on_complete) override
  {
    // Non-canonical convenience wrapper for callers that do not classify load
    // intent/priority. Canonical path is the request-aware overload below.
    StartLoadPhysicsResource(key, LoadRequest {}, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadPhysicsResource(ResourceKey key,
    const LoadRequest& request, PhysicsResourceCallback on_complete) override
  {
    StartLoadResource<data::PhysicsResource>(
      key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadMaterialAsset(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    MaterialCallback on_complete) override
  {
    StartLoadAsset<data::MaterialAsset>(
      key, source_key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadMaterialAsset(
    const data::AssetKey& key, MaterialCallback on_complete) override
  {
    StartLoadAsset<data::MaterialAsset>(key, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadMaterialAsset(const data::AssetKey& key,
    const LoadRequest& request, MaterialCallback on_complete) override
  {
    StartLoadAsset<data::MaterialAsset>(key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadGeometryAsset(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    GeometryCallback on_complete) override
  {
    StartLoadAsset<data::GeometryAsset>(
      key, source_key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadGeometryAsset(
    const data::AssetKey& key, GeometryCallback on_complete) override
  {
    StartLoadAsset<data::GeometryAsset>(key, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadGeometryAsset(const data::AssetKey& key,
    const LoadRequest& request, GeometryCallback on_complete) override
  {
    StartLoadAsset<data::GeometryAsset>(key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadScene(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    SceneCallback on_complete) override
  {
    StartLoadAsset<data::SceneAsset>(
      key, source_key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadScene(
    const data::AssetKey& key, SceneCallback on_complete) override
  {
    StartLoadAsset<data::SceneAsset>(key, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadScene(const data::AssetKey& key,
    const LoadRequest& request, SceneCallback on_complete) override
  {
    StartLoadAsset<data::SceneAsset>(key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadPhysicsSceneAsset(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    PhysicsSceneCallback on_complete) override
  {
    StartLoadAsset<data::PhysicsSceneAsset>(
      key, source_key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadPhysicsSceneAsset(
    const data::AssetKey& key, PhysicsSceneCallback on_complete) override
  {
    StartLoadAsset<data::PhysicsSceneAsset>(key, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadPhysicsSceneAsset(const data::AssetKey& key,
    const LoadRequest& request, PhysicsSceneCallback on_complete) override
  {
    StartLoadAsset<data::PhysicsSceneAsset>(
      key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadScriptAsset(const data::AssetKey& key,
    data::SourceKey source_key, const LoadRequest& request,
    ScriptCallback on_complete) override
  {
    StartLoadAsset<data::ScriptAsset>(
      key, source_key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadScriptAsset(
    const data::AssetKey& key, ScriptCallback on_complete) override
  {
    StartLoadAsset<data::ScriptAsset>(key, std::move(on_complete));
  }
  OXGN_CNTT_API void StartLoadScriptAsset(const data::AssetKey& key,
    const LoadRequest& request, ScriptCallback on_complete) override
  {
    StartLoadAsset<data::ScriptAsset>(key, request, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadInputMappingContextAsset(
    const data::AssetKey& key, InputMappingContextCallback on_complete) override
  {
    StartLoadAsset<data::InputMappingContextAsset>(key, std::move(on_complete));
  }

  OXGN_CNTT_API void StartLoadCollisionShapeAsset(
    const data::AssetKey& key, CollisionShapeCallback on_complete) override
  {
    StartLoadAsset<data::CollisionShapeAsset>(key, std::move(on_complete));
  }

  //! Start an async resource load and invoke a callback on completion.
  /*!
   This is the callback bridge for non-coroutine callers.

   @tparam T The resource type (must satisfy PakResource)
   @param key The resource key to load
   @param on_complete Callback invoked on the owning thread with the loaded
     resource (or nullptr on failure).
  */
  template <PakResource T>
  void StartLoadResource(
    ResourceKey key, std::function<void(std::shared_ptr<T>)> on_complete)
  {
    // Non-canonical convenience wrapper for callers that do not classify load
    // intent/priority. Canonical path is the request-aware overload below.
    StartLoadResource<T>(key, LoadRequest {}, std::move(on_complete));
  }

  template <PakResource T>
  void StartLoadResource(ResourceKey key, const LoadRequest& request,
    std::function<void(std::shared_ptr<T>)> on_complete)
  {
    AssertOwningThread();
    if (!nursery_) {
      throw std::runtime_error(
        "AssetLoader must be activated before StartLoadResource");
    }
    if (!thread_pool_) {
      throw std::runtime_error(
        "AssetLoader requires a thread pool for StartLoadResource");
    }

    const auto origin = ResolveResourceSource(key);
    const auto epoch = releases_;
    EnsureLoadEpoch(epoch);
    BeginAcceptedLoad();
    auto completion = Finally([this]() noexcept -> auto { EndAcceptedLoad(); });
    nursery_->Start(
      [this, key, request, origin, epoch, completion = std::move(completion),
        on_complete = std::move(on_complete)]() mutable -> co::Co<> {
        static_cast<void>(completion);
        static_cast<void>(origin);
        std::shared_ptr<T> result;
        try {
          EnsureLoadEpoch(epoch);
          // Not cancelled, so that the callback is always called.
          result
            = co_await co::NonCancellable(LoadResourceAsync<T>(key, request));
        } catch (const std::exception& e) {
          LOG_F(ERROR, "StartLoadResource failed: {}", e.what());
        }
        on_complete(std::move(result));
        co_return;
      });
  }

  //! Start a cooked-bytes resource decode and invoke a callback.
  /*!
   This is the callback bridge for non-coroutine callers.

   @tparam T The resource type (must satisfy PakResource).
   @param cooked Cooked payload plus cache identity.
   @param on_complete Callback invoked on the owning thread with the decoded
     resource (or nullptr on failure).
  */
  template <PakResource T>
  void StartLoadResource(CookedResourceData<T> cooked,
    std::function<void(std::shared_ptr<T>)> on_complete)
  {
    // Non-canonical convenience wrapper for callers that do not classify load
    // intent/priority. Canonical path is the request-aware overload below.
    StartLoadResource<T>(cooked, LoadRequest {}, std::move(on_complete));
  }

  template <PakResource T>
  void StartLoadResource(CookedResourceData<T> cooked,
    const LoadRequest& request,
    std::function<void(std::shared_ptr<T>)> on_complete)
  {
    AssertOwningThread();
    if (!nursery_) {
      throw std::runtime_error(
        "AssetLoader must be activated before StartLoadResource (cooked)");
    }
    if (!thread_pool_) {
      throw std::runtime_error(
        "AssetLoader requires a thread pool for StartLoadResource (cooked)");
    }

    const auto epoch = releases_;
    EnsureLoadEpoch(epoch);
    BeginAcceptedLoad();
    auto completion = Finally([this]() noexcept -> auto { EndAcceptedLoad(); });
    nursery_->Start(
      [this, epoch, key = cooked.key,
        bytes = std::vector<uint8_t>(cooked.bytes.begin(), cooked.bytes.end()),
        request, completion = std::move(completion),
        on_complete = std::move(on_complete)]() mutable -> co::Co<> {
        static_cast<void>(completion);
        std::shared_ptr<T> result;
        try {
          EnsureLoadEpoch(epoch);
          std::span<const uint8_t> span(bytes.data(), bytes.size());
          // Not cancelled, so that the callback is always called.
          result = co_await co::NonCancellable(LoadResourceAsync<T>(
            CookedResourceData<T> {
              .key = key,
              .bytes = span,
            },
            request));
        } catch (const std::exception& e) {
          LOG_F(ERROR, "StartLoadResource (cooked) failed: {}", e.what());
        }
        on_complete(std::move(result));
        co_return;
      });
  }

  [[nodiscard]] auto PeekTexture(ResourceKey key) const
    -> observer_ptr<const data::TextureResource> override
  {
    return PeekResource<data::TextureResource>(key);
  }

  [[nodiscard]] auto GetTexture(ResourceKey key)
    -> std::shared_ptr<data::TextureResource> override
  {
    return GetResource<data::TextureResource>(key);
  }

  [[nodiscard]] auto GetBuffer(ResourceKey key)
    -> std::shared_ptr<data::BufferResource> override
  {
    return GetResource<data::BufferResource>(key);
  }

  [[nodiscard]] auto GetMaterialAsset(const data::AssetKey& key,
    const data::Asset& context) -> std::shared_ptr<data::MaterialAsset> override
  {
    return GetAsset<data::MaterialAsset>(key, context);
  }

  [[nodiscard]] auto GetMaterialAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::MaterialAsset> override
  {
    return GetAsset<data::MaterialAsset>(key);
  }

  [[nodiscard]] auto GetGeometryAsset(const data::AssetKey& key,
    const data::Asset& context) -> std::shared_ptr<data::GeometryAsset> override
  {
    return GetAsset<data::GeometryAsset>(key, context);
  }

  [[nodiscard]] auto GetGeometryAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::GeometryAsset> override
  {
    return GetAsset<data::GeometryAsset>(key);
  }

  [[nodiscard]] auto GetScriptAsset(const data::AssetKey& key,
    const data::Asset& context) -> std::shared_ptr<data::ScriptAsset> override
  {
    return GetAsset<data::ScriptAsset>(key, context);
  }

  [[nodiscard]] auto GetScriptAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::ScriptAsset> override
  {
    return GetAsset<data::ScriptAsset>(key);
  }
  [[nodiscard]] auto GetScriptResource(ResourceKey key)
    -> std::shared_ptr<data::ScriptResource> override
  {
    return GetResource<data::ScriptResource>(key);
  }
  auto LoadScriptResourceAsync(ResourceKey key)
    -> co::Co<std::shared_ptr<data::ScriptResource>> override
  {
    co_return co_await LoadResourceAsync<data::ScriptResource>(key);
  }
  OXGN_CNTT_NDAPI auto MakeScriptResourceKeyForAsset(
    const data::Asset& context_asset,
    data::ResourceReferenceIndex resource_index)
    -> std::optional<ResourceKey> override;
  OXGN_CNTT_NDAPI auto MakeTextureResourceKey(
    data::SourceKey source_key, data::pak::core::ResourceIndexT resource_index)
    -> std::optional<ResourceKey> override;
  OXGN_CNTT_NDAPI auto MakeTextureResourceKeyForAsset(
    const data::Asset& context_asset,
    data::ResourceReferenceIndex resource_index)
    -> std::optional<ResourceKey> override;
  OXGN_CNTT_NDAPI auto ResolveTextureResourceKey(std::string_view virtual_path)
    -> std::optional<ResourceKey> override;

  [[nodiscard]] auto GetPhysicsSceneAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::PhysicsSceneAsset> override
  {
    return GetAsset<data::PhysicsSceneAsset>(key);
  }

  [[nodiscard]] auto GetPhysicsResource(ResourceKey key)
    -> std::shared_ptr<data::PhysicsResource> override
  {
    return GetResource<data::PhysicsResource>(key);
  }

  auto LoadPhysicsResourceAsync(ResourceKey key)
    -> co::Co<std::shared_ptr<data::PhysicsResource>> override
  {
    co_return co_await LoadResourceAsync<data::PhysicsResource>(key);
  }

  OXGN_CNTT_NDAPI auto MakePhysicsResourceKey(
    data::SourceKey source_key, data::pak::core::ResourceIndexT resource_index)
    -> std::optional<ResourceKey> override;
  OXGN_CNTT_NDAPI auto MakePhysicsResourceKeyForAsset(
    const data::Asset& context_asset,
    data::pak::core::ResourceIndexT resource_index)
    -> std::optional<ResourceKey> override;
  OXGN_CNTT_NDAPI auto MakePhysicsResourceKeyForAsset(
    const data::Asset& context_asset, const data::AssetKey& resource_asset_key)
    -> std::optional<ResourceKey> override;
  OXGN_CNTT_NDAPI auto ReadCollisionShapeForAsset(
    const data::Asset& context_asset,
    const data::AssetKey& shape_asset_key) const
    -> std::optional<CollisionShapeData> override;
  OXGN_CNTT_NDAPI auto ReadPhysicsMaterialAssetDescForAsset(
    const data::Asset& context_asset,
    const data::AssetKey& material_asset_key) const
    -> std::optional<data::pak::physics::PhysicsMaterialAssetDesc> override;
  OXGN_CNTT_NDAPI auto FindPhysicsSidecarAssetKeyForScene(
    const data::Asset& scene_asset) const
    -> std::optional<data::AssetKey> override;

  [[nodiscard]] auto GetInputActionAsset(
    const data::AssetKey& key, const data::Asset& context)
    -> std::shared_ptr<data::InputActionAsset> override
  {
    return GetAsset<data::InputActionAsset>(key, context);
  }

  [[nodiscard]] auto GetInputActionAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::InputActionAsset> override
  {
    return GetAsset<data::InputActionAsset>(key);
  }

  [[nodiscard]] auto GetInputMappingContextAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::InputMappingContextAsset> override
  {
    return GetAsset<data::InputMappingContextAsset>(key);
  }

  [[nodiscard]] auto GetCollisionShapeAsset(const data::AssetKey& key)
    -> std::shared_ptr<data::CollisionShapeAsset> override
  {
    return GetAsset<data::CollisionShapeAsset>(key);
  }

  OXGN_CNTT_NDAPI auto GetHydratedScriptSlots(
    const data::SceneAsset& scene_asset,
    const data::pak::scripting::ScriptingComponentRecord& component) const
    -> std::vector<IAssetLoader::HydratedScriptSlot> override;

  [[nodiscard]] auto HasTexture(ResourceKey key) const noexcept -> bool override
  {
    return HasResource<data::TextureResource>(key);
  }

  [[nodiscard]] auto HasBuffer(ResourceKey key) const noexcept -> bool override
  {
    return HasResource<data::BufferResource>(key);
  }

  [[nodiscard]] auto HasMaterialAsset(const data::AssetKey& key) const noexcept
    -> bool override
  {
    return HasAsset<data::MaterialAsset>(key);
  }

  [[nodiscard]] auto HasGeometryAsset(const data::AssetKey& key) const noexcept
    -> bool override
  {
    return HasAsset<data::GeometryAsset>(key);
  }

  [[nodiscard]] auto HasScriptAsset(const data::AssetKey& key) const noexcept
    -> bool override
  {
    return HasAsset<data::ScriptAsset>(key);
  }

  [[nodiscard]] auto HasPhysicsSceneAsset(
    const data::AssetKey& key) const noexcept -> bool override
  {
    return HasAsset<data::PhysicsSceneAsset>(key);
  }

  [[nodiscard]] auto HasInputActionAsset(
    const data::AssetKey& key) const noexcept -> bool override
  {
    return HasAsset<data::InputActionAsset>(key);
  }

  [[nodiscard]] auto HasInputMappingContextAsset(
    const data::AssetKey& key) const noexcept -> bool override
  {
    return HasAsset<data::InputMappingContextAsset>(key);
  }

  [[nodiscard]] auto HasCollisionShapeAsset(
    const data::AssetKey& key) const noexcept -> bool override
  {
    return HasAsset<data::CollisionShapeAsset>(key);
  }

  //! Acquire cached CPU data; copying the pointer shares this request's
  //! control.
  template <PakResource T>
  auto GetResource(ResourceKey key) -> std::shared_ptr<T>
  {
    return As<T>(AcquireCached(T::ClassTypeId(), ContentId { key.get() }));
  }

  //! Borrow until the next loader mutation or suspension; creates no control.
  template <PakResource T>
  auto PeekResource(ResourceKey key) const -> observer_ptr<const T>
  {
    AssertOwningThread();
    return observer_ptr<const T> { content_cache_.Peek<T>(key.get()).get() };
  }

  //! Check if resource is loaded
  /*!
   Checks whether a resource is currently loaded in the engine-wide cache.

   @tparam T The resource type (must satisfy PakResource concept)
   @param key The resource key identifying the resource
   @return True if resource is cached, false otherwise

   @note Does not trigger loading or affect reference count
   @see LoadResource, GetResource
  */
  template <PakResource T>
  auto HasResource(ResourceKey key) const noexcept -> bool
  {
    return content_cache_.Contains<T>(key.get());
  }

  OXGN_CNTT_NDAPI auto PinResource(ResourceKey key) -> ResidencyPin override;

  //! Mint a synthetic, texture-typed ResourceKey suitable for buffer-driven
  //! loads.
  /*!
   The returned key is validly encoded for `TextureResource` but does not refer
   to any mounted content source.

  This enables workflows where the application provides cooked bytes directly
  and the renderer treats the identity as an opaque `ResourceKey`.

   @return A new unique ResourceKey for a texture.

   @note Only AssetLoader is permitted to construct ResourceKeys. Callers must
         treat the key as opaque.
  */
  OXGN_CNTT_NDAPI auto MintSyntheticTextureKey() -> ResourceKey override;

  OXGN_CNTT_NDAPI auto MintSyntheticBufferKey() -> ResourceKey override;
  OXGN_CNTT_NDAPI auto MintSyntheticScriptKey() -> ResourceKey override;

  //! Register a load function for assets or resources (unified interface)
  /*!
   The load function is invoked when an asset or resource is requested and is
   not already cached.

   The target type (specific asset or resource) is automatically deduced from
   the load function's return type.

   @tparam LF The load function type (must satisfy LoadFunction)
   the type deduced from the load function's return type).
   @param load_fn The load function to register

   ### Usage Examples

   ```cpp
   // Register asset loaders - type inferred from function signature
   asset_loader.RegisterLoader(LoadGeometryAsset);
   asset_loader.RegisterLoader(LoadMaterialAsset);

   // Register resource loaders - type inferred from function signature
   asset_loader.RegisterLoader(LoadBufferResource);
   asset_loader.RegisterLoader(LoadTextureResource);
   ```

   @note Only one load/unload function pair per type is supported.
   @see LoadAsset, LoadResource
  */
  template <LoadFunction LF> auto RegisterLoader(LF&& load_fn) -> void
  {
    // Infer the type from the loader function signature
    using LoaderPtr = decltype(load_fn(std::declval<LoaderContext>()));
    using T = std::remove_pointer_t<typename LoaderPtr::element_type>;
    static_assert(IsTyped<T>, "T must satisfy the `IsTyped` concept");

    auto type_id = T::ClassTypeId();
    auto type_name = T::ClassTypeNamePretty();

    LoadFnErased loader_erased = [load_fn = std::forward<LF>(load_fn)](
                                   LoaderContext context) -> TypeErased {
      // The decode reads its whole descriptor from the start.
      const auto descriptor_size = context.desc_reader != nullptr
        ? context.desc_reader->Remaining().get()
        : 0U;
      auto result = load_fn(context);
      if (!result) {
        return {};
      }
      if constexpr (std::derived_from<T, data::Asset>) {
        result->SetDescriptorSize(descriptor_size);
        if (context.source_content
          && (context.source_key.IsNil()
            || result->GetSourceOrigin()
              != data::SourceOrigin {
                .key = context.source_key,
                .instance = context.source_instance,
              })) {
          throw std::logic_error(
            "Asset decoder did not preserve its cooked source identity");
        }
      }
      if (!context.source_content) {
        return std::shared_ptr<T>(std::move(result));
      }
      auto* pointer = result.get();
      return std::shared_ptr<T>(pointer,
        [source = std::move(context.source_content), owned = std::move(result)](
          T*) mutable -> auto {
          owned.reset();
          source.reset();
        });
    };
    if constexpr (PakResource<T>) {
      AddTypeErasedResourceLoader(type_id, type_name, std::move(loader_erased));
    } else {
      AddTypeErasedAssetLoader(type_id, type_name, std::move(loader_erased));
    }
  }

protected:
  //! Find the exact mounted PAK opening used for resource identity.
  OXGN_CNTT_NDAPI virtual auto GetPakIndex(const PakFile& pak) const
    -> data::SourceInstanceId;

private:
  friend class MountRetirement;
  static auto PrepareMountSetAsync(
    std::unique_ptr<internal::MountReplacementState> state,
    observer_ptr<co::ThreadPool> pool,
    std::optional<std::filesystem::path> engine_content_pak,
    std::vector<ContentMount> mounts, bool verify_content,
    std::shared_ptr<serio::IoDriver> driver) -> co::Co<PreparedMountSet>;
  //! Opens the engine content pak; null when none is configured.
  [[nodiscard]] auto OpenEngineContentPak() const
    -> std::shared_ptr<internal::IContentSource>;
  //! Mounts `engine_pak`, the opened engine content pak, beneath every other
  //! source; nothing when it is null.
  auto MountEngineContentPak(
    std::shared_ptr<internal::IContentSource> engine_pak) -> void;
  auto CompleteMountRetirement(internal::MountReplacementState& state) noexcept
    -> void;
  struct DecodedAssetAsyncResult final {
    data::SourceInstanceId source_id;
    TypeErased asset;
    std::shared_ptr<internal::DependencyCollector> dependency_collector;
    data::AssetReferences references;
  };

  OXGN_CNTT_API auto DecodeAssetAsyncErasedImpl(TypeId type_id,
    const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id,
    LoadRequest request) -> co::Co<DecodedAssetAsyncResult>;

  template <IsTyped T>
  void StartAssetLoad(const data::AssetKey& key,
    std::optional<data::SourceKey> source_key, LoadRequest request,
    std::function<void(std::shared_ptr<T>)> on_complete)
  {
    AssertOwningThread();
    if (!nursery_) {
      throw std::runtime_error(
        "AssetLoader must be activated before StartLoadAsset");
    }
    if (!thread_pool_) {
      throw std::runtime_error(
        "AssetLoader requires a thread pool for StartLoadAsset");
    }

    request = AdmitAssetRequest(std::move(request));
    const auto target = ResolveScopedRoot(key, source_key, request.scope);
    const auto origin = target ? ResolveSourceForId(*target) : nullptr;
    if (!target || !origin) {
      on_complete(nullptr);
      return;
    }
    const auto exact_source = *target;
    const auto epoch = releases_;
    EnsureLoadEpoch(epoch);
    BeginAcceptedLoad();
    auto completion = Finally([this]() noexcept -> auto { EndAcceptedLoad(); });
    nursery_->Start(
      [this, key, request, origin, exact_source, epoch,
        completion = std::move(completion),
        on_complete = std::move(on_complete)]() mutable -> co::Co<> {
        static_cast<void>(completion);
        static_cast<void>(origin);
        std::shared_ptr<T> result;
        try {
          EnsureLoadEpoch(epoch);
          // `Stop()` cancels the nursery, and a cancelled wait may never
          // resume. The callback is always called: wait until the operation has
          // ended.
          result = co_await co::NonCancellable(
            ExecuteAssetLoadAsync<T>(key, exact_source, request));
        } catch (const std::exception& e) {
          LOG_F(ERROR, "StartLoadAsset failed: {}", e.what());
        }
        on_complete(std::move(result));
        co_return;
      });
  }

  template <IsTyped T>
  auto ExecuteAssetLoadAsync(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> source_id, LoadRequest request)
    -> co::Co<std::shared_ptr<T>>
  {
    request = AdmitAssetRequest(NormalizeLoadRequest(std::move(request)));
    if constexpr (std::is_same_v<T, data::MaterialAsset>) {
      co_return co_await LoadMaterialAssetAsyncImpl(key, source_id, request);
    } else if constexpr (std::is_same_v<T, data::GeometryAsset>) {
      co_return co_await LoadGeometryAssetAsyncImpl(key, source_id, request);
    } else if constexpr (std::is_same_v<T, data::SceneAsset>) {
      co_return co_await LoadSceneAssetAsyncImpl(key, source_id, request);
    } else if constexpr (std::is_same_v<T, data::PhysicsSceneAsset>) {
      co_return co_await LoadPhysicsSceneAssetAsyncImpl(
        key, source_id, request);
    } else if constexpr (std::is_same_v<T, data::ScriptAsset>) {
      co_return co_await LoadScriptAssetAsyncImpl(key, source_id, request);
    } else if constexpr (std::is_same_v<T, data::InputActionAsset>) {
      co_return co_await LoadInputActionAssetAsyncImpl(key, source_id, request);
    } else if constexpr (std::is_same_v<T, data::InputMappingContextAsset>) {
      co_return co_await LoadInputMappingContextAssetAsyncImpl(
        key, source_id, request);
    } else if constexpr (std::is_same_v<T, data::CollisionShapeAsset>) {
      co_return co_await LoadCollisionShapeAssetAsyncImpl(
        key, source_id, request);
    } else {
      throw std::runtime_error(
        "LoadAssetAsync<T> is not implemented for this asset type yet");
    }
  }

  OXGN_CNTT_API auto ResolveDependencySourceId(
    const data::Asset& owner, const data::AssetKey& dependency) const
    -> std::optional<data::SourceInstanceId>;
  OXGN_CNTT_API auto ResolveAssetSourceId(const data::Asset& asset) const
    -> std::optional<data::SourceInstanceId>;
  OXGN_CNTT_API auto ResolveExactSourceId(const data::AssetKey& key,
    data::SourceKey source_key) const -> std::optional<data::SourceInstanceId>;

  OXGN_CNTT_API auto LoadMaterialAssetAsyncImpl(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id = std::nullopt,
    LoadRequest request = {}) -> co::Co<std::shared_ptr<data::MaterialAsset>>;

  OXGN_CNTT_API auto LoadGeometryAssetAsyncImpl(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id = std::nullopt,
    LoadRequest request = {}) -> co::Co<std::shared_ptr<data::GeometryAsset>>;

  OXGN_CNTT_API auto LoadSceneAssetAsyncImpl(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id = std::nullopt,
    LoadRequest request = {}) -> co::Co<std::shared_ptr<data::SceneAsset>>;

  OXGN_CNTT_API auto LoadPhysicsSceneAssetAsyncImpl(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id = std::nullopt,
    LoadRequest request = {})
    -> co::Co<std::shared_ptr<data::PhysicsSceneAsset>>;

  OXGN_CNTT_API auto LoadScriptAssetAsyncImpl(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id = std::nullopt,
    LoadRequest request = {}) -> co::Co<std::shared_ptr<data::ScriptAsset>>;
  OXGN_CNTT_API auto LoadInputActionAssetAsyncImpl(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id = std::nullopt,
    LoadRequest request = {})
    -> co::Co<std::shared_ptr<data::InputActionAsset>>;
  OXGN_CNTT_API auto LoadInputMappingContextAssetAsyncImpl(
    const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id = std::nullopt,
    LoadRequest request = {})
    -> co::Co<std::shared_ptr<data::InputMappingContextAsset>>;
  OXGN_CNTT_API auto LoadCollisionShapeAssetAsyncImpl(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id = std::nullopt,
    LoadRequest request = {})
    -> co::Co<std::shared_ptr<data::CollisionShapeAsset>>;

  OXGN_CNTT_API auto LoadResourceAsyncFromCookedErased(TypeId type_id,
    ResourceKey key, std::span<const uint8_t> bytes, LoadRequest request = {})
    -> co::Co<TypeErased>;

  struct Impl;
  struct OperationLifetime;
  std::unique_ptr<Impl> impl_;

  // Nursery pointer for LiveObject activation. Set by
  // ActivateAsync/OpenNursery.
  co::Nursery* nursery_ {};

  auto AssetCacheKey(const data::Asset& asset) const -> uint64_t;

  //=== Unified Content Cache ===---------------------------------------------//

  //! Unified content cache for both assets and resources
  mutable AnyCache<uint64_t, RefCountedEviction<uint64_t>> content_cache_;
  std::shared_ptr<internal::ContentReleaseQueue> releases_;

  //! Find an existing asset ID without allocating locator metadata.
  OXGN_CNTT_API auto AcquireCached(TypeId type, ContentId key) -> TypeErased;
  OXGN_CNTT_API auto AcquireBoundAsset(TypeId type, const data::AssetKey& key,
    const data::Asset& context) -> TypeErased;

  OXGN_CNTT_API auto FindAssetId(const data::AssetKey& key,
    data::SourceInstanceId source_id) const noexcept -> uint64_t;
  auto GetPhysicsBindings(const data::Asset& context) const
    -> const internal::PhysicsBindings*;
  auto RequireThreadPool(std::string_view operation) const -> void;
  //! Run a query's callback bridge in the loader's nursery.
  auto StartQuery(std::string_view operation, std::function<co::Co<>()> query)
    -> void;

  OXGN_CNTT_NDAPI auto AdmitAssetRequest(LoadRequest request) -> LoadRequest;
  OXGN_CNTT_NDAPI auto ResolveScopedRoot(const data::AssetKey& key,
    std::optional<data::SourceKey> source_key,
    const ContentLoadScope& scope) const
    -> std::optional<data::SourceInstanceId>;
  struct AssetLoadRequest final {
    data::SourceInstanceId source_id;
    uint64_t cache_key = 0;
    std::shared_ptr<const internal::IContentSource> source;
  };
  template <typename T>
  auto LoadAssetPublicationAsync(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> source, LoadRequest request,
    CheckoutOwner role) -> co::Co<internal::ContentAcquisition>;
  template <typename T>
  auto DecodeAndPublishAssetAsync(data::AssetKey key, AssetLoadRequest target,
    LoadRequest request, uint64_t operation_id,
    std::shared_ptr<internal::ContentReleaseQueue> releases)
    -> co::Co<internal::SharedContentResult>;
  //! Binds the asset `key` of `parent`, once per binding set; the bound asset
  //! is read from `bindings` once every concurrent bind has joined.
  template <typename T>
  auto BindAssetAsync(const data::AssetKey& key, const data::Asset& parent,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  //! Binds the resource `key`, once per binding set; the bound resource is
  //! read from `bindings` once every concurrent bind has joined.
  template <typename T>
  auto BindResourceAsync(ResourceKey key,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  //! The resources of type `T` an asset's loader collected.
  template <typename T>
  auto CollectedResourceKeys(const internal::DependencyCollector& collector)
    -> std::vector<ResourceKey>;
  //! Binds the resources of type `T` an asset's loader collected, all at once.
  template <typename T>
  auto BindCollectedResourcesAsync(
    const internal::DependencyCollector& collector,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;

  auto BindDependenciesAsync(data::MaterialAsset& asset,
    const internal::DependencyCollector& collector,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  auto BindDependenciesAsync(data::GeometryAsset& asset,
    const internal::DependencyCollector& collector,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  auto BindDependenciesAsync(data::SceneAsset& asset,
    const internal::DependencyCollector& collector,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  auto BindSceneAssetValueAsync(const data::AssetKey& key, data::AssetType type,
    data::SceneAsset& asset, internal::ContentBindingBuilder& bindings,
    LoadRequest request) -> co::Co<>;
  auto BindPhysicsSidecarAsync(data::AssetKey scene_key,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  auto BindDependenciesAsync(data::PhysicsSceneAsset& asset,
    const internal::DependencyCollector& collector,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  auto BindDependenciesAsync(data::ScriptAsset& asset,
    const internal::DependencyCollector& collector,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  auto BindDependenciesAsync(data::InputActionAsset& asset,
    const internal::DependencyCollector& collector,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  auto BindDependenciesAsync(data::InputMappingContextAsset& asset,
    const internal::DependencyCollector& collector,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  auto BindDependenciesAsync(data::CollisionShapeAsset& asset,
    const internal::DependencyCollector& collector,
    internal::ContentBindingBuilder& bindings, LoadRequest request) -> co::Co<>;
  //! Where the prepared data with this key is, in the mounts of `view`.
  auto FindPhysicsPayload(const internal::ContentSourceView& view,
    const data::AssetKey& key) -> internal::BoundPhysicsResource;

  OXGN_CNTT_API auto PrepareAssetLoadRequest(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id,
    const ContentLoadScope& scope) -> std::optional<AssetLoadRequest>;
  struct ResolvedAssetIdentity final {
    uint64_t cache_key = 0;
    data::SourceInstanceId source_id;
  };
  OXGN_CNTT_API auto ResolveAssetIdentityForKey(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id
    = std::nullopt) const -> std::optional<ResolvedAssetIdentity>;
  OXGN_CNTT_API auto AssertSourceKeyConsistency(std::string_view context) const
    -> void;
  OXGN_CNTT_API auto AssertResourceMappingConsistency(
    std::string_view context) const -> void;
  OXGN_CNTT_API auto ResolveSourceIdForAsset(
    const data::AssetKey& context_asset_key) const
    -> std::optional<data::SourceInstanceId>;
  OXGN_CNTT_API auto ResolveLoadSourceId(const data::AssetKey& key,
    std::optional<data::SourceInstanceId> preferred_source_id
    = std::nullopt) const -> std::optional<data::SourceInstanceId>;
  OXGN_CNTT_API auto MountPakFile(const std::filesystem::path& path)
    -> data::SourceInstanceId;
  OXGN_CNTT_API auto ResolveResourceSource(ResourceKey key) const
    -> std::shared_ptr<const internal::IContentSource>;
  OXGN_CNTT_API auto ResolveSourceForId(data::SourceInstanceId source_id) const
    -> std::shared_ptr<const internal::IContentSource>;

  OXGN_CNTT_API auto ExecuteTrimPass(std::string_view trigger, bool automatic)
    -> void;
  OXGN_CNTT_API auto MaybeAutoTrimOnBudgetPressure(
    std::string_view trigger, bool force = false) -> void;

  //=== Type-erased Loading/Unloading ===-------------------------------------//

  using LoadFnErased = std::function<TypeErased(LoaderContext)>;

  std::unordered_map<TypeId, LoadFnErased> asset_loaders_;
  std::unordered_map<TypeId, LoadFnErased> resource_loaders_;

  auto RetireCacheEntry(
    const AnyCache<uint64_t, RefCountedEviction<uint64_t>>::RetiredEntry&
      retired,
    EvictionReason reason) -> void;
  void UnloadObject(
    uint64_t cache_key, const oxygen::TypeId& type_id, EvictionReason reason);
  auto FlushResourceEvictionsForUncachedMappings(
    EvictionReason reason, bool force_emit_all) -> void;

  OXGN_CNTT_API auto AddTypeErasedAssetLoader(
    TypeId type_id, std::string_view type_name, LoadFnErased&& loader) -> void;

  OXGN_CNTT_API auto AddTypeErasedResourceLoader(
    TypeId type_id, std::string_view type_name, LoadFnErased&& loader) -> void;

  // Thread ownership for single-thread phase 1 policy.
  OXGN_CNTT_API auto EnsureLoadEpoch(
    const std::shared_ptr<internal::ContentReleaseQueue>& epoch) const -> void;
  OXGN_CNTT_API auto BeginAcceptedLoad() -> void;
  OXGN_CNTT_API auto EndAcceptedLoad() noexcept -> void;
  std::thread::id owning_thread_id_;
  //! Use from another thread is a contract violation: abort.
  void AssertOwningThread() const noexcept
  {
    CHECK_F(owning_thread_id_ == std::this_thread::get_id(),
      "AssetLoader used from non-owning thread (owning-thread invariant)");
  }

  struct LoadedGeometryBuffer final {
    ResourceKey key {};
    std::shared_ptr<data::BufferResource> resource;
  };

  using LoadedGeometryBuffersByIndex
    = std::unordered_map<uint32_t, LoadedGeometryBuffer>;

  using LoadedGeometryMaterialsByKey
    = std::unordered_map<data::AssetKey, std::shared_ptr<data::MaterialAsset>>;

  //! Bind each texture `asset` names by key to the texture that wins in
  //! `view`, the view the load resolves through, so that contextual reads and
  //! repeated publication never pick a texture of a later mount.
  /*!
   @return The resources bound, which the load then loads and holds, as it
     holds the local textures the asset's loader collects.
  */
  auto BindExternalTextures(const data::Asset& asset,
    const internal::ContentSourceView* view,
    internal::ContentBindingBuilder& bindings) -> std::vector<ResourceKey>;

  auto BindMaterialTextureKeys(data::MaterialAsset& material,
    data::SourceInstanceId source,
    const internal::ContentBindingBuilder& bindings) -> void;

  //! The texture whose key is `texture_key`, in the newest mount holding it.
  auto ResolveTextureResourceKey(const data::AssetKey& texture_key)
    -> std::optional<ResourceKey>;

  auto BindGeometryRuntimePointers(data::GeometryAsset& asset,
    const LoadedGeometryBuffersByIndex& buffers_by_index,
    const LoadedGeometryMaterialsByKey& materials_by_key) -> void;

  // Register a cooked locator without exposing internal identity storage.
  OXGN_CNTT_API auto InternResourceKey(data::SourceInstanceId source,
    uint16_t resource_type_index,
    data::pak::core::ResourceIndexT resource_index) -> ResourceKey;

  // Bind an internal container-relative resource reference into an opaque
  // ResourceKey. Owning-thread only.
  OXGN_CNTT_NDAPI auto BindResourceRefToKey(const internal::ResourceRef& ref)
    -> ResourceKey;

  observer_ptr<co::ThreadPool> thread_pool_;

  //! The driver mounted sources open payload files through; empty without
  //! an io_context. Sources share it, so it outlives their files.
  std::shared_ptr<serio::IoDriver> io_driver_;

  bool work_offline_ { false };

  bool verify_content_hashes_ { false };
  ResidencyPolicy residency_policy_ {};
  //! The normalized engine content pak, mounted beneath every other source.
  std::optional<std::filesystem::path> engine_content_pak_;

  //=== Eviction Notifications ===-----------------------------------------//

  std::unique_ptr<internal::EvictionRegistry> eviction_registry_;
  std::unique_ptr<internal::ContentIdentityRegistry> identities_;
  uint64_t next_eviction_subscriber_id_ { 1 };
  std::shared_ptr<int> eviction_alive_token_;
  std::shared_ptr<int> lifetime_token_ { std::make_shared<int>(0) };

  //=== In-flight Deduplication ===------------------------------------------//
  std::unique_ptr<internal::InFlightOperationTable> in_flight_ops_;
  //! Declared before the pipeline, which reads payloads within it.
  std::unique_ptr<internal::PayloadBudget> payload_budget_;
  std::unique_ptr<internal::ResourceLoadPipeline> resource_load_pipeline_;
  std::unique_ptr<internal::ScriptQueryService> script_query_service_;

  auto MintSyntheticResourceKey(TypeId resource_type) -> ResourceKey;
  uint64_t next_synthetic_serial_ = 1;
  std::atomic<uint64_t> next_load_request_sequence_ { 1 };
  observer_ptr<console::Console> console_ { nullptr };
  struct TrimTelemetry final {
    uint64_t attempts { 0 };
    uint64_t reclaimed_items { 0 };
    uint64_t reclaimed_bytes { 0 };
    uint64_t blocked_roots { 0 };
    uint64_t pruned_live_branches { 0 };
    uint64_t blocked_priority_roots { 0 };
    uint64_t orphan_resources { 0 };
  } trim_telemetry_ {};
  TelemetryStats telemetry_stats_ {};

  [[nodiscard]] auto NormalizeLoadRequest(LoadRequest request) const noexcept
    -> LoadRequest
  {
    if (request.priority == LoadPriority::kDefault) {
      switch (residency_policy_.default_priority_class) {
      case LoadPriorityClass::kBackground:
        request.priority = LoadPriority::kBackground;
        break;
      case LoadPriorityClass::kDefault:
        request.priority = LoadPriority::kDefault;
        break;
      case LoadPriorityClass::kCritical:
        request.priority = LoadPriority::kCritical;
        break;
      }
    }
    return request;
  }

  auto RecordAssetTelemetry(
    data::AssetType type, LoadTelemetryEvent event) noexcept -> void;
  auto RecordResourceTelemetry(
    TypeId type_id, LoadTelemetryEvent event) noexcept -> void;
  static auto ApplyLoadTelemetryEvent(
    TypedLoadTelemetry& counters, LoadTelemetryEvent event) noexcept -> void;
  auto RecordStorePressureEvent(std::string_view trigger, bool forced) -> void;
  auto RecordTrimAttempt(std::string_view trigger, bool automatic) -> void;
  auto RecordEviction(EvictionReason reason) noexcept -> void;
  [[nodiscard]] auto MutableAssetTelemetry(data::AssetType type) noexcept
    -> TypedLoadTelemetry*;
  [[nodiscard]] auto MutableResourceTelemetry(TypeId type_id) noexcept
    -> TypedLoadTelemetry*;

public:
  // Debug-only dependent enumeration helper (implemented via forward scan).
  // Provided as public debug API below when OXYGEN_DEBUG is defined.
#ifndef NDEBUG
  using DebugAssetDependencyMap
    = std::unordered_map<uint64_t, std::unordered_set<uint64_t>>;
  OXGN_CNTT_NDAPI auto GetDebugAssetDependencyMap() const
    -> DebugAssetDependencyMap;
  OXGN_CNTT_NDAPI auto GetDebugAssetKey(uint64_t cache_key) const
    -> std::optional<data::AssetKey>;

  // Enumerate direct dependents (debug only) by scanning forward map.
  template <typename Fn>
  auto ForEachDependent(const data::AssetKey& dependency, const Fn& fn) const
    -> void
  {
    const auto identity = ResolveAssetIdentityForKey(dependency);
    if (!identity) {
      return;
    }
    for (const auto& [dependent, deps] : GetDebugAssetDependencyMap()) {
      if (deps.contains(identity->cache_key)) {
        if (const auto key = GetDebugAssetKey(dependent)) {
          fn(*key);
        }
      }
    }
  }
#endif

private:
#ifndef NDEBUG
  auto PeekCachedAsset(uint64_t key) const
    -> std::shared_ptr<const data::Asset>;
#endif
  OXGN_CNTT_API auto DoMountLooseCookedGeneration(
    const std::filesystem::path& path, std::optional<data::SourceKey> replaces)
    -> data::SourceKey override;
  OXGN_CNTT_API void UnsubscribeResourceEvictions(
    TypeId resource_type, EvictionSubscriptionId id) noexcept override;
};

auto to_string(AssetLoader::LoadTelemetryEvent event) noexcept
  -> std::string_view;
auto to_string(AssetLoader::TypedLoadMetric metric) noexcept
  -> std::string_view;

//=== Static asserts for CookedResourceData ==================================//

static_assert(
  std::is_trivially_copyable_v<CookedResourceData<data::TextureResource>>
    && std::is_trivially_destructible_v<
      CookedResourceData<data::TextureResource>>,
  "CookedResourceData must remain a trivial value carrier (ResourceKey + "
  "span) so it is safe and cheap to pass by value.");

static_assert(
  std::is_trivially_copyable_v<CookedResourceData<data::BufferResource>>
    && std::is_trivially_destructible_v<
      CookedResourceData<data::BufferResource>>,
  "CookedResourceData must remain a trivial value carrier (ResourceKey + "
  "span) so it is safe and cheap to pass by value.");

static_assert(
  std::is_trivially_copyable_v<CookedResourceData<data::ScriptResource>>
    && std::is_trivially_destructible_v<
      CookedResourceData<data::ScriptResource>>,
  "CookedResourceData must remain a trivial value carrier (ResourceKey + "
  "span) so it is safe and cheap to pass by value.");

static_assert(
  std::is_trivially_copyable_v<CookedResourceData<data::PhysicsResource>>
    && std::is_trivially_destructible_v<
      CookedResourceData<data::PhysicsResource>>,
  "CookedResourceData must remain a trivial value carrier (ResourceKey + "
  "span) so it is safe and cheap to pass by value.");

//=== Explicit Template Declarations for DLL Export ==========================//

//-- Known Asset Types --

template OXGN_CNTT_API auto AssetLoader::LoadAssetAsync<data::MaterialAsset>(
  data::AssetKey key) -> co::Co<std::shared_ptr<data::MaterialAsset>>;

template OXGN_CNTT_API auto AssetLoader::LoadAssetAsync<data::GeometryAsset>(
  data::AssetKey key) -> co::Co<std::shared_ptr<data::GeometryAsset>>;

template OXGN_CNTT_API auto AssetLoader::LoadAssetAsync<data::SceneAsset>(
  data::AssetKey key) -> co::Co<std::shared_ptr<data::SceneAsset>>;

template OXGN_CNTT_API auto AssetLoader::LoadAssetAsync<data::ScriptAsset>(
  data::AssetKey key) -> co::Co<std::shared_ptr<data::ScriptAsset>>;
template OXGN_CNTT_API auto AssetLoader::LoadAssetAsync<data::InputActionAsset>(
  data::AssetKey key) -> co::Co<std::shared_ptr<data::InputActionAsset>>;
template OXGN_CNTT_API auto
AssetLoader::LoadAssetAsync<data::InputMappingContextAsset>(data::AssetKey key)
  -> co::Co<std::shared_ptr<data::InputMappingContextAsset>>;
template OXGN_CNTT_API auto
AssetLoader::LoadAssetAsync<data::CollisionShapeAsset>(data::AssetKey key)
  -> co::Co<std::shared_ptr<data::CollisionShapeAsset>>;

//-- Known Resource Types --

extern template OXGN_CNTT_API auto
  AssetLoader::LoadResourceAsync<data::BufferResource>(ResourceKey)
    -> co::Co<std::shared_ptr<data::BufferResource>>;
extern template OXGN_CNTT_API auto
  AssetLoader::LoadResourceAsync<data::BufferResource>(ResourceKey, LoadRequest)
    -> co::Co<std::shared_ptr<data::BufferResource>>;

extern template OXGN_CNTT_API auto
  AssetLoader::LoadResourceAsync<data::TextureResource>(ResourceKey)
    -> co::Co<std::shared_ptr<data::TextureResource>>;
extern template OXGN_CNTT_API auto
  AssetLoader::LoadResourceAsync<data::TextureResource>(
    ResourceKey, LoadRequest) -> co::Co<std::shared_ptr<data::TextureResource>>;

extern template OXGN_CNTT_API auto
  AssetLoader::LoadResourceAsync<data::ScriptResource>(ResourceKey)
    -> co::Co<std::shared_ptr<data::ScriptResource>>;
extern template OXGN_CNTT_API auto
  AssetLoader::LoadResourceAsync<data::ScriptResource>(ResourceKey, LoadRequest)
    -> co::Co<std::shared_ptr<data::ScriptResource>>;

extern template OXGN_CNTT_API auto
  AssetLoader::LoadResourceAsync<data::PhysicsResource>(ResourceKey)
    -> co::Co<std::shared_ptr<data::PhysicsResource>>;
extern template OXGN_CNTT_API auto
  AssetLoader::LoadResourceAsync<data::PhysicsResource>(
    ResourceKey, LoadRequest) -> co::Co<std::shared_ptr<data::PhysicsResource>>;

} // namespace oxygen::content

// NOLINTEND(readability-redundant-lambda-parameter-list)
