//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/ScenePrep/Extractors.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemProto.h>
#include <Oxygen/Vortex/ScenePrep/Types.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/ScenePrepTestFixture.h>

using oxygen::observer_ptr;
using oxygen::vortex::sceneprep::PreparedScene;
using oxygen::vortex::sceneprep::RenderItemProto;
using oxygen::vortex::sceneprep::VisibleShapeFilter;

using oxygen::scene::SceneNodeFlags;

using oxygen::vortex::sceneprep::testing::ScenePrepTestFixture;

namespace {

class VisibleShapeFilterTest : public ScenePrepTestFixture {
protected:
  auto SetUp() -> void override
  {
    // Delegate initialization to base fixture, then emulate the nullptr view
    // case used by the original test by placing a null-like context.
    ScenePrepTestFixture::SetUp();
    EmplaceContextWithView();
  }

  auto InvokeFilter() { VisibleShapeFilter(Context(), State(), Proto()); }
};

//! Verifies that when a scene node is marked invisible via its flags the
//! filter marks the proto as dropped and does not throw.
/*!
 Arrange: the node's effective visibility bit is set to false. Act: invoke the
 VisibleShapeFilter. Assert: the filter completes without throwing and the
 resulting proto is marked dropped.

 This test does not assume any further side-effects (such as changes to
 transform or geometry pointers) and only validates the "dropped" outcome.
*/
NOLINT_TEST_F(VisibleShapeFilterTest, InvisibleNode_Fails)
{
  // Mark node as invisible via flags
  ASSERT_TRUE(Node().GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false));
  UpdateScene();

  // Act & Assert: should not throw and proto must be dropped
  NOLINT_EXPECT_NO_THROW(InvokeFilter());
  EXPECT_TRUE(Proto().IsDropped());
}

//! Verifies that a visible node with geometry passes the filter and that
//! the proto is seeded with expected defaults.
/*!
 Arrange: geometry is prepared in the fixture SetUp() and the context uses a
 null-like view as configured by the fixture. Act: run VisibleShapeFilter.
 Assert: the proto is not dropped, is marked visible, has default shadow flags
 set, holds a non-null geometry pointer, and receives the expected world
 transform from the node.

 This test intentionally checks observable proto state only and avoids asserting
 on unspecified implementation details of proto initialization.
*/
NOLINT_TEST_F(VisibleShapeFilterTest, WithGeometry_PassesAndSeeds)
{
  // Geometry initialized in SetUp(); invoke filter and assert
  NOLINT_EXPECT_NO_THROW(VisibleShapeFilter(Context(), State(), Proto()));

  // Basic outcome checks
  EXPECT_FALSE(Proto().IsDropped());
  EXPECT_TRUE(Proto().IsVisible());

  // Default shadow flags expected for visible renderables in this fixture
  EXPECT_TRUE(Proto().CastsShadows());
  EXPECT_TRUE(Proto().ReceivesShadows());

  // Seeded geometry and transform
  EXPECT_NE(Proto().Geometry(), nullptr);
  EXPECT_EQ(Proto().GetWorldTransform(), WorldMatrix());
}

//! A shape that was added after the update of the scene has no row to be drawn
//! from yet.
NOLINT_TEST_F(VisibleShapeFilterTest, ShapeWithoutARowWaits)
{
  const auto gfx = std::make_shared<oxygen::vortex::testing::FakeGraphics>();
  auto prepared = PreparedScene { observer_ptr { gfx.get() }, scene_ };
  State().SetPreparedScene(observer_ptr<const PreparedScene> { &prepared });
  const auto node = Node().GetImpl();
  ASSERT_HAS_VALUE(node);

  auto early = RenderItemProto { node->get(), Node().GetHandle() };
  VisibleShapeFilter(Context(), State(), early);
  EXPECT_TRUE(early.IsDropped());

  UpdateScene();
  prepared.Prepare(oxygen::frame::SequenceNumber { 1U });
  auto later = RenderItemProto { node->get(), Node().GetHandle() };
  VisibleShapeFilter(Context(), State(), later);
  EXPECT_FALSE(later.IsDropped());
  EXPECT_EQ(later.GetShape(), prepared.FindShape(Node().GetHandle()));
}

} // namespace
