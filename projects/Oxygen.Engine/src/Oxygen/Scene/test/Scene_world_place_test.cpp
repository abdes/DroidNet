//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <limits>
#include <memory>
#include <optional>

#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/WorldPlace.h>
#include <Oxygen/Scene/test/SceneTest.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::Mat4;
using oxygen::Quat;
using oxygen::Vec3;
using oxygen::scene::DirectionalLight;
using oxygen::scene::LocalPlace;
using oxygen::scene::Scene;
using oxygen::scene::SceneNode;
using oxygen::scene::SceneNodeFlags;
using oxygen::scene::WorldPlace;
using oxygen::scene::testing::Present;

auto About(const Vec3& axis, const float degrees) -> Quat
{
  return glm::angleAxis(glm::radians(degrees), axis);
}

constexpr auto kX = Vec3 { 1.0F, 0.0F, 0.0F };
constexpr auto kZ = Vec3 { 0.0F, 0.0F, 1.0F };
constexpr auto kOnce = Vec3 { 1.0F, 1.0F, 1.0F };

//! A ship, a crate on it, and a lamp on the crate.
class WorldPlaceTest : public ::testing::Test {
protected:
  auto Add(const char* name, const LocalPlace& place) -> SceneNode
  {
    auto node = last_ ? Present(scene_->CreateChildNode(*last_, name))
                      : scene_->CreateNode(name);
    EXPECT_TRUE(node.GetTransform().SetLocalTransform(
      place.position, place.rotation, place.scale));
    last_ = node;
    return node;
  }

  //! What the update gives, and what somebody computes who cannot wait, is the
  //! same.
  auto PlaceOf(const SceneNode& node) -> WorldPlace
  {
    const auto now = node.GetTransform().ComputeWorldPlace();
    scene_->Update();
    const auto transform = node.GetTransform();
    const auto place = WorldPlace {
      .matrix = transform.GetWorldMatrix().value_or(Mat4 { 0.0F }),
      .rotation = transform.GetWorldRotation().value_or(Quat {}),
      .scale = transform.GetWorldScale().value_or(Vec3 { 0.0F }),
    };
    EXPECT_TRUE(now.has_value());
    if (now) {
      ExpectNear(now->matrix, place.matrix, 1.0e-6F);
      EXPECT_EQ(now->rotation, place.rotation);
      EXPECT_EQ(now->scale, place.scale);
    }
    return place;
  }

  //! Whether rotation and scale say the same as the matrix.
  static auto ExpectSaysTheSame(const WorldPlace& place, const float size)
    -> void
  {
    auto said
      = glm::mat4_cast(place.rotation) * glm::scale(Mat4 { 1.0F }, place.scale);
    said[3] = place.matrix[3];
    ExpectNear(said, place.matrix, size * 1.0e-5F);
  }

  static auto ExpectNear(
    const Mat4& actual, const Mat4& expected, const float error) -> void
  {
    for (int column = 0; column < 4; ++column) {
      for (int row = 0; row < 4; ++row) {
        EXPECT_NEAR(actual[column][row], expected[column][row], error)
          << "column " << column << ", row " << row;
      }
    }
  }

  std::shared_ptr<Scene> scene_ = std::make_shared<Scene>("harbour");

private:
  std::optional<SceneNode> last_;
};

//! A model in millimetres stands below a node with a scale of 0.001. What is on
//! it is turned like all else.
NOLINT_TEST_F(WorldPlaceTest, KeepsTheRotationOfSomethingVerySmall)
{
  Add("Ship", { .rotation = About(kZ, 30.0F), .scale = Vec3 { 0.001F } });
  const auto lamp = Add("Lamp", { .rotation = About(kX, 40.0F) });

  const auto place = PlaceOf(lamp);
  ExpectSaysTheSame(place, 0.001F);
  EXPECT_NEAR(place.scale.x, 0.001F, 1.0e-9F);
}

//! Whatever is mirrored turns the other way, and is still said exactly.
NOLINT_TEST_F(WorldPlaceTest, IsExactBehindAMirror)
{
  Add("Ship", { .rotation = About(kZ, 30.0F), .scale = { -1.0F, 1.0F, 1.0F } });
  const auto crate
    = Add("Crate", { .position = kOnce, .rotation = About(kZ, 25.0F) });
  Add("Hook", { .rotation = About(kX, 70.0F), .scale = { 1.0F, -1.0F, 1.0F } });
  const auto lamp = Add("Lamp", { .rotation = About(kZ, -110.0F) });

  ExpectSaysTheSame(PlaceOf(crate), 1.0F);
  ExpectSaysTheSame(PlaceOf(lamp), 1.0F);
  EXPECT_EQ(PlaceOf(crate).scale, (Vec3 { -1.0F, 1.0F, 1.0F }));
}

//! What is flat has a scale of zero, and is turned all the same.
NOLINT_TEST_F(WorldPlaceTest, KeepsTheRotationOfSomethingFlat)
{
  const auto decal = Add(
    "Decal", { .rotation = About(kZ, 30.0F), .scale = { 1.0F, 1.0F, 0.0F } });

  ExpectSaysTheSame(PlaceOf(decal), 1.0F);
}

//! No rotation and scale can say how an askew node is. The matrix does, and the
//! rotation is what the nodes were given.
NOLINT_TEST_F(WorldPlaceTest, GivesTheRotationsPutTogetherWhenAskew)
{
  Add("Ship", { .rotation = About(kZ, 10.0F), .scale = { 2.0F, 1.0F, 1.0F } });
  const auto crate = Add("Crate", { .rotation = About(kZ, 45.0F) });

  const auto place = PlaceOf(crate);
  const auto both = About(kZ, 55.0F);
  EXPECT_NEAR(glm::abs(glm::dot(place.rotation, both)), 1.0F, 1.0e-6F);
  EXPECT_EQ(place.scale, (Vec3 { 2.0F, 1.0F, 1.0F }));
  const auto exact = glm::mat4_cast(About(kZ, 10.0F))
    * glm::scale(Mat4 { 1.0F }, Vec3 { 2.0F, 1.0F, 1.0F })
    * glm::mat4_cast(About(kZ, 45.0F));
  ExpectNear(place.matrix, exact, 1.0e-6F);
}

//! The local place that is computed for a place in the world leads there.
NOLINT_TEST_F(WorldPlaceTest, LocalPlaceLeadsToThePlaceInTheWorld)
{
  Add("Ship",
    {
      .position = { 5.0F, -2.0F, 1.0F },
      .rotation = About(kZ, 30.0F),
      .scale = { -0.001F, 0.001F, 0.001F },
    });
  auto crate = Add("Crate", { .scale = Vec3 { 3.0F } });
  const auto position = Vec3 { 1.0F, 2.0F, 3.0F };
  const auto rotation = About(kX, 50.0F);

  const auto local
    = Present(crate.GetTransform().ComputeLocalPlace(position, rotation));
  EXPECT_EQ(local.scale, Vec3 { 3.0F });
  ASSERT_TRUE(crate.GetTransform().SetLocalTransform(
    local.position, local.rotation, local.scale));

  const auto place = PlaceOf(crate);
  EXPECT_NEAR(glm::distance(place.Position(), position), 0.0F, 1.0e-4F);
  EXPECT_NEAR(glm::abs(glm::dot(place.rotation, rotation)), 1.0F, 1.0e-5F);
}

//! A node that ignores its parent stands in the world as it is, from the moment
//! when somebody asks.
NOLINT_TEST_F(WorldPlaceTest, IgnoresTheParentAtOnce)
{
  Add("Ship", { .position = { 5.0F, 0.0F, 0.0F } });
  auto crate = Add("Crate", { .position = { 1.0F, 0.0F, 0.0F } });
  scene_->Update();
  ASSERT_TRUE(crate.GetFlags().SetLocalValue(
    SceneNodeFlags::kIgnoreParentTransform, true));

  EXPECT_EQ(PlaceOf(crate).Position(), (Vec3 { 1.0F, 0.0F, 0.0F }));
}

//! The sun shines where its node looks, also in a model in millimetres.
NOLINT_TEST_F(WorldPlaceTest, SunShinesWhereItsNodeLooks)
{
  Add("Ship", { .rotation = About(kZ, 30.0F), .scale = Vec3 { 0.001F } });
  auto sun = Add("Sun", { .rotation = About(kX, 40.0F) });
  ASSERT_TRUE(sun.GetLight<DirectionalLight>().Attach({
    .atmosphere_light_slot = oxygen::scene::AtmosphereLightSlot::kPrimary,
  }));
  EXPECT_FALSE(scene_->GetDirectionalLightResolver().ResolvePrimarySun())
    << "no update has seen it yet";

  const auto forward = PlaceOf(sun).rotation * oxygen::space::node::Forward;
  const auto resolved
    = Present(scene_->GetDirectionalLightResolver().ResolvePrimarySun());
  EXPECT_NEAR(
    glm::distance(resolved.EmittedRayDirectionWs(), forward), 0.0F, 1.0e-6F);
}

//! A crate on a ship that is turned and scaled stands where it was put, and is
//! as large as before.
NOLINT_TEST_F(WorldPlaceTest, NodeIsPutAtAPlaceInTheWorld)
{
  Add("ship",
    {
      .position = { 5.0F, 0.0F, 0.0F },
      .rotation = About(kZ, 90.0F),
      .scale = { 2.0F, 2.0F, 2.0F },
    });
  const auto crate = Add("crate",
    {
      .position = { 1.0F, 1.0F, 1.0F },
      .rotation = About(kX, 0.0F),
      .scale = { 3.0F, 3.0F, 3.0F },
    });
  constexpr auto kPosition = Vec3 { -4.0F, 7.0F, 2.0F };
  const auto rotation = About(kX, 30.0F);

  ASSERT_TRUE(
    scene_->PutInWorld(crate.GetHandle(), kPosition, rotation, nullptr));

  const auto place = PlaceOf(crate);
  EXPECT_LT(glm::distance(place.Position(), kPosition), 1.0e-5F);
  EXPECT_GT(glm::abs(glm::dot(place.rotation, rotation)), 0.99999F);
  EXPECT_EQ(crate.GetTransform().GetLocalScale(), (Vec3 { 3.0F, 3.0F, 3.0F }));
}

//! Whoever computes places may be wrong about a node, and nothing breaks.
NOLINT_TEST_F(WorldPlaceTest, NodeIsNotPutWhereItCannotBe)
{
  auto crate = Add(
    "crate", { .position = kX, .rotation = About(kX, 0.0F), .scale = kOnce });
  const auto handle = crate.GetHandle();
  constexpr auto kNowhere
    = Vec3 { std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F };

  EXPECT_FALSE(scene_->PutInWorld(handle, kNowhere, About(kX, 0.0F), nullptr));
  EXPECT_EQ(crate.GetTransform().GetLocalPosition(), kX);

  ASSERT_TRUE(scene_->DestroyNode(crate));
  EXPECT_FALSE(scene_->PutInWorld(handle, kX, About(kX, 0.0F), nullptr));
}

} // namespace
