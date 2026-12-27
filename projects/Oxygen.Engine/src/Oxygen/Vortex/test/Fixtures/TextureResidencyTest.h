//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <unordered_map>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Resources/TextureResidency.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/test/Fakes/AssetLoader.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/TexturePayloads.h>

namespace oxygen::vortex::testing {

//! Test harness for TextureResidency unit tests.
/*! Provides a minimal renderer upload environment (FakeGraphics + real
    UploadCoordinator + staging provider) without depending on the
    UploadCoordinator test suite.

    The harness also owns a fake IAssetLoader and constructs a
    TextureResidency ready for tests.
*/
class TextureResidencyTest : public ::testing::Test {
protected:
  TextureResidencyTest() = default;

  virtual auto ConfigureGraphics(FakeGraphics& /*gfx*/) -> void { }
  [[nodiscard]] virtual auto Limits() const
    -> resources::TextureResidency::UploadLimits
  {
    return {};
  }

  auto SetUp() -> void override;
  auto TearDown() -> void override;

  [[nodiscard]] auto Gfx() const -> FakeGraphics& { return *gfx_; }
  [[nodiscard]] auto GfxPtr() const -> observer_ptr<Graphics>
  {
    return observer_ptr<Graphics>(gfx_.get());
  }

  [[nodiscard]] auto Uploader() const -> vortex::upload::UploadCoordinator&
  {
    return *uploader_;
  }

  [[nodiscard]] auto Staging() const -> vortex::upload::StagingProvider&
  {
    return *staging_provider_;
  }

  [[nodiscard]] auto Loader() const -> FakeAssetLoader&
  {
    return *texture_loader_;
  }

  [[nodiscard]] auto Residency() const -> resources::TextureResidency&
  {
    return *residency_;
  }

  [[nodiscard]] auto AllocatedSrvCount() const -> uint32_t;
  auto DestroyResidency() -> void;
  //! Runs the deferred actions of every frame slot, as when the frames that
  //! may read retired textures and descriptors have completed.
  auto CompleteRetiredFrames() const -> void;
  auto BeginFrame() -> void { Residency().OnFrameStart(); }

  //! Holds the texture until `Release`, and gives the index that shaders use.
  auto Use(const content::ResourceKey key) -> ShaderVisibleIndex
  {
    auto& hold = holds_[key];
    hold = Residency().Hold(key);
    return hold->index;
  }
  auto Release(const content::ResourceKey key) -> void { holds_.erase(key); }
  auto ReleaseAll() -> void { holds_.clear(); }

  //! None when nobody ever asked for it.
  [[nodiscard]] auto StateOf(const content::ResourceKey key) const
    -> std::optional<resources::ResidentTexture::State>
  {
    const auto texture = Residency().Textures().Find(key);
    return texture ? std::optional { texture->state } : std::nullopt;
  }
  [[nodiscard]] auto IsReady(const content::ResourceKey key) const -> bool
  {
    return StateOf(key) == resources::ResidentTexture::State::kReady;
  }
  [[nodiscard]] auto HasFailed(const content::ResourceKey key) const -> bool
  {
    return StateOf(key) == resources::ResidentTexture::State::kFailed;
  }

private:
  std::shared_ptr<FakeGraphics> gfx_;
  std::unique_ptr<vortex::upload::UploadCoordinator> uploader_;
  std::shared_ptr<vortex::upload::StagingProvider> staging_provider_;
  std::unique_ptr<FakeAssetLoader> texture_loader_;
  std::unique_ptr<resources::TextureResidency> residency_;
  std::unordered_map<content::ResourceKey, resources::TextureHold> holds_;
};

} // namespace oxygen::vortex::testing
