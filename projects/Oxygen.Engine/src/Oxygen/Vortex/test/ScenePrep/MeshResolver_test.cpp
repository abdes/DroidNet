//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/ScenePrep/Extractors.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemProto.h>
#include <Oxygen/Vortex/ScenePrep/ScenePrepContext.h>
#include <Oxygen/Vortex/ScenePrep/ScenePrepState.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/test/Fixtures/GeometryResidencyTest.h>
#include <Oxygen/Vortex/test/ScenePrep/ScenePrepHelpers.h>

namespace oxygen::vortex::sceneprep::testing {
namespace {

  using data::LodIndex;

  constexpr auto kShape = ShapeIndex { 0U };
  constexpr auto kNear = 1.0F;
  constexpr auto kFar = 100.0F;

  //! A crate with two LODs, and a view that has chosen one of them.
  class MeshResolverTest : public vortex::testing::GeometryResidencyTest {
  protected:
    auto SetUp() -> void override
    {
      GeometryResidencyTest::SetUp();
      geometry_
        = MakeGeometryWithLods(2U, glm::vec3 { -1.0F }, glm::vec3 { 1.0F });
      crate_ = scene_->CreateNode("Crate");
      crate_.GetRenderable().SetGeometry(geometry_);
      scene_->Update();
      inputs_.Put(kShape, glm::vec4 { 0.0F, 0.0F, 0.0F, 1.0F },
        scene::MakeLodBorders(
          scene::DistancePolicy {
            .thresholds = { 10.0F },
            .hysteresis_ratio = 0.1F,
          },
          geometry_->LodCount()));
      state_ = std::make_unique<ScenePrepState>(
        observer_ptr { &Residency() }, nullptr);
    }

    auto TearDown() -> void override
    {
      state_.reset();
      GeometryResidencyTest::TearDown();
    }

    //! Runs the stage for a view with these LODs, or for one without any.
    auto Resolve(const observer_ptr<ShownLods> lods) -> LodIndex
    {
      const auto node = crate_.GetImpl();
      if (!node) {
        ADD_FAILURE() << "the crate is gone";
        return {};
      }
      auto item = RenderItemProto { node->get(), crate_.GetHandle() };
      item.SetVisible();
      item.SetGeometry(geometry_);
      item.SetShape(kShape);
      MeshResolver(
        ScenePrepContext { frame::SequenceNumber { 1U },
          observer_ptr<const ResolvedView> { &resolved_view_ }, *scene_, lods },
        *state_, item);
      EXPECT_FALSE(item.IsDropped());
      EXPECT_NE(item.ResolvedMesh(), nullptr);
      EXPECT_EQ(
        item.ResolvedMesh(), geometry_->MeshAt(item.ResolvedMeshIndex()));
      return item.ResolvedMeshIndex();
    }

    auto LookFrom(const float distance) -> LodIndex
    {
      view_.Choose(inputs_, { .position = { distance, 0.0F, 0.0F } });
      return Resolve(observer_ptr { &view_ });
    }

    auto AskFor(const LodIndex lod) -> sceneprep::GeometryHandle
    {
      return Ask(geometry_->GetAssetKey(), geometry_->MeshAt(lod), lod.get());
    }

    std::shared_ptr<scene::Scene> scene_
      = std::make_shared<scene::Scene>("Harbour");
    scene::SceneNode crate_;
    std::shared_ptr<data::GeometryAsset> geometry_;
    ResolvedView resolved_view_ { ResolvedView::Params {
      .near_plane = 0.1F,
      .far_plane = 1000.0F,
    } };
    std::unique_ptr<ScenePrepState> state_;
    LodInputs inputs_;
    ShownLods view_;
  };

  NOLINT_TEST_F(MeshResolverTest, ItemThatWasDroppedIsRefused)
  {
    const auto node = crate_.GetImpl();
    ASSERT_HAS_VALUE(node);
    auto item = RenderItemProto { node->get(), crate_.GetHandle() };
    const auto context = ScenePrepContext { frame::SequenceNumber { 1U },
      observer_ptr<const ResolvedView> { &resolved_view_ }, *scene_ };
    NOLINT_EXPECT_DEATH(MeshResolver(context, *state_, item), ".*");
    item.SetGeometry(geometry_);
    item.MarkDropped();
    NOLINT_EXPECT_DEATH(MeshResolver(context, *state_, item), ".*");
  }

  NOLINT_TEST_F(MeshResolverTest, ViewWithoutLodsShowsTheFinest)
  {
    EXPECT_EQ(Resolve(nullptr), LodIndex { 0U });
  }

  //! Nothing of it can be drawn yet, so there is nothing to go on with.
  NOLINT_TEST_F(MeshResolverTest, NewShapeAsksOnlyForTheLodThatItShows)
  {
    EXPECT_EQ(LookFrom(kFar), LodIndex { 1U });
    EXPECT_EQ(Residency().GetStats().added, 0U);
  }

  NOLINT_TEST_F(MeshResolverTest, LastLodIsShownUntilTheNextOneIsThere)
  {
    AskFor(LodIndex { 0U });
    SendAndCount();
    BeginFrame();
    EXPECT_EQ(LookFrom(kNear), LodIndex { 0U });

    EXPECT_EQ(LookFrom(kFar), LodIndex { 0U });
    EXPECT_EQ(Residency().GetStats().added, 2U);
    EXPECT_EQ(LookFrom(kFar), LodIndex { 0U });
    SendAndCount();
    BeginFrameWithoutArrivals();
    EXPECT_EQ(LookFrom(kFar), LodIndex { 0U });

    BeginFrame();
    EXPECT_EQ(LookFrom(kFar), LodIndex { 1U });
    EXPECT_EQ(LookFrom(kNear), LodIndex { 0U });
    EXPECT_EQ(Residency().GetStats().added, 2U);
  }

  //! The scene has not been updated since, so the choice is for the old one.
  NOLINT_TEST_F(MeshResolverTest, NewGeometryWithFewerLodsIsShownAtOnce)
  {
    EXPECT_EQ(LookFrom(kFar), LodIndex { 1U });
    geometry_
      = MakeGeometryWithLods(1U, glm::vec3 { -1.0F }, glm::vec3 { 1.0F });
    crate_.GetRenderable().SetGeometry(geometry_);
    EXPECT_EQ(LookFrom(kFar), LodIndex { 0U });
  }

  //! The camera is back before the mesh has come.
  NOLINT_TEST_F(MeshResolverTest, LodThatIsNoLongerWantedIsNotShown)
  {
    AskFor(LodIndex { 0U });
    SendAndCount();
    BeginFrame();
    EXPECT_EQ(LookFrom(kFar), LodIndex { 0U });
    SendAndCount();
    BeginFrame();
    EXPECT_EQ(LookFrom(kNear), LodIndex { 0U });
  }

} // namespace
} // namespace oxygen::vortex::sceneprep::testing
