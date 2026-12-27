//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/test/Fakes/AssetLoader.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>

namespace oxygen::vortex::testing {

class GeometryResidencyTest : public ::testing::Test {
protected:
  using Mesh = std::shared_ptr<const data::Mesh>;
  using State = resources::ResidentMesh::State;

  [[nodiscard]] static auto MakeKey(std::string_view name) -> data::AssetKey;

  //! `triangles` with vertices of their own.
  [[nodiscard]] static auto MakeMesh(std::uint32_t triangles = 1U) -> Mesh;
  //! One triangle, with a position that is no number.
  [[nodiscard]] static auto MakeBrokenMesh() -> Mesh;

  auto SetUp() -> void override;
  auto TearDown() -> void override;

  [[nodiscard]] virtual auto Limits() const
    -> resources::GeometryResidency::Limits
  {
    return {};
  }

  //! Starts the next frame. The GPU has completed all frames but the last, and
  //! all that was sent has arrived.
  auto BeginFrame() -> void;

  //! The same, but nothing has arrived.
  auto BeginFrameWithoutArrivals() -> void;

  //! Lets go what the frames before were still reading.
  auto CompleteFrames() const -> void;

  auto Ask(const data::AssetKey& key, const Mesh& mesh, std::uint32_t lod = 0U)
    -> sceneprep::GeometryHandle;

  //! The same, for an asset that the asset loader has.
  auto AskLoaded(const data::AssetKey& key, const Mesh& mesh,
    std::uint32_t lod = 0U) -> sceneprep::GeometryHandle;

  [[nodiscard]] auto Find(sceneprep::GeometryHandle handle) const
    -> observer_ptr<const resources::ResidentMesh>
  {
    return residency_->Meshes().Find(handle);
  }
  [[nodiscard]] auto IsReady(sceneprep::GeometryHandle handle) const -> bool;

  //! Sends what waits, and gives how many bytes that were.
  auto SendAndCount() -> std::size_t;

  //! How many buffers and other resources the GPU has.
  [[nodiscard]] auto ResourceCount() const -> std::size_t;

  [[nodiscard]] auto Residency() const -> resources::GeometryResidency&
  {
    return *residency_;
  }
  [[nodiscard]] auto Loader() -> FakeAssetLoader& { return loader_; }
  [[nodiscard]] auto Staging() const -> FakeStagingProvider&
  {
    return *staging_;
  }
  [[nodiscard]] auto Gfx() const -> FakeGraphics& { return *gfx_; }

private:
  std::shared_ptr<FakeGraphics> gfx_;
  std::unique_ptr<upload::UploadCoordinator> uploader_;
  std::shared_ptr<FakeStagingProvider> staging_;
  FakeAssetLoader loader_;
  std::unique_ptr<resources::GeometryResidency> residency_;
  std::uint32_t frame_ { 0U };
};

} // namespace oxygen::vortex::testing
