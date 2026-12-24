//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <stdexcept>

#include <glm/gtc/matrix_access.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/ScenePrep/Extractors.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemProto.h>
#include <Oxygen/Vortex/ScenePrep/Types.h>
#include <Oxygen/Vortex/ScenePrep/ViewSceneState.h>
#include <Oxygen/Vortex/test/Fixtures/ScenePrepTestFixture.h>
#include <Oxygen/Vortex/test/ScenePrep/ScenePrepHelpers.h>

using oxygen::vortex::sceneprep::RenderItemProto;
using oxygen::vortex::sceneprep::ScenePrepContext;
using oxygen::vortex::sceneprep::ViewSceneState;

using oxygen::data::LodIndex;
using oxygen::scene::DistancePolicy;
using oxygen::scene::FixedPolicy;
using oxygen::scene::Scene;
using oxygen::scene::ScreenSpaceErrorPolicy;

using oxygen::vortex::sceneprep::testing::MakeGeometryWithLods;
using oxygen::vortex::sceneprep::testing::ScenePrepTestFixture;

namespace {

class MeshResolverTest : public ScenePrepTestFixture {
protected:
  auto SetUp() -> void override
  {
    ScenePrepTestFixture::SetUp();
    // default context with base's default view
    EmplaceContextWithView();
  }
};

//! Verifies MeshResolver asserts (death) when the proto is marked dropped.
/*!
 This is a death test: a dropped proto is an invalid input to MeshResolver and
 should cause the implementation to terminate (test framework death
 expectation). No further state is asserted.
*/
NOLINT_TEST_F(MeshResolverTest, DroppedItem_Death)
{
  // Arrange
  MarkDropped();

  // Act + Assert: MeshResolver must fail fast for dropped protos
  NOLINT_EXPECT_DEATH(MeshResolver(Context(), State(), Proto()), ".*");
}

//! Verifies MeshResolver dies if the proto has no geometry set.
/*!
 MeshResolver requires a geometry pointer in the proto. Passing a proto without
 geometry is undefined behaviour for the resolver and should result in process
 termination (death test). The test does not examine state after the call.
*/
NOLINT_TEST_F(MeshResolverTest, ProtoNoGeometry_Death)
{
  // Arrange: proto is not dropped but geometry was not provided

  // Act + Assert: expect death due to missing geometry
  NOLINT_EXPECT_DEATH(MeshResolver(Context(), State(), Proto()), ".*");
}

//=== Positive paths: fixed LOD policy ---------------------------------------//

//! Verifies FixedPolicy selects LOD 0 when policy requests index 0.
/*!
 Arrange: geometry with 3 LODs and a FixedPolicy requesting LOD 0. Act: run
 MeshResolver. Assert: the proto's resolved mesh index matches the policy and a
 mesh pointer (possibly null only if the asset had null meshes) is set. We only
 require that the index is 0 and that ResolvedMesh() is truthy when the asset
 contains a mesh for that LOD.
*/
NOLINT_TEST_F(MeshResolverTest, FixedPolicy_SelectsLOD0)
{
  // Arrange: 3 LOD geometry and fixed policy 0
  const auto geom = MakeGeometryWithLods(3,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  Node().GetRenderable().SetLodPolicyOverride(
    FixedPolicy { .index = oxygen::data::LodIndex {} });

  // Act
  MeshResolver(Context(), State(), Proto());

  // Assert: index must match requested LOD
  EXPECT_EQ(Proto().ResolvedMeshIndex(), LodIndex { 0U });
  EXPECT_TRUE(static_cast<bool>(Proto().ResolvedMesh()));
}

//! Verifies FixedPolicy selects the requested LOD index when within range.
NOLINT_TEST_F(MeshResolverTest, FixedPolicy_SelectsLOD2)
{
  // Arrange: 3 LOD geometry and fixed policy 2
  const auto geom = MakeGeometryWithLods(3,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  Node().GetRenderable().SetLodPolicyOverride(
    FixedPolicy { .index = oxygen::data::LodIndex { 2U } });

  // Act
  MeshResolver(Context(), State(), Proto());

  // Assert
  EXPECT_EQ(Proto().ResolvedMeshIndex(), LodIndex { 2U });
  EXPECT_TRUE(static_cast<bool>(Proto().ResolvedMesh()));
}

//=== Distance policy: select based on normalized distance =================//

//! DistancePolicy chooses finer LOD when camera is very near the object.
NOLINT_TEST_F(MeshResolverTest, DistancePolicy_Near_SelectsFineLOD)
{
  // Arrange
  const auto geom = MakeGeometryWithLods(3,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  const DistancePolicy dp {
    .thresholds = { 2.0F, 10.0F },
    .hysteresis_ratio = 0.1F,
  };
  Node().GetRenderable().SetLodPolicyOverride(dp);

  // Place camera at the world-sphere center to get distance ~ 0
  const auto center
    = glm::vec3(glm::column(WorldMatrix(), 3)); // translation (0.2)
  ConfigureView(center, /*viewport_height*/ 720.0F);

  // Act
  MeshResolver(Context(), State(), Proto());

  // Assert: choose the finest LOD 0
  EXPECT_EQ(Proto().ResolvedMeshIndex(), LodIndex { 0U });
}

//! DistancePolicy chooses coarser LOD when camera is far from the object.
NOLINT_TEST_F(MeshResolverTest, DistancePolicy_Far_SelectsCoarseLOD)
{
  // Arrange
  const auto geom = MakeGeometryWithLods(3,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  const DistancePolicy dp {
    .thresholds = { 2.0F, 10.0F },
    .hysteresis_ratio = 0.1F,
  };
  Node().GetRenderable().SetLodPolicyOverride(dp);

  // Far camera to make normalized distance >> thresholds
  const auto center = glm::vec3(glm::column(WorldMatrix(), 3));
  ConfigureView(center + glm::vec3(100.0F, 0.0F, 0.0F), 720.0F);

  // Act
  MeshResolver(Context(), State(), Proto());

  // Assert: choose coarsest LOD 2
  EXPECT_EQ(Proto().ResolvedMeshIndex(), LodIndex { 2U });
}

//=== Screen-space error policy: selection via sse = f * r / z ========--=====//

//! ScreenSpaceErrorPolicy selects finer LOD when SSE indicates high error.
NOLINT_TEST_F(MeshResolverTest, ScreenSpaceErrorPolicy_NearHighSSE_SelectsFine)
{
  // Arrange
  const auto geom = MakeGeometryWithLods(3,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  const ScreenSpaceErrorPolicy sp {
    .enter_finer_sse = { 50.0F, 25.0F },
    .exit_coarser_sse = { 40.0F, 20.0F },
  };
  Node().GetRenderable().SetLodPolicyOverride(sp);

  // Camera ~ at center -> z ~= 0 -> clamped to 1e-6 -> very large SSE
  const auto center = glm::vec3(glm::column(WorldMatrix(), 3));
  ConfigureView(center, /*viewport_height*/ 1000.0F);

  // Act
  MeshResolver(Context(), State(), Proto());

  // Assert: select finest LOD 0
  EXPECT_EQ(Proto().ResolvedMeshIndex(), LodIndex { 0U });
}

//! ScreenSpaceErrorPolicy selects coarser LOD when SSE is low (far camera).
NOLINT_TEST_F(MeshResolverTest, ScreenSpaceErrorPolicy_FarLowSSE_SelectsCoarse)
{
  // Arrange
  const auto geom = MakeGeometryWithLods(3,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  const ScreenSpaceErrorPolicy sp {
    .enter_finer_sse = { 50.0F, 25.0F },
    .exit_coarser_sse = { 40.0F, 20.0F },
  };
  Node().GetRenderable().SetLodPolicyOverride(sp);

  // Far camera -> small sse -> coarser LOD. The node is scaled by 3, so its
  // world radius is 3 * sqrt(3): at 1000 units the SSE is about 2.6.
  const auto center = glm::vec3(glm::column(WorldMatrix(), 3));
  ConfigureView(center + glm::vec3(1000.0F, 0.0F, 0.0F), /*height*/ 1000.0F);

  // Act
  MeshResolver(Context(), State(), Proto());

  // Assert: coarsest LOD 2
  EXPECT_EQ(Proto().ResolvedMeshIndex(), LodIndex { 2U });
}

//! If focal length cannot be computed (viewport height zero) SSE is skipped.
/*!
 When viewport height is zero, focal length computation yields zero and the
 SSE-based selection must be skipped. The resolver should fall back to the
 default LOD (index 0).
*/
NOLINT_TEST_F(MeshResolverTest, ScreenSpaceErrorPolicy_NoFocal_FallbackLOD0)
{
  // Arrange: SSE policy but zero viewport height => focal length 0 => skip SSE
  const auto geom = MakeGeometryWithLods(3,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  const ScreenSpaceErrorPolicy sp {
    .enter_finer_sse = { 10.0F, 5.0F },
    .exit_coarser_sse = { 8.0F, 4.0F },
  };
  Node().GetRenderable().SetLodPolicyOverride(sp);
  const auto center = glm::vec3(glm::column(WorldMatrix(), 3));
  ConfigureView(center + glm::vec3(10.0F, 0.0F, 0.0F), /*height*/ 0.0F);

  // Act
  MeshResolver(Context(), State(), Proto());

  // Assert: no SSE selection performed -> default/fallback LOD 0
  EXPECT_EQ(Proto().ResolvedMeshIndex(), LodIndex { 0U });
}

//=== Negative: Fixed policy index beyond LOD count clamps to last =========//

//! Verifies that FixedPolicy index beyond available LODs clamps to the last
//! available LOD.
NOLINT_TEST_F(MeshResolverTest, FixedPolicy_IndexBeyondRange_ClampsToLast)
{
  // Arrange: geometry with 2 LODs but request LOD 10
  const auto geom = MakeGeometryWithLods(2,
    {
      -1,
      -1,
      -1,
    },
    {
      1,
      1,
      1,
    });
  SetGeometry(geom);
  SeedVisibilityAndTransform();
  Node().GetRenderable().SetLodPolicyOverride(
    FixedPolicy { .index = oxygen::data::LodIndex { 10U } });

  // Act
  MeshResolver(Context(), State(), Proto());

  // Assert: clamped to last LOD (index 1)
  EXPECT_EQ(Proto().ResolvedMeshIndex(), LodIndex { 1U });
  EXPECT_TRUE(static_cast<bool>(Proto().ResolvedMesh()));
}

//=== Each view has its own levels ===---------------------------------------//

//! A shape with three levels, looked at by views that remember what they show.
class ViewSceneStateTest : public MeshResolverTest {
protected:
  //! The shape then has the size of its meshes, which is the same at all
  //! levels.
  static constexpr auto kNoAssetBox = glm::vec3 { 0.0F };

  auto SetUp() -> void override
  {
    MeshResolverTest::SetUp();
    Node().GetRenderable().SetGeometry(
      MakeGeometryWithLods(3, kNoAssetBox, kNoAssetBox));
    // The view stays at its level between 1.8 and 2.2, and between 9 and 11.
    Node().GetRenderable().SetLodPolicyOverride(DistancePolicy {
      .thresholds = { 2.0F, 10.0F },
      .hysteresis_ratio = 0.1F,
    });
  }

  //! The level that a view shows from this distance, in radiuses of the shape.
  auto LookFrom(ViewSceneState& view, const float distance) -> LodIndex
  {
    const auto sphere = Node().GetRenderable().GetWorldBoundingSphere();
    ConfigureView(
      glm::vec3(sphere) + glm::vec3(distance * sphere.w, 0.0F, 0.0F), 720.0F);
    const auto node = Node().GetImpl();
    if (!node.has_value()) {
      throw std::logic_error("the node is no longer there");
    }
    RenderItemProto item { node->get(), Node().GetHandle() };
    item.SetVisible();
    item.SetGeometry(Node().GetRenderable().GetGeometry());
    view.BeginPreparation();
    MeshResolver(
      ScenePrepContext { oxygen::frame::SequenceNumber { 1 },
        oxygen::observer_ptr<const oxygen::ResolvedView> { view_.get() },
        *scene_, oxygen::observer_ptr { &view } },
      State(), item);
    view.EndPreparation();
    return item.ResolvedMeshIndex();
  }
};

//! A view near a shape and one far from it do not change the choice of the
//! other, and each stays at its level at the border.
NOLINT_TEST_F(ViewSceneStateTest, EachViewKeepsItsOwnLevel)
{
  ViewSceneState near;
  ViewSceneState far;
  EXPECT_EQ(LookFrom(near, 1.0F), LodIndex { 0U });
  EXPECT_EQ(LookFrom(far, 5.0F), LodIndex { 1U });

  for (int frame = 0; frame < 3; ++frame) {
    EXPECT_EQ(LookFrom(near, 2.1F), LodIndex { 0U });
    EXPECT_EQ(LookFrom(far, 1.9F), LodIndex { 1U });
  }
}

//! A geometry with fewer levels takes the place of the one that was shown.
NOLINT_TEST_F(ViewSceneStateTest, ALevelThatIsGoneIsNotShown)
{
  ViewSceneState view;
  EXPECT_EQ(LookFrom(view, 10.5F), LodIndex { 2U });

  Node().GetRenderable().SetGeometry(
    MakeGeometryWithLods(2, kNoAssetBox, kNoAssetBox));
  EXPECT_EQ(LookFrom(view, 10.5F), LodIndex { 1U });
}

//! A view does not remember what it no longer meets.
NOLINT_TEST_F(ViewSceneStateTest, AShapeThatIsNotMetIsForgotten)
{
  ViewSceneState view;
  EXPECT_EQ(LookFrom(view, 5.0F), LodIndex { 1U });
  EXPECT_EQ(view.FindLod(Node().GetHandle()), LodIndex { 1U });

  view.BeginPreparation();
  view.EndPreparation();
  EXPECT_FALSE(view.FindLod(Node().GetHandle()).has_value());
}

} // namespace
