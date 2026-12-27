//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/Vertex.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Serio/Testing/TestBytes.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>
#include <Oxygen/Vortex/test/Fixtures/GeometryResidencyTest.h>

namespace {

using oxygen::data::BufferResource;
using oxygen::data::Vertex;

constexpr auto kVerticesPerTriangle = std::size_t { 3U };
constexpr auto kTriangleBytes
  = kVerticesPerTriangle * (sizeof(Vertex) + sizeof(std::uint32_t));

//! How meshes get to the GPU.
class MeshSendingTest : public oxygen::vortex::testing::GeometryResidencyTest {
};

NOLINT_TEST_F(MeshSendingTest, MeshIsReadyWhenAllOfItHasArrived)
{
  const auto handle = AskLoaded(MakeKey("rock"), MakeMesh());
  const auto asked = Residency().Meshes().LatestRevision();
  ASSERT_NE(Find(handle), nullptr);
  EXPECT_EQ(Find(handle)->state, State::kComing);

  EXPECT_EQ(SendAndCount(), kTriangleBytes);
  EXPECT_EQ(Residency().GetPendingUploadCount(), 2U);
  BeginFrameWithoutArrivals();
  EXPECT_EQ(Find(handle)->state, State::kComing);
  EXPECT_FALSE(Find(handle)->vertices.IsValid());
  EXPECT_EQ(Residency().Meshes().LatestRevision(), asked);

  BeginFrame();
  EXPECT_EQ(Find(handle)->state, State::kReady);
  EXPECT_TRUE(Find(handle)->vertices.IsValid());
  EXPECT_TRUE(Find(handle)->indices.IsValid());
  EXPECT_NE(Residency().Meshes().LatestRevision(), asked);
  EXPECT_EQ(Find(handle)->revision, Residency().Meshes().LatestRevision());
  EXPECT_EQ(Residency().GetPendingUploadCount(), 0U);
}

NOLINT_TEST_F(MeshSendingTest, MeshIsSentOnce)
{
  const auto key = MakeKey("rock");
  const auto mesh = MakeMesh();
  const auto handle = AskLoaded(key, mesh);
  EXPECT_EQ(SendAndCount(), kTriangleBytes);
  EXPECT_EQ(SendAndCount(), 0U);
  constexpr auto kFrames = 4U;
  for (auto frame = 0U; frame < kFrames; ++frame) {
    BeginFrame();
    EXPECT_EQ(AskLoaded(key, mesh), handle);
    EXPECT_EQ(SendAndCount(), 0U);
  }
}

NOLINT_TEST_F(MeshSendingTest, EachAssetAndLodIsAMeshOfItsOwn)
{
  const auto mesh = MakeMesh();
  const auto handle = AskLoaded(MakeKey("a"), mesh);

  EXPECT_NE(AskLoaded(MakeKey("a"), mesh, 1U), handle);
  EXPECT_NE(AskLoaded(MakeKey("b"), mesh), handle);
}

//! The GPU gets 32 bits for each index, whatever the mesh has.
NOLINT_TEST_F(MeshSendingTest, ShortIndicesAreWidened)
{
  const auto buffer
    = [](const auto& values, const auto usage, const std::uint32_t stride,
        const oxygen::Format format) -> auto {
    const auto bytes = std::as_bytes(std::span { values });
    return std::make_shared<BufferResource>(
      oxygen::data::pak::core::BufferResourceDesc {
        .data_offset = 0U,
        .size_bytes = static_cast<std::uint32_t>(bytes.size()),
        .usage_flags = static_cast<std::uint32_t>(usage),
        .element_stride = stride,
        .element_format = static_cast<std::uint8_t>(format),
      },
      oxygen::serio::testing::OwnedBytes(bytes));
  };
  constexpr auto kIndices = std::array<std::uint16_t, 3U> { 2U, 0U, 1U };
  const auto mesh = std::shared_ptr<const oxygen::data::Mesh> {
    oxygen::data::MeshBuilder {}
      .WithBufferResources(buffer(std::vector<Vertex>(kVerticesPerTriangle),
                             BufferResource::UsageFlags::kVertexBuffer,
                             sizeof(Vertex), oxygen::Format::kUnknown),
        buffer(kIndices, BufferResource::UsageFlags::kIndexBuffer, 0U,
          oxygen::Format::kR16UInt))
      .BeginSubMesh("Surface", oxygen::data::MaterialAsset::CreateDefault())
      .WithMeshView({
        .first_index = 0U,
        .index_count = 3U,
        .first_vertex = 0U,
        .vertex_count = 3U,
      })
      .EndSubMesh()
      .Build(),
  };

  std::ignore = AskLoaded(MakeKey("short"), mesh);
  EXPECT_EQ(SendAndCount(), kTriangleBytes);

  // The indices go last.
  auto sent = std::array<std::uint32_t, 3U> {};
  ASSERT_EQ(Staging().LastBytes().size(), sizeof(sent));
  std::memcpy(sent.data(), Staging().LastBytes().data(), sizeof(sent));
  EXPECT_TRUE(std::ranges::equal(sent, kIndices));
}

//=== Limits ================================================================//

class MeshPiecesTest : public MeshSendingTest {
protected:
  static constexpr auto kFrameBytes = std::size_t { 1000U };

  [[nodiscard]] auto Limits() const
    -> oxygen::vortex::resources::GeometryResidency::Limits override
  {
    return { .max_upload_bytes_per_frame = kFrameBytes };
  }
};

//! A mesh of any size takes no more upload memory than the limit of a frame.
NOLINT_TEST_F(MeshPiecesTest, LargeMeshIsSentInPieces)
{
  constexpr auto kTriangles = 20U;
  constexpr auto kMeshBytes = kTriangles * kTriangleBytes;
  constexpr auto kFrames = (kMeshBytes + kFrameBytes - 1U) / kFrameBytes;
  const auto handle = AskLoaded(MakeKey("cliff"), MakeMesh(kTriangles));

  auto total = std::size_t { 0U };
  for (std::size_t frame = 0U; frame < kFrames; ++frame) {
    EXPECT_FALSE(IsReady(handle));
    const auto bytes = SendAndCount();
    EXPECT_GT(bytes, 0U);
    EXPECT_LE(bytes, kFrameBytes);
    EXPECT_EQ(SendAndCount(), 0U);
    total += bytes;
    BeginFrame();
  }
  EXPECT_EQ(total, kMeshBytes);
  EXPECT_TRUE(IsReady(handle));
}

//! Pieces that follow each other leave no gap in the buffer.
NOLINT_TEST_F(MeshPiecesTest, PiecesFollowEachOther)
{
  constexpr auto kTriangles = 20U;
  std::ignore = AskLoaded(MakeKey("cliff"), MakeMesh(kTriangles));

  auto next = std::map<const oxygen::graphics::Buffer*, std::size_t> {};
  while (SendAndCount() != 0U) {
    for (const auto& copy : Gfx().buffer_log_.copies) {
      EXPECT_EQ(copy.dst_offset, next[copy.dst]);
      next[copy.dst] += copy.size;
    }
    BeginFrame();
  }
  ASSERT_EQ(next.size(), 2U);
  for (const auto& [buffer, size] : next) {
    EXPECT_EQ(size, buffer->GetSize());
  }
}

class MeshArrivalLimitTest : public MeshSendingTest {
protected:
  [[nodiscard]] auto Limits() const
    -> oxygen::vortex::resources::GeometryResidency::Limits override
  {
    return { .max_completion_visits_per_frame = 1U };
  }
};

NOLINT_TEST_F(MeshArrivalLimitTest, EachFrameLooksAtALimitedNumberOfPieces)
{
  const auto first = AskLoaded(MakeKey("a"), MakeMesh());
  const auto second = AskLoaded(MakeKey("b"), MakeMesh());
  std::ignore = SendAndCount();

  // Two pieces for each mesh, in the order of asking.
  constexpr auto kReady = std::array {
    std::pair { false, false },
    std::pair { true, false },
    std::pair { true, false },
    std::pair { true, true },
  };
  for (const auto& [first_ready, second_ready] : kReady) {
    BeginFrame();
    EXPECT_EQ(IsReady(first), first_ready);
    EXPECT_EQ(IsReady(second), second_ready);
  }
}

//=== Another mesh in its place =============================================//

NOLINT_TEST_F(MeshSendingTest, AnotherMeshTakesThePlaceOfTheOld)
{
  const auto key = MakeKey("rock");
  const auto old_mesh = MakeMesh();
  const auto handle = AskLoaded(key, old_mesh);
  std::ignore = SendAndCount();
  BeginFrame();
  const auto before = *Find(handle);
  ASSERT_EQ(before.state, State::kReady);
  const auto resources = ResourceCount();

  const auto new_mesh = MakeMesh(2U);
  EXPECT_EQ(AskLoaded(key, new_mesh), handle);
  EXPECT_EQ(Find(handle)->state, State::kComing);
  EXPECT_EQ(SendAndCount(), 2U * kTriangleBytes);
  // Frames on their way still draw the old one.
  EXPECT_EQ(ResourceCount(), resources + 2U);
  BeginFrame();
  EXPECT_EQ(Find(handle)->state, State::kReady);
  EXPECT_NE(Find(handle)->vertices, before.vertices);
  EXPECT_GT(Find(handle)->revision, before.revision);
  CompleteFrames();
  EXPECT_EQ(ResourceCount(), resources);
}

//! The old pieces arrive when nobody waits for them any more.
NOLINT_TEST_F(MeshArrivalLimitTest, PiecesOfTheOldMeshDoNotCount)
{
  const auto key = MakeKey("rock");
  const auto old_mesh = MakeMesh();
  const auto new_mesh = MakeMesh();
  const auto handle = AskLoaded(key, old_mesh);
  std::ignore = SendAndCount();
  std::ignore = AskLoaded(key, new_mesh);
  std::ignore = SendAndCount();
  EXPECT_EQ(Residency().GetPendingUploadCount(), 2U);

  for (auto piece = 0U; piece < 3U; ++piece) {
    BeginFrame();
    EXPECT_FALSE(IsReady(handle));
  }
  BeginFrame();
  EXPECT_TRUE(IsReady(handle));
}

//=== Failures ==============================================================//

NOLINT_TEST_F(MeshSendingTest, MeshThatCouldNotBeSentIsTriedAgain)
{
  const auto handle = AskLoaded(MakeKey("rock"), MakeMesh());
  Staging().SetFails(true);
  EXPECT_EQ(SendAndCount(), 0U);
  BeginFrame();
  EXPECT_EQ(SendAndCount(), 0U);
  EXPECT_EQ(Find(handle)->state, State::kComing);
  EXPECT_EQ(Residency().GetPendingUploadCount(), 0U);

  Staging().SetFails(false);
  BeginFrame();
  EXPECT_EQ(SendAndCount(), kTriangleBytes);
  BeginFrame();
  EXPECT_TRUE(IsReady(handle));
}

NOLINT_TEST_F(MeshSendingTest, MeshThatDidNotArriveIsSentAgain)
{
  const auto handle = AskLoaded(MakeKey("rock"), MakeMesh());
  std::ignore = SendAndCount();
  for (const auto& ticket : Residency().GetPendingUploadTickets()) {
    ASSERT_TRUE(ticket.Cancel());
  }
  BeginFrameWithoutArrivals();
  EXPECT_FALSE(IsReady(handle));

  EXPECT_EQ(SendAndCount(), kTriangleBytes);
  BeginFrame();
  EXPECT_TRUE(IsReady(handle));
}

//! It is checked once, and others are drawn all the same.
NOLINT_TEST_F(MeshSendingTest, MeshThatCannotBeDrawnStaysFailed)
{
  const auto key = MakeKey("broken");
  const auto broken = MakeBrokenMesh();
  const auto handle = AskLoaded(key, broken);
  ASSERT_NE(Find(handle), nullptr);
  EXPECT_EQ(Find(handle)->state, State::kFailed);
  const auto revision = Residency().Meshes().LatestRevision();
  EXPECT_EQ(AskLoaded(key, broken), handle);
  EXPECT_EQ(SendAndCount(), 0U);
  BeginFrame();
  EXPECT_EQ(Find(handle)->state, State::kFailed);
  EXPECT_EQ(Residency().Meshes().LatestRevision(), revision);

  const auto repaired = MakeMesh();
  EXPECT_EQ(AskLoaded(key, repaired), handle);
  EXPECT_EQ(SendAndCount(), kTriangleBytes);
  BeginFrame();
  EXPECT_TRUE(IsReady(handle));
}

} // namespace
