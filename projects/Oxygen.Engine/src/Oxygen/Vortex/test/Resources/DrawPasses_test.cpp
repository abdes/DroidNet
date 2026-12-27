//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include <glm/vec3.hpp>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/ShaderReference.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Data/Vertex.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Resources/DrawPasses.h>
#include <Oxygen/Vortex/Types/DrawFlags.h>
#include <Oxygen/Vortex/Types/PassMask.h>

namespace oxygen::vortex::resources {
namespace {

  using data::MaterialDomain;
  using enum PassMaskBit;

  auto MakeMaterial(const MaterialDomain domain, const std::uint32_t flags = 0U)
    -> data::MaterialAsset
  {
    auto desc = data::pak::render::MaterialAssetDesc {};
    desc.material_domain = static_cast<std::uint8_t>(domain);
    desc.flags = flags;
    return data::MaterialAsset {
      data::AssetKey {},
      desc,
      std::vector<data::ShaderReference> {},
    };
  }

  //! One mesh view with this box.
  auto MakeMesh(const glm::vec3& min, const glm::vec3& max)
    -> std::unique_ptr<data::Mesh>
  {
    return data::MeshBuilder {}
      .WithVertices(std::vector<data::Vertex>(3U))
      .WithIndices(std::vector { 0U, 1U, 2U })
      .BeginSubMesh("Part", data::MaterialAsset::CreateDefault())
      .WithDescriptor({
        .surface_id = data::SurfaceId::Generate(),
        .mesh_view_count = 1U,
      })
      .WithMeshView({
        .index_count = 3U,
        .vertex_count = 3U,
        .bounding_box_min = { min.x, min.y, min.z },
        .bounding_box_max = { max.x, max.y, max.z },
      })
      .EndSubMesh()
      .Build();
  }

  NOLINT_TEST(DrawPassesTest, MaterialDecidesWhichPassDrawsAPart)
  {
    struct Case {
      MaterialDomain domain;
      std::uint32_t flags { 0U };
      PassMask expected;
    };
    for (const auto& [domain, flags, expected] : {
           Case {
             .domain = MaterialDomain::kOpaque,
             .expected = { kOpaque, kShadowCaster },
           },
           Case {
             .domain = MaterialDomain::kMasked,
             .expected = { kMasked, kShadowCaster },
           },
           // An opaque one with an alpha test has holes too.
           Case {
             .domain = MaterialDomain::kOpaque,
             .flags = data::pak::render::kMaterialFlag_AlphaTest,
             .expected = { kMasked, kShadowCaster },
           },
           Case {
             .domain = MaterialDomain::kOpaque,
             .flags = data::pak::render::kMaterialFlag_DoubleSided,
             .expected = { kOpaque, kShadowCaster, kDoubleSided },
           },
           // What light shines through casts no shadow.
           Case {
             .domain = MaterialDomain::kAlphaBlended,
             .expected = { kTransparent },
           },
         }) {
      SCOPED_TRACE(to_string(expected));
      const auto material = MakeMaterial(domain, flags);
      EXPECT_EQ(PassesOf(&material, {}), expected);
    }
  }

  NOLINT_TEST(DrawPassesTest, ShapeDecidesAboutShadowsAndWinding)
  {
    const auto material = MakeMaterial(MaterialDomain::kOpaque);
    EXPECT_EQ(
      PassesOf(&material, { .casts_shadows = false }), (PassMask { kOpaque }));
    EXPECT_EQ(PassesOf(&material, { .mirrored = true }),
      (PassMask { kOpaque, kShadowCaster, kReverseWinding }));

    EXPECT_EQ(PrimitiveFlagsOf({}), 0U);
    EXPECT_EQ(PrimitiveFlagsOf({ .receives_shadows = false }),
      static_cast<std::uint32_t>(
        DrawPrimitiveFlagBits::kDisableShadowReception));
    EXPECT_EQ(PrimitiveFlagsOf({ .is_static = true }),
      static_cast<std::uint32_t>(DrawPrimitiveFlagBits::kStaticShadowCaster));
  }

  NOLINT_TEST(DrawPassesTest, PartWithoutAUsableBoxHasNone)
  {
    constexpr auto kNaN = std::numeric_limits<float>::quiet_NaN();
    const auto box_of = [](const glm::vec3& min, const glm::vec3& max) -> auto {
      const auto mesh = MakeMesh(min, max);
      return FindBox(mesh->SubMeshes()[0].MeshViews()[0]);
    };
    const auto box = box_of({ 1.0F, 2.0F, 3.0F }, { 3.0F, 6.0F, 9.0F });
    ASSERT_HAS_VALUE(box);
    EXPECT_EQ(box->center, (glm::vec3 { 2.0F, 4.0F, 6.0F }));
    EXPECT_EQ(box->extent, (glm::vec3 { 1.0F, 2.0F, 3.0F }));

    EXPECT_FALSE(box_of(glm::vec3 { kNaN }, glm::vec3 { 1.0F }).has_value());
    EXPECT_FALSE(box_of(glm::vec3 { 1.0F }, glm::vec3 { 0.0F }).has_value());
  }

} // namespace
} // namespace oxygen::vortex::resources
