//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/Internal/LightStages.h>
#include <Oxygen/Vortex/Lighting/Internal/PreparedLights.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/test/Fixtures/LitScene.h>

namespace oxygen::vortex::lighting::internal {
namespace {

  //! As the resolve stage puts it.
  auto MarkPrepared(const OutdatedLights& outdated, PreparedLights& prepared)
    -> void
  {
    for (const auto& light : outdated.different) {
      prepared.Put({
        .node = light.handle,
        .kind = light.kind,
        .revision = light.revision,
      });
    }
  }

  NOLINT_TEST(LightPreFilterTest, OnlyWhatIsNotAsItWasIsOutdated)
  {
    auto scene = vortex::testing::LitScene {};
    auto point = scene.AddPoint();
    const auto spot = scene.AddSpot();
    scene.Get().Update();
    auto prepared = PreparedLights {};

    const auto first = LightPreFilter(scene.Get(), prepared);
    EXPECT_EQ(first.different.size(), 2U);
    EXPECT_FALSE(first.some_wait);
    MarkPrepared(first, prepared);
    const auto same = LightPreFilter(scene.Get(), prepared);
    EXPECT_TRUE(same.different.empty());
    EXPECT_TRUE(same.gone.empty());

    ASSERT_TRUE(point.GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F }));
    scene.Get().Update();
    const auto moved = LightPreFilter(scene.Get(), prepared);
    ASSERT_EQ(moved.different.size(), 1U);
    EXPECT_EQ(moved.different.front().handle, point.GetHandle());
    EXPECT_NE(prepared.Find(spot.GetHandle()), nullptr);
  }

  NOLINT_TEST(LightPreFilterTest, LightWaitsForTheUpdateOfItsScene)
  {
    auto scene = vortex::testing::LitScene {};
    scene.AddPoint();
    const auto prepared = PreparedLights {};

    const auto before = LightPreFilter(scene.Get(), prepared);
    EXPECT_TRUE(before.different.empty());
    EXPECT_TRUE(before.some_wait);

    scene.Get().Update();
    const auto after = LightPreFilter(scene.Get(), prepared);
    EXPECT_EQ(after.different.size(), 1U);
    EXPECT_FALSE(after.some_wait);
  }

  NOLINT_TEST(LightPreFilterTest, LightThatWasTakenAwayIsGone)
  {
    auto scene = vortex::testing::LitScene {};
    auto light = scene.AddPoint();
    scene.Get().Update();
    auto prepared = PreparedLights {};
    MarkPrepared(LightPreFilter(scene.Get(), prepared), prepared);

    ASSERT_TRUE(light.DetachLight());
    scene.Get().Update();
    const auto outdated = LightPreFilter(scene.Get(), prepared);
    ASSERT_EQ(outdated.gone.size(), 1U);
    EXPECT_EQ(outdated.gone.front().node, light.GetHandle());
  }

  NOLINT_TEST(PreparedLightsTest, OnlyALightThatShinesIsUnusable)
  {
    auto lights = PreparedLights {};
    auto light = PreparedLight {
      .node = scene::NodeHandle { 3U, 1U },
      .error = LightingPreparationError::kInvalidInput,
    };
    lights.Put(light);
    EXPECT_EQ(lights.FindUnusable(), nullptr);

    light.is_active = true;
    lights.Put(light);
    ASSERT_NE(lights.FindUnusable(), nullptr);
    EXPECT_EQ(lights.FindUnusable()->node, light.node);

    lights.Remove(light.node);
    EXPECT_EQ(lights.FindUnusable(), nullptr);
  }

} // namespace
} // namespace oxygen::vortex::lighting::internal
