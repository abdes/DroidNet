//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Each stage alone, with only the data that it reads. What they make together
// is in `SceneDraws_test.cpp`.

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/ext/matrix_transform.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Resources/ResidentMaterials.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/ScenePrep/ViewStages.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/ScenePrep/ScenePrepHelpers.h>

namespace oxygen::vortex::sceneprep::testing {
namespace {

  using ::testing::ElementsAre;
  using ::testing::IsEmpty;
  using ::testing::SizeIs;

  constexpr auto kNear = data::LodIndex { 0U };
  constexpr auto kFar = data::LodIndex { 1U };

  class StagesTest : public ::testing::Test {
  protected:
    //! A shape around a place on the X axis, with one draw at one LOD.
    auto AddShape(const float x, const data::LodIndex lod,
      const PassMaskBit kind) -> DrawIndex
    {
      const auto node
        = scene::NodeHandle { static_cast<std::uint32_t>(nodes_.size()), 1U };
      const auto row = shapes_.Add(
        { .node = node, .sphere = glm::vec4 { x, 0.0F, 0.0F, 1.0F } });
      const auto passes = PassMask { kind };
      const auto draw
        = draws_.Add({ .shape = row.index, .lod = lod }, { .passes = passes });
      bins_.Add(draw.index, BinOf(passes));
      prepared_.Add({
        .node = node,
        .row = row,
        .shown = true,
        .lods = { { .lod = lod, .draws = { { .row = draw } } } },
      });
      nodes_.push_back(node);
      return draw.index;
    }

    //! In a scene without any mesh or material.
    auto FilterDraws() -> std::vector<scene::NodeHandle>
    {
      return DrawsPreFilter(nodes_, shapes_, resources::ResidentMeshes {},
        resources::ResidentMaterials {}, prepared_, bins_, changed_);
    }

    std::shared_ptr<vortex::testing::FakeGraphics> gfx_
      = std::make_shared<vortex::testing::FakeGraphics>();
    PreparedShapes prepared_;
    ShapeRows shapes_ { observer_ptr { gfx_.get() } };
    DrawRows draws_ { observer_ptr { gfx_.get() } };
    DrawBins bins_ { observer_ptr { gfx_.get() } };
    ChangedRows<ShapeIndex> changed_;
    std::vector<scene::NodeHandle> nodes_;
  };

  //! The rows stay until the last view had a chance to take them over.
  NOLINT_TEST_F(StagesTest, DrawsWithoutTheirMeshAreOutdatedAndThenLetGo)
  {
    AddShape(0.0F, kNear, PassMaskBit::kOpaque);
    const auto shape = prepared_.Find(nodes_.front())->row.index;
    ASSERT_FALSE(prepared_.NeedsDraws(shape, kNear));

    const auto outdated = FilterDraws();
    EXPECT_THAT(outdated, ElementsAre(nodes_.front()));
    EXPECT_TRUE(prepared_.NeedsDraws(shape, kNear));
    EXPECT_EQ(draws_.ReleasedCount(), 0U);

    ReleaseOutdatedDraws(outdated, prepared_, draws_, bins_);
    EXPECT_EQ(draws_.ReleasedCount(), 1U);
    EXPECT_THAT(bins_.Draws(DrawBin::kSolid), IsEmpty());
    EXPECT_THAT(prepared_.Find(nodes_.front())->lods, IsEmpty());
  }

  NOLINT_TEST_F(StagesTest, HiddenShapeLeavesTheBinsAndKeepsItsRows)
  {
    AddShape(0.0F, kNear, PassMaskBit::kOpaque);
    prepared_.Change(nodes_.front(),
      [](PreparedShape& shape) -> void { shape.shown = false; });

    EXPECT_THAT(FilterDraws(), IsEmpty());
    EXPECT_THAT(bins_.Draws(DrawBin::kSolid), IsEmpty());
    EXPECT_EQ(draws_.ReleasedCount(), 0U);
    EXPECT_THAT(prepared_.Find(nodes_.front())->lods, SizeIs(1U));
  }

  //! Three windows in a row, and one that is only there for another view.
  NOLINT_TEST_F(StagesTest, TransparentDrawsGoFromFarToNear)
  {
    const auto middle = AddShape(20.0F, kNear, PassMaskBit::kTransparent);
    const auto nearest = AddShape(10.0F, kNear, PassMaskBit::kTransparent);
    const auto farthest = AddShape(30.0F, kNear, PassMaskBit::kTransparent);
    AddShape(25.0F, kFar, PassMaskBit::kTransparent);
    auto lods = ShownLods {};
    std::ranges::fill(lods.StartChoice(nodes_.size()), kNear.get());

    const auto look_along = [&](const float x) -> std::vector<DrawIndex> {
      constexpr auto kUp = glm::vec3 { 0.0F, 0.0F, 1.0F };
      const auto camera = ResolvedView { {
        .view_matrix
        = glm::lookAtRH(glm::vec3 { 0.0F }, glm::vec3 { x, 0.0F, 0.0F }, kUp),
      } };
      return SortTransparent(
        bins_, draws_, prepared_, shapes_, lods, ViewDepth { camera });
    };
    EXPECT_THAT(look_along(1.0F), ElementsAre(farthest, middle, nearest));
  }

  NOLINT_TEST_F(StagesTest, HiddenPartIsLeftOut)
  {
    const auto geometry = MakeGeometryWithLODSubmeshes({ 3U });
    const auto& mesh = *geometry->MeshAt(kNear);
    const auto scene = std::make_shared<scene::Scene>("Harbour");
    auto crate = scene->CreateNode("Crate");
    crate.GetRenderable().SetGeometry(geometry);
    ASSERT_TRUE(crate.GetRenderable().SetVisibilityOverride(
      mesh.SubMeshes()[1].SurfaceIdentity(), false));

    const auto node = scene->TryGetNodeImpl(crate.GetHandle());
    ASSERT_NE(node, nullptr);
    EXPECT_THAT(
      SubMeshVisibilityFilter(
        node->GetComponent<scene::detail::RenderableComponent>(), kNear, mesh),
      ElementsAre(data::SubmeshIndex { 0U }, data::SubmeshIndex { 2U }));
  }

} // namespace
} // namespace oxygen::vortex::sceneprep::testing
