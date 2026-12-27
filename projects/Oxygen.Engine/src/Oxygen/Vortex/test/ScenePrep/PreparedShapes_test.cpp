//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <utility>

#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep::testing {
namespace {

  using ::testing::ElementsAre;
  using ::testing::IsEmpty;

  constexpr auto kNode = scene::NodeHandle { 4U, 1U };
  constexpr auto kShape = ShapeIndex { 2U };
  constexpr auto kNear = data::LodIndex { 0U };
  constexpr auto kFar = data::LodIndex { 1U };

  auto MakeShape() -> PreparedShape
  {
    return {
      .node = kNode,
      .row = { .index = kShape },
      .shown = true,
    };
  }

  //! What views ask for all shapes always says the same as the record.
  NOLINT_TEST(PreparedShapesTest, NeedsDrawsFollowsTheRecord)
  {
    auto shapes = PreparedShapes {};
    shapes.Add(MakeShape());
    EXPECT_TRUE(shapes.NeedsDraws(kShape, kNear));
    EXPECT_FALSE(shapes.NeedsDraws(ShapeIndex { 0U }, kNear))
      << "there is no such shape";

    shapes.Change(kNode, [](PreparedShape& shape) -> void {
      shape.lods.push_back({ .lod = kFar });
    });
    EXPECT_TRUE(shapes.NeedsDraws(kShape, kNear));
    EXPECT_FALSE(shapes.NeedsDraws(kShape, kFar));
    EXPECT_NE(shapes.Find(kNode)->DrawsAt(kFar), nullptr);

    shapes.Change(kNode, [](PreparedShape& shape) -> void {
      shape.lods.front().is_outdated = true;
    });
    EXPECT_TRUE(shapes.NeedsDraws(kShape, kFar));
    EXPECT_EQ(shapes.Find(kNode)->DrawsAt(kFar), nullptr);

    shapes.Change(
      kNode, [](PreparedShape& shape) -> void { shape.shown = false; });
    EXPECT_FALSE(shapes.NeedsDraws(kShape, kNear)) << "it is hidden";

    shapes.Change(
      kNode, [](PreparedShape& shape) -> void { shape.shown = true; });
    shapes.Remove(kNode);
    EXPECT_FALSE(shapes.NeedsDraws(kShape, kNear)) << "it is gone";
  }

  NOLINT_TEST(PreparedShapesTest, EachChangeGivesAnotherRevision)
  {
    auto shapes = PreparedShapes {};
    auto last = shapes.Revision();
    const auto is_new = [&] -> bool {
      return std::exchange(last, shapes.Revision()) != shapes.Revision();
    };
    EXPECT_NE(last, PreparedRevision {});

    shapes.Add(MakeShape());
    EXPECT_TRUE(is_new());
    EXPECT_THAT(shapes.Nodes(), ElementsAre(kNode));
    EXPECT_FALSE(is_new()) << "it was only read";
    shapes.Change(
      kNode, [](PreparedShape& shape) -> void { shape.mirrored = true; });
    EXPECT_TRUE(is_new());
    shapes.Remove(kNode);
    EXPECT_TRUE(is_new());
    EXPECT_THAT(shapes.Nodes(), IsEmpty());
  }

} // namespace
} // namespace oxygen::vortex::sceneprep::testing
