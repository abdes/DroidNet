//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <numeric>
#include <vector>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/Vertex.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureLightingFixture.h>

namespace oxygen::vortex::testing::exposure {

namespace {

  class LargeMeshGpuTest : public ExposureLightingGpuTest {
  protected:
    auto SetUp() -> void override
    {
      // Set up in any case: TearDown() also runs for a test that is skipped.
      ExposureLightingGpuTest::SetUp();
#ifndef NDEBUG
      GTEST_SKIP() << "it takes too long without optimization";
#endif
    }
  };

  constexpr auto kVertices = std::uint32_t { 10'000'003U };
  constexpr auto kIndices = std::uint32_t { 30'000'003U };

  //! Its last triangle, made of its last vertices, covers the view. All others
  //! are one point, and show nothing.
  auto MakeLargeMesh() -> std::shared_ptr<data::Mesh>
  {
    constexpr auto kCorners = std::array {
      glm::vec3 { -2.0F, -2.0F, -1.0F },
      glm::vec3 { 2.0F, -2.0F, -1.0F },
      glm::vec3 { 0.0F, 2.0F, -1.0F },
    };
    auto vertices = std::vector<data::Vertex>(kVertices);
    auto indices = std::vector<std::uint32_t>(kIndices);
    for (std::size_t i = 0U; i < kCorners.size(); ++i) {
      vertices[kVertices - kCorners.size() + i] = {
        .position = kCorners.at(i),
        .normal = { 0.0F, 0.0F, 1.0F },
        .texcoord = { 0.5F, 0.5F },
        .tangent = { 1.0F, 0.0F, 0.0F },
        .bitangent = { 0.0F, 1.0F, 0.0F },
        .color = { 1.0F, 1.0F, 1.0F, 1.0F },
      };
    }
    std::iota(std::prev(indices.end(), std::ssize(kCorners)), indices.end(),
      static_cast<std::uint32_t>(kVertices - kCorners.size()));
    return data::MeshBuilder {}
      .WithVertices(vertices)
      .WithIndices(indices)
      .BeginSubMesh("Radiance", data::MaterialAsset::CreateDefault())
      .WithMeshView({
        .first_index = 0U,
        .index_count = kIndices,
        .first_vertex = 0U,
        .vertex_count = kVertices,
      })
      .EndSubMesh()
      .Build();
  }

} // namespace

//! No limit but those of the format and of the graphics card. It takes several
//! frames to get there, and is drawn when all of it has arrived.
NOLINT_TEST_F(LargeMeshGpuTest, MeshOfTenMillionVerticesIsDrawn)
{
  auto description = data::pak::geometry::GeometryAssetDesc {};
  description.lod_count = 1U;
  for (auto axis = 0U; axis < 3U; ++axis) {
    description.bounding_box_min[axis] = -2.0F;
    description.bounding_box_max[axis] = 2.0F;
  }
  mesh_node.GetRenderable().SetGeometry(std::make_shared<data::GeometryAsset>(
    data::AssetKey::FromVirtualPath("/test/Exposure/Large.ogeo"), description,
    std::vector { MakeLargeMesh() }));
  constexpr auto kEmission = 4.0F;
  SetSurface(data::MaterialDomain::kOpaque, kEmission);

  constexpr auto kFrames = 12U;
  RenderSurface(false, 0.0F, kFrames);

  ASSERT_NE(probe->color, nullptr);
  const auto pixels = ReadFloatTexture(*probe->color);
  ASSERT_EQ(pixels.size(), 1U);
  EXPECT_NEAR(pixels.front().at(0), kEmission, 1e-3F);
}

} // namespace oxygen::vortex::testing::exposure
