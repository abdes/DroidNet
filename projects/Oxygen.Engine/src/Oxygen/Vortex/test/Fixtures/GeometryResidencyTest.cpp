//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <numeric>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/Vertex.h>
#include <Oxygen/Graphics/Common/Detail/DeferredReclaimer.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/GeometryRef.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/Upload/UploaderTag.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>
#include <Oxygen/Vortex/test/Fixtures/GeometryResidencyTest.h>

namespace oxygen::vortex::upload::internal {
auto UploaderTagFactory::Get() noexcept -> UploaderTag
{
  return UploaderTag {};
}
} // namespace oxygen::vortex::upload::internal

namespace oxygen::vortex::internal {
auto RendererTagFactory::Get() noexcept -> RendererTag
{
  return RendererTag {};
}
} // namespace oxygen::vortex::internal

namespace oxygen::vortex::testing {

namespace {

  constexpr auto kFramesInFlight = 2U;
  //! That of the largest constants of a pass.
  constexpr auto kStagingAlignment = 16U;
  constexpr auto kTriangleVertices = 3U;

  [[nodiscard]] auto Build(const std::vector<data::Vertex>& vertices)
    -> std::shared_ptr<const data::Mesh>
  {
    auto indices = std::vector<std::uint32_t>(vertices.size());
    std::ranges::iota(indices, 0U);
    const auto count = static_cast<std::uint32_t>(vertices.size());
    return data::MeshBuilder {}
      .WithVertices(vertices)
      .WithIndices(indices)
      .BeginSubMesh("Surface", data::MaterialAsset::CreateDefault())
      .WithMeshView({
        .first_index = 0U,
        .index_count = count,
        .first_vertex = 0U,
        .vertex_count = count,
      })
      .EndSubMesh()
      .Build();
  }

} // namespace

auto GeometryResidencyTest::MakeKey(const std::string_view name)
  -> data::AssetKey
{
  return data::AssetKey::FromVirtualPath(
    "/Engine/Tests/Vortex/Geometry/" + std::string { name } + ".ogeo");
}

auto GeometryResidencyTest::MakeMesh(const std::uint32_t triangles) -> Mesh
{
  auto vertices
    = std::vector<data::Vertex>(std::size_t { triangles } * kTriangleVertices);
  for (std::size_t i = 0U; i < vertices.size(); ++i) {
    vertices[i].position.x = static_cast<float>(i);
  }
  return Build(vertices);
}

auto GeometryResidencyTest::MakeBrokenMesh() -> Mesh
{
  auto vertices = std::vector<data::Vertex>(kTriangleVertices);
  vertices.back().position.x = std::numeric_limits<float>::quiet_NaN();
  return Build(vertices);
}

auto GeometryResidencyTest::SetUp() -> void
{
  gfx_ = std::make_shared<FakeGraphics>();
  gfx_->CreateCommandQueues(graphics::SingleQueueStrategy());
  uploader_ = std::make_unique<upload::UploadCoordinator>(
    observer_ptr { gfx_.get() }, upload::DefaultUploadPolicy());
  staging_ = std::make_shared<FakeStagingProvider>(
    upload::internal::UploaderTagFactory::Get(),
    uploader_->CreateRingBufferStaging(
      frame::SlotCount { kFramesInFlight }, kStagingAlignment));
  residency_ = std::make_unique<resources::GeometryResidency>(
    observer_ptr { gfx_.get() }, observer_ptr { uploader_.get() },
    observer_ptr { staging_.get() }, observer_ptr { &loader_ }, Limits());
  BeginFrame();
}

auto GeometryResidencyTest::TearDown() -> void
{
  // It retires its buffers, which the graphics has to let go.
  residency_.reset();
  staging_.reset();
  uploader_.reset();
  gfx_->Flush();
  gfx_->GetDeferredReclaimer().OnRendererShutdown();
}

auto GeometryResidencyTest::BeginFrame() -> void
{
  uploader_->OnFrameStart(internal::RendererTagFactory::Get(),
    frame::Slot { frame_ % kFramesInFlight });
  BeginFrameWithoutArrivals();
}

auto GeometryResidencyTest::BeginFrameWithoutArrivals() -> void
{
  residency_->OnFrameStart(internal::RendererTagFactory::Get(),
    frame::Slot { frame_++ % kFramesInFlight });
}

auto GeometryResidencyTest::CompleteFrames() const -> void
{
  gfx_->GetDeferredReclaimer().ProcessAllDeferredReleases();
}

auto GeometryResidencyTest::Ask(const data::AssetKey& key, const Mesh& mesh,
  const std::uint32_t lod) -> sceneprep::GeometryHandle
{
  return residency_->GetOrAllocate({
    .asset_key = key,
    .lod_index = data::LodIndex { lod },
    .mesh = mesh,
  });
}

auto GeometryResidencyTest::AskLoaded(const data::AssetKey& key,
  const Mesh& mesh, const std::uint32_t lod) -> sceneprep::GeometryHandle
{
  loader_.SetAssetLoaded(key);
  return Ask(key, mesh, lod);
}

auto GeometryResidencyTest::IsReady(
  const sceneprep::GeometryHandle handle) const -> bool
{
  const auto mesh = Find(handle);
  return mesh != nullptr && mesh->state == State::kReady;
}

auto GeometryResidencyTest::SendAndCount() -> std::size_t
{
  auto& copies = gfx_->buffer_log_.copies;
  copies.clear();
  residency_->EnsureFrameResources();
  auto bytes = std::size_t { 0U };
  for (const auto& copy : copies) {
    bytes += copy.size;
  }
  return bytes;
}

auto GeometryResidencyTest::ResourceCount() const -> std::size_t
{
  return gfx_->GetResourceRegistry().GetRegisteredResourceCount();
}

} // namespace oxygen::vortex::testing
