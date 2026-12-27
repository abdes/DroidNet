//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at <https://opensource.org/licenses/BSD-3-Clause>.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//
#include <algorithm>
#include <array>
#include <vector>

#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowRequest.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowCasterDependencies.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Types/LightFlags.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/MeshRevision.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>

namespace oxygen::vortex::shadows::internal {
namespace {

  struct CanonicalShadowRequestTest : ::testing::Test {
    ShadowCasterDependencies pool;
    std::array<ShadowCaster, 1> casters {};
    std::vector<ShadowCasterDependency> dependencies;
    LocalLight light;
    auto SetUp() -> void override
    {
      casters[0].record.node = scene::NodeHandle { 2, 1 };
      casters[0].sphere = glm::vec4(0, 0, -2, 0.5F);
      light.source_node = scene::NodeHandle { 3, 1 };
      light.range = 10;
      light.direction = glm::vec3(0, 0, -1);
      light.flags = kLocalLightFlagCastsShadows;
      pool.Build(casters, dependencies);
    }
    auto Request() -> LocalShadowRequest
    {
      LocalShadowRequest request;
      PreparedViewShadowInput view {
        .scene_generation = 7,
        .shadow_caster_dependencies = dependencies,
        .shadow_dependencies_available = true,
      };
      PrepareLocalShadowRequest(view, light, LightIndex { 0 },
        { .resolution = 512U, .strength = 1.0F }, request);
      return request;
    }
  };
  NOLINT_TEST_F(CanonicalShadowRequestTest,
    ForcedHashCollisionStillRequiresExactCasterEquality)
  {
    auto first = ShadowCasterRecord {};
    first.mesh_revision = MeshRevision { 1U };
    auto second = first;
    second.mesh_revision = MeshRevision { 2U };
    const auto a = pool.Intern(first, 123);
    const auto b = pool.Intern(second, 123);
    EXPECT_NE(a, b);
    EXPECT_EQ(pool.Intern(first, 123), a);
    EXPECT_EQ(pool.Intern(second, 123), b);
  }
  NOLINT_TEST_F(
    CanonicalShadowRequestTest, RebuildingSnapshotReusesUnchangedRecords)
  {
    const auto original = dependencies[0].record;
    pool.Build(casters, dependencies);
    EXPECT_EQ(dependencies[0].record, original);
    casters[0].record.place = scene::PlaceRevision { 2U };
    pool.Build(casters, dependencies);
    EXPECT_NE(dependencies[0].record, original);
    EXPECT_NE(*dependencies[0].record, *original);
  }
  NOLINT_TEST_F(
    CanonicalShadowRequestTest, RelevantCasterSetIsIndependentOfSelectionOrder)
  {
    auto second = *dependencies[0].record;
    second.submesh = oxygen::data::SubmeshIndex { 1U };
    auto dependency = dependencies[0];
    dependency.record
      = pool.Intern(second, dependencies[0].fingerprint); // forced collision
    dependencies.push_back(dependency);
    const auto original = Request();
    std::ranges::reverse(dependencies);
    const auto reordered = Request();
    EXPECT_EQ(original.content.hash, reordered.content.hash);
    EXPECT_EQ(original.content, reordered.content);
    dependencies.pop_back();
    EXPECT_NE(original.content, Request().content);
  }
  NOLINT_TEST_F(
    CanonicalShadowRequestTest, MembershipIncludesNewAndUnknownBoundCasters)
  {
    dependencies[0].sphere = glm::vec4(100, 0, 0, 1);
    EXPECT_TRUE(Request().content.casters.empty());
    dependencies[0].sphere = glm::vec4(0, 0, -2, 1);
    EXPECT_EQ(Request().content.casters.size(), 1U);
    dependencies[0].sphere = glm::vec4(0); // unknown: conservatively keep
    EXPECT_EQ(Request().content.casters.size(), 1U);
  }
  NOLINT_TEST_F(
    CanonicalShadowRequestTest, ConsumerOnlyPointBiasDoesNotInvalidateDepth)
  {
    const auto original = Request();
    light.shadow_bias = 4;
    light.shadow_normal_bias = 2;
    const auto changed = Request();
    EXPECT_EQ(original.content, changed.content);
    EXPECT_EQ(original.content.hash, changed.content.hash);
    EXPECT_NE(std::get<CubeLocalShadowRecord>(original.projection).depth_bias,
      std::get<CubeLocalShadowRecord>(changed.projection).depth_bias);
    light.kind = LocalLightKind::kSpot;
    light.shadow_bias = 0.01F;
    const auto spot = Request();
    light.shadow_bias = 0.02F;
    EXPECT_NE(spot.content, Request().content);
  }
  NOLINT_TEST_F(
    CanonicalShadowRequestTest, GeometryLodAndRasterChangesInvalidateContent)
  {
    const auto original = Request();
    casters[0].record.lod = oxygen::data::LodIndex { 1U };
    pool.Build(casters, dependencies);
    EXPECT_NE(original.content, Request().content);
    casters[0].record.lod = {};
    casters[0].record.state = PassMask { PassMaskBit::kDoubleSided };
    pool.Build(casters, dependencies);
    EXPECT_NE(original.content, Request().content);
    casters[0].record.state = {};
    casters[0].record.mesh_revision = MeshRevision { 2U };
    pool.Build(casters, dependencies);
    EXPECT_NE(original.content, Request().content);
    casters[0].record.mesh_revision = {};
    casters[0].record.material_revision = MaterialRevision { 2U };
    pool.Build(casters, dependencies);
    EXPECT_NE(original.content, Request().content);
  }
} // namespace
} // namespace oxygen::vortex::shadows::internal
