//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <limits>
#include <optional>

#include "./SceneNode_test.h"
#include "./SceneTest.h"

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::Vec3;
using oxygen::scene::EditError;
using oxygen::scene::SceneNode;
using oxygen::scene::environment::LocalFogVolume;
using oxygen::scene::environment::LocalFogVolumeSettings;
using oxygen::scene::testing::ExpectSets;
using oxygen::scene::testing::Present;
using oxygen::scene::testing::SceneNodeTestBase;

namespace {

class SceneNodeLocalFogTest : public SceneNodeTestBase {
protected:
  static auto HasFog(const SceneNode& node) -> bool
  {
    return Present(node.GetImpl()).get().HasComponent<LocalFogVolume>();
  }

  static auto SettingsOf(const SceneNode& node) -> LocalFogVolumeSettings
  {
    return Present(node.GetImpl())
      .get()
      .GetComponent<LocalFogVolume>()
      .GetSettings();
  }
};

//! A smoke grenade: its cloud comes, grows, and is gone.
NOLINT_TEST_F(SceneNodeLocalFogTest, FogComesIsExchangedAndGoes)
{
  auto grenade = scene_->CreateNode("Grenade");
  auto fog = grenade.GetLocalFog();
  EXPECT_FALSE(fog.SetEnabled(false)); // There is none yet.

  ASSERT_TRUE(fog.Attach({ .radial_fog_extinction = 0.2F }));
  EXPECT_FALSE(fog.Attach());
  EXPECT_EQ(SettingsOf(grenade).radial_fog_extinction, 0.2F);

  EXPECT_TRUE(fog.Replace({ .radial_fog_extinction = 0.8F }));
  EXPECT_EQ(SettingsOf(grenade).radial_fog_extinction, 0.8F);

  EXPECT_TRUE(fog.Detach());
  EXPECT_FALSE(HasFog(grenade));
  EXPECT_FALSE(fog.Detach());
  EXPECT_TRUE(fog.Replace({}));
  EXPECT_TRUE(HasFog(grenade));
}

NOLINT_TEST_F(SceneNodeLocalFogTest, EachValueIsSetAndChecked)
{
  constexpr auto kNoNumber = std::numeric_limits<float>::quiet_NaN();
  auto node = scene_->CreateNode("Swamp");
  auto fog = node.GetLocalFog();
  ASSERT_TRUE(fog.Attach());
  const auto settings = [&] { return SettingsOf(node); };

  ExpectSets(
    settings, [&](const bool on) -> bool { return fog.SetEnabled(on); }, false);
  ExpectSets(
    settings,
    [&](
      const float value) -> bool { return fog.SetRadialFogExtinction(value); },
    0.5F, std::optional { -1.0F });
  ExpectSets(
    settings,
    [&](
      const float value) -> bool { return fog.SetHeightFogExtinction(value); },
    0.5F, std::optional { -1.0F });
  ExpectSets(
    settings,
    [&](const float value) -> bool { return fog.SetHeightFogFalloff(value); },
    0.5F, std::optional { -1.0F });
  ExpectSets(
    settings,
    [&](const float value) -> bool { return fog.SetHeightFogOffset(value); },
    -0.5F, std::optional { kNoNumber });
  ExpectSets(
    settings,
    [&](const float value) -> bool { return fog.SetFogPhaseG(value); }, 0.5F,
    std::optional { 1.0F });
  ExpectSets(
    settings, [&](const Vec3& rgb) -> bool { return fog.SetFogAlbedo(rgb); },
    Vec3 { 0.5F }, std::optional { Vec3 { 2.0F } });
  ExpectSets(
    settings, [&](const Vec3& rgb) -> bool { return fog.SetFogEmissive(rgb); },
    Vec3 { 0.5F }, std::optional { Vec3 { -1.0F } });
  ExpectSets(
    settings,
    [&](const int value) -> bool { return fog.SetSortPriority(value); }, 5,
    std::optional { 128 });
}

NOLINT_TEST_F(SceneNodeLocalFogTest, RefusedValueSaysWhy)
{
  auto node = scene_->CreateNode("Swamp");
  EditError error;
  EXPECT_FALSE(node.GetLocalFog().Attach({ .fog_phase_g = 1.0F }, &error));
  EXPECT_EQ(error.field, "fog_phase_g");
  EXPECT_FALSE(HasFog(node));
}

} // namespace
