//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <utility>

#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/InputMappingContextAsset.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>

namespace oxygen::content {

namespace {

  //! Waits for a load that `start` begins and that answers by a call.
  template <typename Asset, typename Start>
  auto Await(const Start start) -> co::Co<std::shared_ptr<Asset>>
  {
    struct Pending final {
      std::shared_ptr<Asset> asset;
      co::Event done;
    };
    // The answer can come after the caller was called off.
    const auto pending = std::make_shared<Pending>();
    start([pending](std::shared_ptr<Asset> asset) -> void {
      pending->asset = std::move(asset);
      pending->done.Trigger();
    });
    co_await pending->done;
    co_return std::move(pending->asset);
  }

} // namespace

auto IAssetLoader::LoadSceneAsync(const data::AssetKey key, LoadRequest request)
  -> co::Co<std::shared_ptr<data::SceneAsset>>
{
  co_return co_await Await<data::SceneAsset>(
    [this, &key, &request](SceneCallback on_complete) -> void {
      StartLoadScene(key, request, std::move(on_complete));
    });
}

auto IAssetLoader::LoadPhysicsSceneAsync(const data::AssetKey key,
  LoadRequest request) -> co::Co<std::shared_ptr<data::PhysicsSceneAsset>>
{
  co_return co_await Await<data::PhysicsSceneAsset>(
    [this, &key, &request](PhysicsSceneCallback on_complete) -> void {
      StartLoadPhysicsSceneAsset(key, request, std::move(on_complete));
    });
}

auto IAssetLoader::LoadInputMappingContextAsync(const data::AssetKey key)
  -> co::Co<std::shared_ptr<data::InputMappingContextAsset>>
{
  co_return co_await Await<data::InputMappingContextAsset>(
    [this, &key](InputMappingContextCallback on_complete) -> void {
      StartLoadInputMappingContextAsset(key, std::move(on_complete));
    });
}

} // namespace oxygen::content
