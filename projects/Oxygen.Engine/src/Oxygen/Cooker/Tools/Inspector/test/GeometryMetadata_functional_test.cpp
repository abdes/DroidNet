//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Tools/Inspector/GeometryMetadata.cpp

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <glm/vec3.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Cooker/Tools/Common/ToolApp.h>
#include <Oxygen/Cooker/Tools/Inspector/GeometryMetadata.h>
#include <Oxygen/Cooker/Tools/Inspector/test/InspectorReportTest.h>
#include <Oxygen/Cooker/test/Support/FileIo.h>
#include <Oxygen/Cooker/testing/DescriptorDefects.h>
#include <Oxygen/Cooker/testing/GeometryBuilder.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/Materialize.h>
#include <Oxygen/Cooker/testing/PakWorkspace.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/StableId.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Data/SurfaceInventory.h>
#include <Oxygen/Data/Vertex.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace geometry = oxygen::data::pak::geometry;
using oxygen::content::inspection::GeometryMetadataOptions;

//! `RunGeometryMetadataReport` as the tool runs it: the error, if any, goes to
//! stderr, and the result is the process exit code.
auto RunGeometryMetadataReport(const GeometryMetadataOptions& options) -> int
{
  return oxygen::content::toolkit::ExitCodeOf(std::cerr, [&] {
    return oxygen::content::inspection::RunGeometryMetadataReport(options);
  });
}

using oxygen::cooker::testing::LooseAsset;
using oxygen::cooker::testing::LooseCookedRoot;
using oxygen::cooker::testing::Materialize;
using oxygen::cooker::testing::PakWorkspace;
using oxygen::data::AssetKey;
using oxygen::data::SurfaceId;

constexpr auto kGeometryPath = "/Content/Geometry/Inspection.ogeo";
constexpr auto kSharedMaterialPath = "/Content/Materials/Shared.omat";
constexpr uint32_t kTriangleSize = 3U;

auto MakeSurfaceId(const uint8_t value) -> SurfaceId
{
  SurfaceId::ByteArray bytes {};
  bytes.back() = value;
  return SurfaceId::FromBytes(bytes);
}

struct GeometryFixture {
  uint8_t version = geometry::kGeometryAssetVersion;
  SurfaceId first_surface = MakeSurfaceId(1);
};

//! Adds the buffers shared by every LOD: one triangle's vertices and indices,
//! at table entries 1 and 2 (entry 0 is the reserved fallback).
auto AddTriangleBuffers(LooseCookedRoot& library) -> void
{
  const auto vertex_data = std::array<oxygen::data::Vertex, kTriangleSize> {};
  const auto index_data = std::array<uint32_t, kTriangleSize> { 0U, 1U, 2U };
  library.AddBuffer(std::as_bytes(std::span(vertex_data)),
    {
      .usage_flags = 0x01U,
      .element_stride = sizeof(oxygen::data::Vertex),
    });
  library.AddBuffer(std::as_bytes(std::span(index_data)),
    {
      .usage_flags = 0x02U,
      .element_format = static_cast<uint8_t>(oxygen::Format::kR32UInt),
    });
}

//! The `Content` library holding the triangle buffers.
auto ContentRoot() -> LooseCookedRoot
{
  auto library = LooseCookedRoot { "Content" };
  AddTriangleBuffers(library);
  return library;
}

//! The geometry of the inspection fixture: two LODs of the standard triangle
//! mesh, each drawing `first_surface` and the second surface, which casts no
//! shadows; the first surface has no material in the second LOD.
auto FixtureGeometry(const SurfaceId& first_surface)
  -> oxygen::cooker::testing::GeometryBuilder
{
  using oxygen::cooker::testing::GeometryBuilder;
  const auto material = AssetKey::FromVirtualPath(kSharedMaterialPath);
  const auto view = geometry::MeshViewDesc {
    .first_index = 0,
    .index_count = kTriangleSize,
    .first_vertex = 0,
    .vertex_count = kTriangleSize,
  };
  auto builder = GeometryBuilder { "Inspection" };
  for (uint32_t lod = 0; lod < 2U; ++lod) {
    // The triangle's vertices all lie at the origin.
    const auto index = builder.StandardLod(oxygen::ResourceIndexT { 1U },
      oxygen::ResourceIndexT { 2U }, glm::vec3 { 0.0F }, glm::vec3 { 0.0F });
    builder.Submesh(
      index, first_surface, lod == 1U ? AssetKey {} : material, { view });
    builder.Submesh(index, MakeSurfaceId(2), material, { view });
  }
  builder.SurfaceFlags(MakeSurfaceId(2), geometry::kSurfaceFlag_Visible);
  builder.DefaultLodPolicy({
    .type = geometry::LodPolicyType::kFixed,
    .lod_index = 1,
  });
  return builder;
}

//! The geometry asset. The retired version and the nil surface are defects
//! applied to the valid descriptor: the product loader would not let the
//! builder write them.
auto GeometryAsset(const GeometryFixture& fixture) -> LooseAsset
{
  using oxygen::cooker::testing::DescriptorDefects;
  // A nil surface is built as a valid one, then cleared.
  const auto nil_surface = fixture.first_surface.IsNil();
  const auto first_surface = nil_surface
    ? SurfaceId::FromStableIdentity("cleared-surface")
    : fixture.first_surface;
  const auto builder = FixtureGeometry(first_surface);
  auto asset = LooseAsset {
    .type = oxygen::data::AssetType::kGeometry,
    .leaf = "Geometry/Inspection.ogeo",
    .descriptor = builder.Bytes(),
    .references = builder.References(),
  };
  if (nil_surface) {
    DescriptorDefects::ClearSurface(asset.descriptor, first_surface);
  }
  if (fixture.version != geometry::kGeometryAssetVersion) {
    DescriptorDefects::SetVersion(asset.descriptor, fixture.version);
  }
  return asset;
}

//! The library that holds the inspection geometry `fixture` describes.
auto LibraryOf(const GeometryFixture& fixture = {}) -> LooseCookedRoot
{
  auto library = ContentRoot();
  library.Add(GeometryAsset(fixture));
  return library;
}

auto ExpectedLayoutRevision() -> oxygen::base::Sha256Digest
{
  const auto material = AssetKey::FromVirtualPath(kSharedMaterialPath);
  const auto surfaces = std::array {
    oxygen::data::Surface {
      .surface_id = MakeSurfaceId(1),
      .display_name = "Surface",
      .bindings = {
        { .lod_index = oxygen::data::LodIndex {}, .submesh_index = oxygen::data::SubmeshIndex {}, .default_material_key = material },
        { .lod_index = oxygen::data::LodIndex { 1U }, .submesh_index = oxygen::data::SubmeshIndex {}, .default_material_key = {} },
      },
      .defaults = std::nullopt,
    },
    oxygen::data::Surface {
      .surface_id = MakeSurfaceId(2),
      .display_name = "Surface",
      .bindings = {
        { .lod_index = oxygen::data::LodIndex {}, .submesh_index = oxygen::data::SubmeshIndex { 1U }, .default_material_key = material },
        { .lod_index = oxygen::data::LodIndex { 1U }, .submesh_index = oxygen::data::SubmeshIndex { 1U }, .default_material_key = material },
      },
      .defaults = std::nullopt,
    },
  };
  return oxygen::data::ComputeSurfaceLayoutRevision(surfaces).value();
}

class InspectorGeometryMetadataTest
  : public oxygen::content::inspection::testing::InspectorReportTest {
protected:
  //! Reports `source`, a root or a pak, or only its geometry `virtual_path`,
  //! as `name`; returns the exit code.
  auto Report(const std::filesystem::path& source,
    const std::string_view virtual_path = {},
    const std::string_view name = "geometries.json") -> int
  {
    return RunGeometryMetadataReport({
      .cooked_root = source.string(),
      .output = ReportPath(name).string(),
      .virtual_path = std::string(virtual_path),
    });
  }

  [[nodiscard]] auto ReadReport(
    const std::string_view name = "geometries.json") const -> nlohmann::json
  {
    auto report = ReadJson({
      .name = name,
      .schema = "oxygen.cooked-geometries.schema.json",
    });
    EXPECT_EQ(report.at("schema_version"),
      oxygen::content::inspection::kGeometryMetadataSchemaVersion);
    return report;
  }
};

NOLINT_TEST_F(InspectorGeometryMetadataTest, ReportsSeparateSurfacesAcrossLods)
{
  const auto root = WriteRoot(LibraryOf().Files());
  ASSERT_EQ(Report(root), 0);
  const auto report = ReadReport();
  ASSERT_EQ(report.at("geometries").size(), 1U);
  const auto& row = report.at("geometries").front();
  EXPECT_EQ(row.at("geometry_asset_key"),
    oxygen::data::to_string(
      AssetKey::FromVirtualPath("/Content/Geometry/Inspection.ogeo")));
  EXPECT_EQ(row.at("layout_revision"),
    oxygen::base::ToHexString(ExpectedLayoutRevision()));
  EXPECT_EQ(row.at("lod_policy"),
    nlohmann::json({ { "type", "fixed" }, { "lod_index", 1 } }));
  const auto& surfaces = row.at("surfaces");
  ASSERT_EQ(surfaces.size(), 2U);
  for (size_t surface_index = 0; surface_index < surfaces.size();
    ++surface_index) {
    const auto& surface = surfaces.at(surface_index);
    EXPECT_EQ(surface.at("surface_id"),
      oxygen::data::to_string(
        MakeSurfaceId(static_cast<uint8_t>(surface_index + 1))));
    EXPECT_EQ(surface.at("display_name"), "Surface");
    EXPECT_EQ(surface.at("visible"), true);
    EXPECT_EQ(surface.at("casts_shadows"), surface_index == 0);
    ASSERT_EQ(surface.at("bindings").size(), 2U);
    for (size_t lod = 0; lod < 2; ++lod) {
      const auto& binding = surface.at("bindings").at(lod);
      EXPECT_EQ(binding.at("lod_index"), lod);
      EXPECT_EQ(binding.at("submesh_index"), surface_index);
      const auto material = lod == 1 && surface_index == 0
        ? AssetKey {}
        : AssetKey::FromVirtualPath("/Content/Materials/Shared.omat");
      EXPECT_EQ(
        binding.at("default_material_key"), oxygen::data::to_string(material));
      // Each submesh draws one view of one triangle.
      EXPECT_EQ(binding.at("triangle_count"), kTriangleSize / 3U);
    }
  }
  ASSERT_EQ(Report(root), 0);
  EXPECT_EQ(ReadReport(), report);
}

//! A geometry that cannot be read is an incomplete row that says why, and
//! fails the report.
NOLINT_TEST_F(
  InspectorGeometryMetadataTest, UnreadableGeometryIsAnIncompleteRow)
{
  for (const auto& fixture : {
         GeometryFixture { .version = 1 },
         GeometryFixture { .first_surface = {} },
       }) {
    // Act
    const auto exit_code = Report(WriteRoot(LibraryOf(fixture).Files()));

    // Assert
    EXPECT_EQ(exit_code, 2);
    const auto report = ReadReport();
    EXPECT_EQ(report.at("complete"), false);
    ASSERT_EQ(report.at("geometries").size(), 1U);
    const auto& row = report.at("geometries").at(0);
    EXPECT_EQ(row.at("complete"), false);
    EXPECT_FALSE(row.at("diagnostic").get<std::string>().empty());
    EXPECT_TRUE(row.at("surfaces").empty());
  }
}

NOLINT_TEST_F(InspectorGeometryMetadataTest, FiltersByNativeVirtualPath)
{
  const auto root = WriteRoot(LibraryOf().Files());

  EXPECT_EQ(Report(root, "/Content/Geometry/Absent.ogeo"), 0);
  EXPECT_TRUE(ReadReport().at("geometries").empty());
}

//! A report never replaces a file of the root it reads.
NOLINT_TEST_F(InspectorGeometryMetadataTest, DoesNotOverwriteSourceDescriptor)
{
  // Arrange
  const auto library = LibraryOf();
  const auto files = library.Files();
  const auto stored = library.StoredPath("Geometry/Inspection.ogeo");
  const auto root = WriteRoot(files);

  // Act
  const auto exit_code = RunGeometryMetadataReport({
    .cooked_root = root.string(),
    .output = (root / stored).string(),
    .virtual_path = {},
  });

  // Assert
  EXPECT_EQ(exit_code, 1);
  EXPECT_EQ(oxygen::cooker::test::ReadBytes(root / stored), files.at(stored));
}

//! A pak reports the same surface inventory as the loose root it was packed
//! from.
NOLINT_TEST_F(InspectorGeometryMetadataTest, ReportsSurfacesFromAPak)
{
  // Arrange
  auto library = LibraryOf();
  library.Material("Materials/Shared.omat",
    oxygen::cooker::testing::MaterialBuilder { "Shared" });
  ASSERT_EQ(Report(WriteRoot(library.Files()), {}, "loose.json"), 0);
  auto workspace = PakWorkspace {};
  workspace.PackOrThrow(workspace.FullRequest({ workspace.Add(library) }));
  const auto pak = TempPath("content.pak");
  Materialize(workspace.Storage().Bytes(PakWorkspace::PakPath("out.pak")), pak);

  // Act
  const auto exit_code = Report(pak, kGeometryPath);

  // Assert
  ASSERT_EQ(exit_code, 0);
  EXPECT_EQ(ReadReport(), ReadReport("loose.json"));
}

} // namespace
