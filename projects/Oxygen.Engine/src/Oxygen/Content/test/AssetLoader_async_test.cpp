//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <latch>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

#include "./AssetLoader_test.h"
#include "Fixtures/AssetLoaderSources.h"

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/AssetLoader.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/LoaderContext.h>
#include <Oxygen/Content/Loaders/BufferLoader.h>
#include <Oxygen/Content/Loaders/MaterialLoader.h>
#include <Oxygen/Content/Loaders/TextureLoader.h>
#include <Oxygen/Content/OperationCancelledException.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Awaitables.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/ThreadPool.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::observer_ptr;
using oxygen::co::Co;
using oxygen::co::testing::TestEventLoop;

using oxygen::content::AssetLoader;
using oxygen::content::AssetLoaderConfig;
using oxygen::content::testing::AssetLoaderBasicTest;
using oxygen::content::testing::AssetLoaderPoolTest;

using oxygen::data::BufferResource;
using oxygen::data::MaterialAsset;
using oxygen::data::TextureResource;

namespace {

//! Fixture for async AssetLoader tests using a real ThreadPool + TestEventLoop.
class AssetLoaderAsyncTest : public AssetLoaderBasicTest {
protected:
  void SetUp() override
  {
    AssetLoaderBasicTest::SetUp();

    // The base fixture constructs an AssetLoader without a thread pool.
    // For async tests we construct a fresh instance inside the event loop.
    asset_loader_.reset();
  }
};

enum class SuspendedLoadKind : uint8_t {
  kAsset,
  kResource,
  kCookedResource,
};

enum class CallbackCompletion : uint8_t { kPublish, kCancel };

//! Hold a real decoder on a worker until the owning thread checks the drain.
struct SuspendedDecode {
  oxygen::co::Event entered;
  std::latch release { 1 };
  std::atomic<bool> finished { false };

  auto Wait(TestEventLoop& loop) -> void
  {
    loop.Schedule(
      std::chrono::milliseconds::zero(), [this] -> void { entered.Trigger(); });
    release.wait();
  }
};

auto CheckCallbackCompletion(TestEventLoop* loop, std::filesystem::path root,
  oxygen::data::AssetKey key, CallbackCompletion completion) -> Co<>
{
  oxygen::co::ThreadPool pool(*loop, 2);
  AssetLoaderConfig config {};
  config.thread_pool = observer_ptr { &pool };
  AssetLoader loader(oxygen::engine::internal::EngineTagFactory::Get(), config);
  SuspendedDecode decode;
  loader.RegisterLoader([&](const oxygen::content::LoaderContext& context)
                          -> std::unique_ptr<MaterialAsset> {
    decode.Wait(*loop);
    auto asset = oxygen::content::loaders::LoadMaterialAsset(context);
    decode.finished.store(true);
    return asset;
  });
  unsigned int calls = 0U;
  unsigned int followups = 0U;
  std::shared_ptr<MaterialAsset> published;
  std::weak_ptr<int> lifetime;
  const auto owner_thread = std::this_thread::get_id();
  OXCO_WITH_NURSERY(nursery)
  {
    co_await nursery.Start(&AssetLoader::ActivateAsync, &loader);
    loader.Run();
    loader.AddLooseCookedRoot(root);
    auto captured = std::make_shared<int>(1);
    lifetime = captured;
    loader.StartLoadAsset<MaterialAsset>(key,
      [&, keep_alive = std::move(captured)](
        std::shared_ptr<MaterialAsset> asset) -> void {
        EXPECT_EQ(std::this_thread::get_id(), owner_thread);
        EXPECT_NE(keep_alive, nullptr);
        ++calls;
        published = std::move(asset);
        if (completion == CallbackCompletion::kCancel) {
          EXPECT_EQ(published, nullptr);
          return;
        }
        loader.StartLoadAsset<MaterialAsset>(
          key, [&](const std::shared_ptr<MaterialAsset>& followup) -> void {
            ++followups;
            EXPECT_EQ(followup, published);
          });
      });
    co_await decode.entered;
    EXPECT_EQ(calls, 0U);
    EXPECT_FALSE(loader.HasMaterialAsset(key));
    EXPECT_FALSE(lifetime.expired());
    if (completion == CallbackCompletion::kCancel) {
      loader.Stop();
    }
    decode.release.count_down();
    co_await loader.WaitForPendingLoadsAsync();
    EXPECT_TRUE(decode.finished.load());
    EXPECT_TRUE(lifetime.expired());
    if (completion == CallbackCompletion::kPublish) {
      EXPECT_EQ(calls, 1U);
      EXPECT_EQ(followups, 1U);
      EXPECT_NE(published, nullptr);
      EXPECT_EQ(loader.GetMaterialAsset(key), published);
      loader.Stop();
    } else {
      EXPECT_EQ(calls, 1U);
      EXPECT_EQ(followups, 0U);
      EXPECT_EQ(published, nullptr);
      EXPECT_FALSE(loader.HasMaterialAsset(key));
    }
    co_return oxygen::co::kJoin;
  };
}

NOLINT_TEST_F(
  AssetLoaderAsyncTest, CallbackPublishesOnceAndDrainIncludesFollowup)
{
  const auto root = TempDir() / "source";
  const auto key
    = oxygen::data::AssetKey::FromVirtualPath("/test/Surface.omat");
  oxygen::content::testing::WriteMaterialSource(
    root, key, { 1.0F, 0.0F, 0.0F, 1.0F });
  TestEventLoop loop;
  oxygen::co::Run(loop,
    CheckCallbackCompletion(&loop, root, key, CallbackCompletion::kPublish));
}

NOLINT_TEST_F(
  AssetLoaderAsyncTest, StopDuringDecodeCompletesWithNullAndReleasesCapture)
{
  const auto root = TempDir() / "source";
  const auto key
    = oxygen::data::AssetKey::FromVirtualPath("/test/Surface.omat");
  oxygen::content::testing::WriteMaterialSource(
    root, key, { 1.0F, 0.0F, 0.0F, 1.0F });
  TestEventLoop loop;
  oxygen::co::Run(loop,
    CheckCallbackCompletion(&loop, root, key, CallbackCompletion::kCancel));
}

auto ExpectStopDrainsDirectLoad(TestEventLoop* loop, std::filesystem::path root,
  oxygen::data::AssetKey material_key, const SuspendedLoadKind kind) -> Co<>
{
  oxygen::co::ThreadPool pool(*loop, 2);
  AssetLoaderConfig config {};
  config.thread_pool = observer_ptr { &pool };
  AssetLoader loader(oxygen::engine::internal::EngineTagFactory::Get(), config);
  SuspendedDecode decode;
  loader.RegisterLoader([&](const oxygen::content::LoaderContext& context)
                          -> std::unique_ptr<MaterialAsset> {
    decode.Wait(*loop);
    auto result = oxygen::content::loaders::LoadMaterialAsset(context);
    decode.finished.store(true);
    return result;
  });
  loader.RegisterLoader([&](const oxygen::content::LoaderContext& context)
                          -> std::unique_ptr<BufferResource> {
    decode.Wait(*loop);
    auto result = oxygen::content::loaders::LoadBufferResource(context);
    decode.finished.store(true);
    return result;
  });

  loader.RegisterLoader([&](const oxygen::content::LoaderContext& context)
                          -> std::unique_ptr<TextureResource> {
    decode.Wait(*loop);
    auto result = oxygen::content::loaders::LoadTextureResource(context);
    decode.finished.store(true);
    return result;
  });

  // A valid empty cooked buffer still traverses the real decoder and cache.
  const auto cooked_bytes = std::bit_cast<
    std::array<uint8_t, sizeof(oxygen::data::pak::core::BufferResourceDesc)>>(
    oxygen::data::pak::core::BufferResourceDesc {});
  oxygen::co::Event load_completed;
  oxygen::co::Event drain_completed;
  OXCO_WITH_NURSERY(n)
  {
    co_await n.Start(&AssetLoader::ActivateAsync, &loader);
    loader.AddLooseCookedRoot(root);
    const auto sources = loader.EnumerateMountedSources();
    if (sources.size() != 1U) {
      ADD_FAILURE() << "Expected one mounted source";
      loader.Stop();
      co_return oxygen::co::kJoin;
    }
    const auto texture_key = loader.MakeTextureResourceKey(
      sources.front().source_key, oxygen::ResourceIndexT { 1U });
    if (!texture_key) {
      ADD_FAILURE() << "Expected the authored texture binding";
      loader.Stop();
      co_return oxygen::co::kJoin;
    }
    const auto resource_key = kind == SuspendedLoadKind::kResource
      ? *texture_key
      : loader.MintSyntheticBufferKey();

    n.Start(
      [](AssetLoader* loader, oxygen::data::AssetKey material_key,
        oxygen::content::ResourceKey resource_key,
        std::span<const uint8_t> bytes, SuspendedLoadKind kind,
        oxygen::co::Event* completed) -> Co<> {
        bool cancelled = false;
        try {
          if (kind == SuspendedLoadKind::kAsset) {
            static_cast<void>(
              co_await loader->LoadAssetAsync<MaterialAsset>(material_key));
          } else if (kind == SuspendedLoadKind::kResource) {
            static_cast<void>(
              co_await loader->LoadResourceAsync<TextureResource>(
                resource_key));
          } else {
            static_cast<void>(
              co_await loader->LoadResourceAsync<BufferResource>(
                oxygen::content::CookedResourceData<BufferResource> {
                  .key = resource_key,
                  .bytes = bytes,
                }));
          }
        } catch (const oxygen::content::OperationCancelledException&) {
          cancelled = true;
        }
        EXPECT_TRUE(cancelled);
        EXPECT_FALSE(loader->HasMaterialAsset(material_key));
        EXPECT_FALSE(loader->HasBuffer(resource_key));
        EXPECT_FALSE(loader->HasTexture(resource_key));
        completed->Trigger();
      },
      &loader, material_key, resource_key,
      std::span<const uint8_t>(cooked_bytes), kind, &load_completed);

    co_await decode.entered;
    loader.Stop();
    loader.Run();
    n.Start(
      [](AssetLoader* loader, SuspendedDecode* decode,
        oxygen::co::Event* completed) -> Co<> {
        co_await loader->WaitForPendingLoadsAsync();
        EXPECT_TRUE(decode->finished.load());
        completed->Trigger();
      },
      &loader, &decode, &drain_completed);

    // One event-loop turn runs the drain waiter while the decoder stays held.
    co_await oxygen::co::kYield;
    EXPECT_FALSE(drain_completed.Triggered());
    EXPECT_FALSE(decode.finished.load());
    decode.release.count_down();
    co_await drain_completed;
    co_await load_completed;
    EXPECT_TRUE(decode.finished.load());
    loader.ClearMounts();
    EXPECT_FALSE(loader.HasMaterialAsset(material_key));
    EXPECT_FALSE(loader.HasBuffer(resource_key));
    co_return oxygen::co::kJoin;
  };
}

NOLINT_TEST_F(AssetLoaderAsyncTest, StopDrainsDirectAssetDecodeAndPublication)
{
  const auto root = TempDir() / "source";
  const auto key
    = oxygen::data::AssetKey::FromVirtualPath("/test/Surface.omat");
  oxygen::content::testing::WriteTexturedMaterialSource(root, key);
  TestEventLoop el;
  oxygen::co::Run(
    el, ExpectStopDrainsDirectLoad(&el, root, key, SuspendedLoadKind::kAsset));
}

NOLINT_TEST_F(
  AssetLoaderAsyncTest, StopDrainsDirectResourceDecodeAndPublication)
{
  const auto root = TempDir() / "source";
  const auto key
    = oxygen::data::AssetKey::FromVirtualPath("/test/Surface.omat");
  oxygen::content::testing::WriteTexturedMaterialSource(root, key);
  TestEventLoop el;
  oxygen::co::Run(el,
    ExpectStopDrainsDirectLoad(&el, root, key, SuspendedLoadKind::kResource));
}

struct HeldLoad final {
  AssetLoader* loader { nullptr };
  oxygen::data::AssetKey material_key;
  oxygen::content::ResourceKey resource_key;
  SuspendedLoadKind kind { SuspendedLoadKind::kAsset };
};

auto LoadHeld(const HeldLoad load) -> Co<bool>
{
  if (load.kind == SuspendedLoadKind::kAsset) {
    co_return co_await load.loader->LoadAssetAsync<MaterialAsset>(
      load.material_key)
      != nullptr;
  }
  co_return co_await load.loader->LoadResourceAsync<TextureResource>(
    load.resource_key)
    != nullptr;
}

auto AwaitEvent(oxygen::co::Event* event) -> Co<> { co_await *event; }

//! A waiter that is cancelled on request and reports when it has settled.
struct CancellableWaiter final {
  oxygen::co::Event cancel;
  oxygen::co::Event settled;
};

//! Cancel the only waiter while its decode is held on a worker, then load the
//! same key again before the decode returns.
auto ExpectLoadAfterCancelledWaiter(TestEventLoop* loop,
  std::filesystem::path root, oxygen::data::AssetKey material_key,
  const SuspendedLoadKind kind) -> Co<>
{
  oxygen::co::ThreadPool pool(*loop, 2);
  AssetLoaderConfig config {};
  config.thread_pool = observer_ptr { &pool };
  AssetLoader loader(oxygen::engine::internal::EngineTagFactory::Get(), config);
  SuspendedDecode decode;
  loader.RegisterLoader([&](const oxygen::content::LoaderContext& context)
                          -> std::unique_ptr<MaterialAsset> {
    decode.Wait(*loop);
    return oxygen::content::loaders::LoadMaterialAsset(context);
  });
  loader.RegisterLoader([&](const oxygen::content::LoaderContext& context)
                          -> std::unique_ptr<TextureResource> {
    decode.Wait(*loop);
    return oxygen::content::loaders::LoadTextureResource(context);
  });

  CancellableWaiter first;
  OXCO_WITH_NURSERY(n)
  {
    co_await n.Start(&AssetLoader::ActivateAsync, &loader);
    loader.Run();
    loader.AddLooseCookedRoot(root);
    const auto sources = loader.EnumerateMountedSources();
    if (sources.size() != 1U) {
      ADD_FAILURE() << "Expected one mounted source";
      loader.Stop();
      co_return oxygen::co::kJoin;
    }
    const auto texture_key = loader.MakeTextureResourceKey(
      sources.front().source_key, oxygen::ResourceIndexT { 1U });
    if (!texture_key) {
      ADD_FAILURE() << "Expected the authored texture binding";
      loader.Stop();
      co_return oxygen::co::kJoin;
    }
    const HeldLoad load {
      .loader = &loader,
      .material_key = material_key,
      .resource_key = *texture_key,
      .kind = kind,
    };

    n.Start(
      [](const HeldLoad held, CancellableWaiter* waiter) -> Co<> {
        co_await oxygen::co::AnyOf(LoadHeld(held), AwaitEvent(&waiter->cancel));
        waiter->settled.Trigger();
      },
      load, &first);

    co_await decode.entered;
    first.cancel.Trigger();
    co_await oxygen::co::kYield;
    // The cancelled operation still owns the key while its decode is held.
    EXPECT_FALSE(first.settled.Triggered());

    bool second_loaded = false;
    oxygen::co::Event second_done;
    n.Start(
      [](const HeldLoad held, bool* loaded, oxygen::co::Event* done) -> Co<> {
        *loaded = co_await LoadHeld(held);
        done->Trigger();
      },
      load, &second_loaded, &second_done);
    co_await oxygen::co::kYield;
    EXPECT_FALSE(second_done.Triggered());

    decode.release.count_down();
    co_await first.settled;
    co_await second_done;
    EXPECT_TRUE(second_loaded);
    if (kind == SuspendedLoadKind::kAsset) {
      EXPECT_TRUE(loader.HasMaterialAsset(material_key));
    } else {
      EXPECT_TRUE(loader.HasTexture(*texture_key));
    }
    loader.Stop();
    co_return oxygen::co::kJoin;
  };
}

NOLINT_TEST_F(AssetLoaderAsyncTest, AssetLoadAfterCancelledWaiterCompletes)
{
  const auto root = TempDir() / "source";
  const auto key
    = oxygen::data::AssetKey::FromVirtualPath("/test/Surface.omat");
  oxygen::content::testing::WriteTexturedMaterialSource(root, key);
  TestEventLoop el;
  oxygen::co::Run(el,
    ExpectLoadAfterCancelledWaiter(&el, root, key, SuspendedLoadKind::kAsset));
}

NOLINT_TEST_F(AssetLoaderAsyncTest, ResourceLoadAfterCancelledWaiterCompletes)
{
  const auto root = TempDir() / "source";
  const auto key
    = oxygen::data::AssetKey::FromVirtualPath("/test/Surface.omat");
  oxygen::content::testing::WriteTexturedMaterialSource(root, key);
  TestEventLoop el;
  oxygen::co::Run(el,
    ExpectLoadAfterCancelledWaiter(
      &el, root, key, SuspendedLoadKind::kResource));
}

NOLINT_TEST_F(
  AssetLoaderAsyncTest, StopDrainsDirectCookedResourceDecodeAndPublication)
{
  const auto root = TempDir() / "source";
  const auto key
    = oxygen::data::AssetKey::FromVirtualPath("/test/Surface.omat");
  oxygen::content::testing::WriteTexturedMaterialSource(root, key);
  TestEventLoop el;
  oxygen::co::Run(el,
    ExpectStopDrainsDirectLoad(
      &el, root, key, SuspendedLoadKind::kCookedResource));
}

//! Missing-source callback exceptions propagate once and release captures.
NOLINT_TEST_F(
  AssetLoaderAsyncTest, MissingSourceCallbackExceptionPropagatesOnce)
{
  TestEventLoop el;
  auto callback_count = 0U;
  std::weak_ptr<int> callback_lifetime;
  const auto run = [&] -> void {
    oxygen::co::Run(el,
      [](TestEventLoop* loop, unsigned* callback_count,
        std::weak_ptr<int>* callback_lifetime) -> Co<> {
        oxygen::co::ThreadPool pool(*loop, 2);
        AssetLoaderConfig config {};
        config.thread_pool = observer_ptr { &pool };
        AssetLoader loader(Tag::Get(), config);
        OXCO_WITH_NURSERY(n)
        {
          co_await n.Start(&AssetLoader::ActivateAsync, &loader);
          auto state = std::make_shared<int>(1);
          *callback_lifetime = state;
          loader.StartLoadAsset<MaterialAsset>(
            oxygen::data::AssetKey::FromVirtualPath("/test/missing.asset"),
            [callback_count, keep_alive = std::move(state)](
              const std::shared_ptr<MaterialAsset>&) -> void {
              EXPECT_NE(keep_alive, nullptr);
              ++(*callback_count);
              throw std::runtime_error("callback failure");
            });
          co_await loader.WaitForPendingLoadsAsync();
          loader.Stop();
          co_return oxygen::co::kJoin;
        };
      }(&el, &callback_count, &callback_lifetime));
  };
  EXPECT_THROW(run(), std::runtime_error);
  EXPECT_EQ(callback_count, 1U);
  EXPECT_TRUE(callback_lifetime.expired());
}

//! Starts a load; the callback it takes says whether the load gave an object.
using StartLoadWith = std::function<void(std::function<void(bool)>)>;

//! Starts one load twice, stops the loader while its only operation decodes,
//! and returns how often each callback was called without an object.
auto StopWhileTwoCallbacksWait(AssetLoader* loader, SuspendedDecode* decode,
  const StartLoadWith start) -> Co<std::array<unsigned int, 2>>
{
  auto cancelled = std::array<unsigned int, 2> {};
  for (auto& calls : cancelled) {
    start([&calls](const bool loaded) -> void {
      EXPECT_FALSE(loaded);
      ++calls;
    });
  }
  co_await decode->entered;
  loader->Stop();
  decode->release.count_down();
  co_await loader->WaitForPendingLoadsAsync();
  co_return cancelled;
}

//! Every callback that waits for one asset is called once when the loader
//! stops, not only the last one.
NOLINT_TEST_F(AssetLoaderPoolTest, StopCallsEveryCallbackOfASharedAssetLoad)
{
  const auto root = TempDir() / "source";
  const auto key
    = oxygen::data::AssetKey::FromVirtualPath("/test/Surface.omat");
  oxygen::content::testing::WriteMaterialSource(
    root, key, { 1.0F, 0.0F, 0.0F, 1.0F });
  loader_.AddLooseCookedRoot(root);
  SuspendedDecode decode;
  loader_.RegisterLoader([&](const oxygen::content::LoaderContext& context)
                           -> std::unique_ptr<MaterialAsset> {
    decode.Wait(loop_);
    return oxygen::content::loaders::LoadMaterialAsset(context);
  });

  const auto calls = WhileActive(StopWhileTwoCallbacksWait(
    &loader_, &decode, [&](std::function<void(bool)> done) -> void {
      loader_.StartLoadAsset<MaterialAsset>(key,
        [done = std::move(done)](const std::shared_ptr<MaterialAsset>& asset)
          -> void { done(asset != nullptr); });
    }));

  ASSERT_HAS_VALUE(calls);
  EXPECT_EQ(*calls, (std::array { 1U, 1U }));
}

//! Every callback that waits for one resource is called once when the loader
//! stops, not only the last one.
NOLINT_TEST_F(AssetLoaderPoolTest, StopCallsEveryCallbackOfASharedResourceLoad)
{
  constexpr auto kSize = std::size_t { 12U };
  const auto bytes
    = oxygen::content::testing::CookedVertexBuffer(kSize, std::byte { 1U });
  const auto key = loader_.MintSyntheticBufferKey();
  SuspendedDecode decode;
  loader_.RegisterLoader([&](const oxygen::content::LoaderContext& context)
                           -> std::unique_ptr<BufferResource> {
    decode.Wait(loop_);
    return oxygen::content::loaders::LoadBufferResource(context);
  });

  const auto calls = WhileActive(StopWhileTwoCallbacksWait(
    &loader_, &decode, [&](std::function<void(bool)> done) -> void {
      loader_.StartLoadResource<BufferResource>(
        oxygen::content::CookedResourceData<BufferResource> {
          .key = key,
          .bytes = bytes,
        },
        [done = std::move(done)](const std::shared_ptr<BufferResource>& buffer)
          -> void { done(buffer != nullptr); });
    }));

  ASSERT_HAS_VALUE(calls);
  EXPECT_EQ(*calls, (std::array { 1U, 1U }));
}

} // namespace
