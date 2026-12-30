//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <functional>
#include <memory>

#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/WorldPlace.h>
#include <Oxygen/Scene/test/SceneTest.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::Quat;
using oxygen::Vec3;
using oxygen::scene::PointLight;
using oxygen::scene::Scene;
using oxygen::scene::SceneNode;
using oxygen::scene::testing::Present;

constexpr auto kHalf = 0.5F;
constexpr auto kNoTurn = Quat { 1.0F, 0.0F, 0.0F, 0.0F };

//! A ship with a lamp on it, as the loop of an engine moves them.
class DrawnPlacesTest : public ::testing::Test {
protected:
  void SetUp() override
  {
    lamp_ = Present(scene_->CreateChildNode(ship_, "lamp"));
    ASSERT_TRUE(lamp_.GetTransform().SetLocalPosition({ 0.0F, 0.0F, 1.0F }));
    Tick([] -> void { });
  }

  auto Tick(const std::function<void()>& rules) -> void
  {
    scene_->BeginTick();
    rules();
    scene_->EndTick();
    scene_->Update();
  }

  auto Draw(const float part) -> void
  {
    scene_->Update();
    scene_->UpdateDrawnPlaces(part);
  }

  static auto Move(SceneNode& node, const Vec3& position) -> void
  {
    EXPECT_TRUE(node.GetTransform().SetLocalPosition(position));
  }

  //! Where the picture has it.
  static auto DrawnAt(const SceneNode& node) -> Vec3
  {
    const auto transform = node.GetTransform();
    const auto drawn = transform.GetDrawnPlace();
    return drawn ? drawn->Position() : Present(transform.GetWorldPosition());
  }

  // NOLINTBEGIN(*-non-private-member-variables-in-classes)
  std::shared_ptr<Scene> scene_ { std::make_shared<Scene>("harbour") };
  SceneNode ship_ { scene_->CreateNode("ship") };
  SceneNode lamp_;
  // NOLINTEND(*-non-private-member-variables-in-classes)
};

//! The ship is drawn on its way, and the lamp on it goes along. For the game,
//! both are where the tick has put them.
NOLINT_TEST_F(DrawnPlacesTest, IsDrawnBetweenTheLastTwoTicks)
{
  Tick([&] -> void { Move(ship_, { 8.0F, 0.0F, 0.0F }); });

  Draw(0.25F);
  EXPECT_EQ(DrawnAt(ship_), (Vec3 { 2.0F, 0.0F, 0.0F }));
  EXPECT_EQ(DrawnAt(lamp_), (Vec3 { 2.0F, 0.0F, 1.0F }));
  Draw(0.75F);
  EXPECT_EQ(DrawnAt(ship_), (Vec3 { 6.0F, 0.0F, 0.0F }));

  EXPECT_EQ(Present(ship_.GetTransform().GetWorldPosition()),
    (Vec3 { 8.0F, 0.0F, 0.0F }));
  EXPECT_EQ(Present(lamp_.GetTransform().GetWorldPosition()),
    (Vec3 { 8.0F, 0.0F, 1.0F }));
}

//! With several moves in a tick, the way begins where the tick before has left
//! it, and with several ticks in a frame, only the last one counts.
NOLINT_TEST_F(DrawnPlacesTest, WayBeginsWhereTheTickBeforeHasLeftIt)
{
  Tick([&] -> void { Move(ship_, { 4.0F, 0.0F, 0.0F }); });
  Tick([&] -> void {
    Move(ship_, { 50.0F, 0.0F, 0.0F });
    Move(ship_, { 6.0F, 0.0F, 0.0F });
  });

  Draw(kHalf);

  EXPECT_EQ(DrawnAt(ship_), (Vec3 { 5.0F, 0.0F, 0.0F }));
}

//! It is drawn where it is, one tick after the last move.
NOLINT_TEST_F(DrawnPlacesTest, ComesToRest)
{
  Tick([&] -> void { Move(ship_, { 4.0F, 0.0F, 0.0F }); });
  Draw(kHalf);
  Tick([] -> void { });

  Draw(kHalf);

  EXPECT_EQ(DrawnAt(ship_), (Vec3 { 4.0F, 0.0F, 0.0F }));
  EXPECT_EQ(ship_.GetTransform().GetDrawnPlace(), std::nullopt);
  EXPECT_EQ(lamp_.GetTransform().GetDrawnPlace(), std::nullopt);
}

//! What is moved for the picture is seen at once. It counts also for what a
//! tick has moved before.
NOLINT_TEST_F(DrawnPlacesTest, IsDrawnWhereItIsWhenMovedOutsideATick)
{
  Tick([&] -> void { Move(ship_, { 8.0F, 0.0F, 0.0F }); });
  Move(ship_, { 3.0F, 0.0F, 0.0F });

  Draw(kHalf);

  EXPECT_EQ(DrawnAt(ship_), (Vec3 { 3.0F, 0.0F, 0.0F }));
}

//! A lamp that swings for the picture, on a ship that the tick moves: each does
//! its part.
NOLINT_TEST_F(DrawnPlacesTest, MovesForThePictureOnWhatATickMoves)
{
  Tick([&] -> void { Move(ship_, { 8.0F, 0.0F, 0.0F }); });
  Move(lamp_, { 0.0F, 1.0F, 1.0F });

  Draw(kHalf);

  EXPECT_EQ(DrawnAt(lamp_), (Vec3 { 4.0F, 1.0F, 1.0F }));
}

//! Both are moved by the tick, and the lamp is not taken along twice.
NOLINT_TEST_F(DrawnPlacesTest, ShipAndLampAreMovedByTheTick)
{
  Tick([&] -> void {
    Move(lamp_, { 0.0F, 2.0F, 1.0F });
    Move(ship_, { 8.0F, 0.0F, 0.0F });
  });

  Draw(kHalf);

  EXPECT_EQ(DrawnAt(lamp_), (Vec3 { 4.0F, 1.0F, 1.0F }));
}

//! A quarter of a turn is drawn as an eighth, half way.
NOLINT_TEST_F(DrawnPlacesTest, TurnsEvenly)
{
  constexpr auto kUp = Vec3 { 0.0F, 0.0F, 1.0F };
  constexpr auto kTolerance = 1.0e-5F;
  Tick([&] -> void {
    EXPECT_TRUE(ship_.GetTransform().SetLocalRotation(
      glm::angleAxis(glm::radians(90.0F), kUp)));
  });

  Draw(kHalf);

  const auto drawn = Present(ship_.GetTransform().GetDrawnPlace());
  EXPECT_NEAR(
    glm::degrees(glm::angle(drawn.rotation)), 45.0F, 45.0F * kTolerance);
}

//! Nothing glides in from somewhere: a new node, one that was teleported, and
//! one that has another parent are there at once.
NOLINT_TEST_F(DrawnPlacesTest, IsThereAtOnceWithoutAWay)
{
  auto bullet = SceneNode {};
  Tick([&] -> void {
    bullet = scene_->CreateNode("bullet");
    Move(bullet, { 5.0F, 0.0F, 0.0F });
    Move(ship_, { 8.0F, 0.0F, 0.0F });
    EXPECT_TRUE(ship_.GetTransform().Teleport({ 90.0F, 0.0F, 0.0F }, kNoTurn));
    Move(lamp_, { 0.0F, 0.0F, 3.0F });
    EXPECT_TRUE(scene_->MakeNodeRoot(lamp_));
  });

  Draw(kHalf);

  EXPECT_EQ(DrawnAt(bullet), (Vec3 { 5.0F, 0.0F, 0.0F }));
  EXPECT_EQ(DrawnAt(ship_), (Vec3 { 90.0F, 0.0F, 0.0F }));
  EXPECT_EQ(lamp_.GetTransform().GetDrawnPlace(), std::nullopt);
}

//! A node can go while it is on its way.
NOLINT_TEST_F(DrawnPlacesTest, IsGoneOnItsWay)
{
  Tick([&] -> void { Move(ship_, { 8.0F, 0.0F, 0.0F }); });
  Draw(0.25F);
  EXPECT_TRUE(scene_->DestroyNodeHierarchy(ship_));

  Draw(kHalf);
  Tick([] -> void { });
  Draw(kHalf);

  EXPECT_FALSE(ship_.IsAlive());
}

//! The renderer keeps what it has made of a light until the light has another
//! revision. So a light on its way has another one in each picture, and one at
//! rest keeps its own.
NOLINT_TEST_F(DrawnPlacesTest, LightOnItsWayIsNewInEachPicture)
{
  EXPECT_TRUE(lamp_.GetLight<PointLight>().Attach());
  Tick([&] -> void { Move(ship_, { 8.0F, 0.0F, 0.0F }); });

  Draw(0.25F);
  const auto first = scene_->GetLightRevision<PointLight>();
  Draw(kHalf);
  const auto second = scene_->GetLightRevision<PointLight>();
  Tick([] -> void { });
  Draw(0.25F);
  const auto at_rest = scene_->GetLightRevision<PointLight>();
  Draw(kHalf);

  EXPECT_NE(first, second);
  EXPECT_NE(second, at_rest);
  EXPECT_EQ(scene_->GetLightRevision<PointLight>(), at_rest);
}

} // namespace
