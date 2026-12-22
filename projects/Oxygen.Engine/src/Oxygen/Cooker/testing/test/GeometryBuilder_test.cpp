//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <stdexcept>

#include <glm/common.hpp>
#include <glm/vec3.hpp>

#include <Oxygen/Content/ContentLoadError.h>
#include <Oxygen/Content/Loaders/GeometryLoader.h>
#include <Oxygen/Cooker/testing/GeometryBuilder.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Data/SurfaceInventory.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::ResourceIndexT;
using oxygen::content::ContentLoadFailure;
using oxygen::content::loaders::LoadGeometryAsset;
using oxygen::cooker::testing::BuildRefusal;
using oxygen::cooker::testing::DescriptorRefused;
using oxygen::cooker::testing::GeometryBuilder;
using oxygen::cooker::testing::LoadDescriptor;
using oxygen::data::CookedDefect;
namespace data = oxygen::data;
namespace geometry = oxygen::data::pak::geometry;

using Code = DescriptorRefused::Code;

//! The view of the first triangle of a mesh.
constexpr auto kTriangle = geometry::MeshViewDesc {
  .first_index = 0U,
  .index_count = 3U,
  .first_vertex = 0U,
  .vertex_count = 3U,
};

auto Surface(const char* name) -> data::SurfaceId
{
  return data::SurfaceId::FromStableIdentity(name);
}

//! A builder given no LOD is the procedural unit cube, which references
//! nothing and has the bounds of the mesh the product generates.
NOLINT_TEST(GeometryBuilderTest, WithoutLodsIsTheUnitCube)
{
  const auto cube = GeometryBuilder { "Crate" };

  const auto references = cube.References();
  const auto read = LoadDescriptor(cube.Bytes(), references, LoadGeometryAsset);

  EXPECT_EQ(read->GetAssetName(), "Crate");
  EXPECT_EQ(read->LodCount(), 1U);
  EXPECT_TRUE(references.Resources().empty());
  EXPECT_TRUE(references.Keys().empty());
  const auto generated = data::GenerateMeshBuffers("Cube/Mesh", {});
  ASSERT_HAS_VALUE(generated);
  auto low = generated->first.front().position;
  auto high = low;
  for (const auto& vertex : generated->first) {
    low = glm::min(low, vertex.position);
    high = glm::max(high, vertex.position);
  }
  EXPECT_EQ(read->BoundingBoxMin(), low);
  EXPECT_EQ(read->BoundingBoxMax(), high);
}

//! A standard LOD references its buffer rows, and each submesh its material,
//! if it names one; its authored bounds are its submeshes'.
NOLINT_TEST(GeometryBuilderTest, StandardLodBindsItsBuffersAndMaterials)
{
  constexpr auto kVertices = ResourceIndexT { 1U };
  constexpr auto kIndices = ResourceIndexT { 2U };
  const auto wood = data::AssetKey::FromVirtualPath("/Props/Wood.omat");
  auto chair = GeometryBuilder { "Chair" };
  const auto lod = chair.StandardLod(
    kVertices, kIndices, glm::vec3 { -0.5F }, glm::vec3 { 0.5F });
  chair.Submesh(lod, Surface("seat"), wood, { kTriangle })
    .Submesh(lod, Surface("legs"), {}, { kTriangle });

  const auto references = chair.References();
  const auto read
    = LoadDescriptor(chair.Bytes(), references, LoadGeometryAsset);

  ASSERT_EQ(read->LodCount(), 1U);
  const auto& mesh = *read->MeshAt(data::LodIndex { 0U });
  const auto& descriptor = mesh.Descriptor();
  ASSERT_HAS_VALUE(descriptor);
  const auto vertices = references.ResolveResource(
    descriptor->info.standard.vertex_buffer, data::ResourceKind::kBuffer);
  const auto indices = references.ResolveResource(
    descriptor->info.standard.index_buffer, data::ResourceKind::kBuffer);
  ASSERT_HAS_VALUE(vertices);
  ASSERT_HAS_VALUE(indices);
  EXPECT_EQ(*vertices, kVertices);
  EXPECT_EQ(*indices, kIndices);
  ASSERT_EQ(references.Keys().size(), 1U);
  EXPECT_EQ(references.Keys().front().key, wood);
  ASSERT_EQ(mesh.SubMeshes().size(), 2U);
  const auto& seat = mesh.SubMeshes().front();
  EXPECT_EQ(seat.SurfaceIdentity(), Surface("seat"));
  EXPECT_EQ(seat.BoundingBoxMin(), glm::vec3 { -0.5F });
  EXPECT_EQ(seat.BoundingBoxMax(), glm::vec3 { 0.5F });
}

//! LODs read back in the order they were added, a surface several of them
//! draw is listed once, and the geometry's bounds enclose every LOD.
NOLINT_TEST(GeometryBuilderTest, LodsShareSurfacesAndEncloseTheirBounds)
{
  auto tree = GeometryBuilder { "Tree" };
  const auto close = tree.StandardLod(ResourceIndexT { 1U },
    ResourceIndexT { 2U }, glm::vec3 { -1.0F }, glm::vec3 { 1.0F }, "Near");
  const auto distant = tree.StandardLod(ResourceIndexT { 3U },
    ResourceIndexT { 4U }, glm::vec3 { -2.0F }, glm::vec3 { 0.5F }, "Far");
  tree.Submesh(close, Surface("bark"), {}, { kTriangle })
    .Submesh(close, Surface("leaves"), {}, { kTriangle, kTriangle })
    .Submesh(distant, Surface("bark"), {}, { kTriangle });

  const auto read
    = LoadDescriptor(tree.Bytes(), tree.References(), LoadGeometryAsset);

  ASSERT_EQ(read->LodCount(), 2U);
  const auto& first = *read->MeshAt(data::LodIndex { 0U });
  EXPECT_EQ(first.GetName(), "Near");
  EXPECT_EQ(read->MeshAt(data::LodIndex { 1U })->GetName(), "Far");
  ASSERT_EQ(first.SubMeshes().size(), 2U);
  EXPECT_EQ(first.SubMeshes().back().MeshViews().size(), 2U);
  EXPECT_EQ(read->Surfaces().surfaces.size(), 2U);
  const auto* const bark = read->FindSurface(Surface("bark"));
  ASSERT_THAT(bark, ::testing::NotNull());
  EXPECT_EQ(bark->bindings.size(), 2U);
  EXPECT_EQ(read->BoundingBoxMin(), glm::vec3 { -2.0F });
  EXPECT_EQ(read->BoundingBoxMax(), glm::vec3 { 1.0F });
}

//! The default LOD policy and the defaults of each surface read back; a
//! surface without any is visible and casts shadows.
NOLINT_TEST(GeometryBuilderTest, DefaultsReadBack)
{
  auto window = GeometryBuilder { "Window" };
  const auto lod = window.ProceduralLod();
  window.Submesh(lod, Surface("glass"))
    .Submesh(lod, Surface("frame"))
    .SurfaceFlags(Surface("glass"), geometry::kSurfaceFlag_Visible)
    .DefaultLodPolicy({ .lod_index = 1U });

  const auto read
    = LoadDescriptor(window.Bytes(), window.References(), LoadGeometryAsset);

  const auto& policy = read->DefaultLodPolicy();
  ASSERT_HAS_VALUE(policy);
  EXPECT_EQ(policy->type, geometry::LodPolicyType::kFixed);
  EXPECT_EQ(policy->lod_index, 1U);
  const auto* const glass = read->FindSurface(Surface("glass"));
  ASSERT_THAT(glass, ::testing::NotNull());
  EXPECT_EQ(glass->defaults,
    (data::SurfaceDefaults { .visible = true, .casts_shadows = false }));
  const auto* const frame = read->FindSurface(Surface("frame"));
  ASSERT_THAT(frame, ::testing::NotNull());
  EXPECT_EQ(frame->defaults,
    (data::SurfaceDefaults { .visible = true, .casts_shadows = true }));
}

//! A geometry sets only the surface flags and the LOD policy types the format
//! defines, holds no more LODs than it allows, and its surfaces have an
//! identity.
NOLINT_TEST(GeometryBuilderTest, RefusesWhatTheLoaderRefuses)
{
  auto flagged = GeometryBuilder { "Crate" };
  flagged.Submesh(flagged.ProceduralLod(), Surface("crate"))
    .SurfaceFlags(Surface("crate"), 1U << 31U);
  auto of_no_policy = GeometryBuilder { "Crate" };
  of_no_policy.DefaultLodPolicy(
    { .type = static_cast<geometry::LodPolicyType>(0xFFU) });
  auto of_many_lods = GeometryBuilder { "Crate" };
  for (uint32_t lod = 0U; lod <= geometry::kMaxLodCount; ++lod) {
    of_many_lods.Submesh(of_many_lods.ProceduralLod(), Surface("crate"));
  }
  auto nameless = GeometryBuilder { "Crate" };
  nameless.Submesh(nameless.ProceduralLod(), {});

  EXPECT_EQ(BuildRefusal([&flagged] -> auto { return flagged.Bytes(); }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(
    BuildRefusal([&of_no_policy] -> auto { return of_no_policy.Bytes(); }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(
    BuildRefusal([&of_many_lods] -> auto { return of_many_lods.Bytes(); }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(BuildRefusal([&nameless] -> auto { return nameless.Bytes(); }),
    Code(ContentLoadFailure::kContentInvalid));
}

//! The loader refuses a LOD without a submesh, but with no code to give.
NOLINT_TEST(GeometryBuilderTest, LodWithoutASubmeshIsRefusedWithoutACode)
{
  auto bare = GeometryBuilder { "Crate" };
  static_cast<void>(bare.ProceduralLod());

  EXPECT_THROW(
    static_cast<void>(BuildRefusal([&bare] -> auto { return bare.Bytes(); })),
    std::logic_error);
}

//! What no cook could describe is a mistake of the test, refused where it is
//! made: an unknown procedural mesh, a submesh of a LOD the geometry lacks,
//! views of a procedural mesh and a standard submesh without any.
NOLINT_TEST(GeometryBuilderTest, MisuseIsAnInvalidArgument)
{
  auto crate = GeometryBuilder { "Crate" };
  const auto procedural = crate.ProceduralLod();
  const auto standard = crate.StandardLod(ResourceIndexT { 1U },
    ResourceIndexT { 2U }, glm::vec3 { -1.0F }, glm::vec3 { 1.0F });

  EXPECT_THROW(crate.ProceduralLod("Teapot/Mesh"), std::invalid_argument);
  EXPECT_THROW(
    crate.Submesh(standard + 1U, Surface("crate")), std::invalid_argument);
  EXPECT_THROW(crate.Submesh(procedural, Surface("crate"), {}, { kTriangle }),
    std::invalid_argument);
  EXPECT_THROW(
    crate.Submesh(standard, Surface("crate")), std::invalid_argument);
}

} // namespace
