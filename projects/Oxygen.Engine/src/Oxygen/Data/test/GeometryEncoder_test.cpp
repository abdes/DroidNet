//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Data/GeometryEncoder.h

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/Loaders/GeometryLoader.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryEncoder.h>
#include <Oxygen/Data/MeshType.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
namespace geometry = oxygen::data::pak::geometry;
using data::EncodeGeometry;
using data::GeometryContent;
using oxygen::content::loaders::LoadGeometryAsset;
using oxygen::cooker::testing::GeometryRefusal;
using oxygen::cooker::testing::LoadDescriptor;

auto Surface(const char* identity) -> data::SurfaceId
{
  return data::SurfaceId::FromStableIdentity(identity);
}

//! A view of `triangles` triangles.
auto Triangles(const uint32_t triangles) -> geometry::MeshViewDesc
{
  return { .index_count = triangles * 3U, .vertex_count = triangles * 3U };
}

//! A submesh's name and the surface it draws.
struct Named final {
  std::string name;
  std::string surface;
};

//! A submesh named and drawing the surface `named` gives, in `views`.
auto SubmeshOf(GeometryContent& content, const Named& named,
  std::vector<geometry::MeshViewDesc> views) -> data::GeometrySubmesh
{
  auto submesh = data::GeometrySubmesh {};
  submesh.record.surface_id = Surface(named.surface.c_str());
  submesh.record.name_offset = content.strings.Add(named.name);
  submesh.views = std::move(views);
  return submesh;
}

//! A standard mesh of the buffers `TreeBuffers` binds, without submeshes.
auto StandardMesh() -> data::GeometryMesh
{
  auto mesh = data::GeometryMesh {};
  mesh.record.mesh_type = static_cast<uint8_t>(data::MeshType::kStandard);
  mesh.record.info.standard.vertex_buffer = data::ResourceReferenceIndex { 0U };
  mesh.record.info.standard.index_buffer = data::ResourceReferenceIndex { 1U };
  return mesh;
}

//! The references of `Tree`: its vertex buffer, then its index buffer.
auto TreeBuffers() -> oxygen::Result<data::AssetReferences, std::string>
{
  return data::AssetReferences::Create(
    {
      {
        .kind = data::ResourceKind::kBuffer,
        .index = oxygen::ResourceIndexT { 1U },
      },
      {
        .kind = data::ResourceKind::kBuffer,
        .index = oxygen::ResourceIndexT { 2U },
      },
    },
    {});
}

//! A tree of two LODs: bark in one view and leaves in two up close, bark
//! alone far away.
auto Tree() -> GeometryContent
{
  auto content = GeometryContent {};
  content.record.header.name_offset = content.strings.Add("Tree");
  auto close = StandardMesh();
  close.submeshes = {
    SubmeshOf(
      content, { .name = "Trunk", .surface = "bark" }, { Triangles(1U) }),
    SubmeshOf(content, { .name = "Crown", .surface = "leaves" },
      { Triangles(2U), Triangles(3U) }),
  };
  auto distant = StandardMesh();
  distant.submeshes = {
    SubmeshOf(
      content, { .name = "Trunk", .surface = "bark" }, { Triangles(4U) }),
  };
  content.meshes = { std::move(close), std::move(distant) };
  content.surfaces = {
    { .surface_id = Surface("bark"), .flags = 0U },
    {
      .surface_id = Surface("leaves"),
      .flags = geometry::kSurfaceFlag_Visible,
    },
  };
  return content;
}

//! A geometry of one procedural mesh `name`, with `params`.
auto ProceduralGeometry(const std::string& name, std::vector<std::byte> params)
  -> GeometryContent
{
  auto content = GeometryContent {};
  content.record.header.name_offset = content.strings.Add("Shape");
  auto mesh = data::GeometryMesh {};
  mesh.record.name_offset = content.strings.Add(name);
  mesh.record.mesh_type = static_cast<uint8_t>(data::MeshType::kProcedural);
  mesh.procedural_params = std::move(params);
  mesh.submeshes = {
    SubmeshOf(
      content, { .name = "Side", .surface = "side" }, { Triangles(1U) }),
  };
  content.meshes = { std::move(mesh) };
  content.surfaces = { { .surface_id = Surface("side"), .flags = 0U } };
  return content;
}

//! The triangles of each view of `submesh`.
auto TrianglesOf(const data::SubMesh& submesh) -> std::vector<uint32_t>
{
  auto triangles = std::vector<uint32_t> {};
  std::ranges::transform(submesh.MeshViews(), std::back_inserter(triangles),
    [](const data::MeshView& view) -> uint32_t {
      return view.IndexCount() / 3U;
    });
  return triangles;
}

//! The product reader reads back each LOD's submeshes with their own views.
NOLINT_TEST(GeometryEncoderTest, LodsReadBackWithTheirSubmeshesAndViews)
{
  const auto references = TreeBuffers();
  ASSERT_TRUE(references);

  const auto bytes = EncodeGeometry(Tree());

  EXPECT_EQ(GeometryRefusal(bytes), std::nullopt);
  const auto read = LoadDescriptor(bytes, *references, LoadGeometryAsset);
  EXPECT_EQ(read->GetAssetName(), "Tree");
  ASSERT_EQ(read->LodCount(), 2U);
  const auto close = read->MeshAt(data::LodIndex { 0U })->SubMeshes();
  ASSERT_EQ(close.size(), 2U);
  EXPECT_EQ(close.front().GetName(), "Trunk");
  EXPECT_THAT(TrianglesOf(close.front()), ::testing::ElementsAre(1U));
  EXPECT_EQ(close.back().GetName(), "Crown");
  EXPECT_EQ(close.back().SurfaceIdentity(), Surface("leaves"));
  EXPECT_THAT(TrianglesOf(close.back()), ::testing::ElementsAre(2U, 3U));
  const auto distant = read->MeshAt(data::LodIndex { 1U })->SubMeshes();
  ASSERT_EQ(distant.size(), 1U);
  EXPECT_THAT(TrianglesOf(distant.front()), ::testing::ElementsAre(4U));
}

//! The encoder counts what the content holds, whatever its records say.
NOLINT_TEST(GeometryEncoderTest, CountsComeFromTheContent)
{
  auto miscounted = Tree();
  miscounted.record.lod_count = 9U;
  miscounted.record.surface_count = 9U;
  miscounted.meshes.front().record.submesh_count = 9U;
  miscounted.meshes.front().record.mesh_view_count = 9U;
  miscounted.meshes.front().submeshes.front().record.mesh_view_count = 9U;

  EXPECT_EQ(EncodeGeometry(miscounted), EncodeGeometry(Tree()));
}

//! A procedural mesh's parameters follow its record, and the submeshes them.
NOLINT_TEST(GeometryEncoderTest, ProceduralParametersPrecedeTheSubmeshes)
{
  const auto params = std::vector {
    std::byte { 0xA1U },
    std::byte { 0xB2U },
    std::byte { 0xC3U },
  };

  const auto bytes = EncodeGeometry(ProceduralGeometry("Cube/Mesh", params));
  const auto without = EncodeGeometry(ProceduralGeometry("Cube/Mesh", {}));

  constexpr auto kParamsAt
    = sizeof(geometry::GeometryAssetDesc) + sizeof(geometry::MeshDesc);
  ASSERT_EQ(bytes.size(), without.size() + params.size());
  const auto written = std::span { bytes }.subspan(kParamsAt);
  EXPECT_TRUE(std::ranges::equal(written.first(params.size()), params));
  EXPECT_TRUE(std::ranges::equal(
    written.subspan(params.size()), std::span { without }.subspan(kParamsAt)));
  EXPECT_EQ(GeometryRefusal(without), std::nullopt);
}

//! Only a procedural mesh has a place for parameters.
NOLINT_TEST(GeometryEncoderTest, RefusesParametersOfAStandardMesh)
{
  auto content = Tree();
  content.meshes.front().procedural_params = { std::byte { 1U } };

  EXPECT_THROW(
    static_cast<void>(EncodeGeometry(content)), std::invalid_argument);
}

} // namespace
