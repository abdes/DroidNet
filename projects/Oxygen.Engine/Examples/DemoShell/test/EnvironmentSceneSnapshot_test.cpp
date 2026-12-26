//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>

#include "DemoShell/Services/EnvironmentSceneSnapshot.h"
#include <glm/gtc/quaternion.hpp>

#include <Oxygen/Scene/Environment/Background.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Environment/SkySphere.h>
#include <Oxygen/Scene/Environment/VolumetricClouds.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::examples::testing {

namespace {

  namespace env = scene::environment;

  class EnvironmentSceneSnapshotTest : public ::testing::Test {
  protected:
    std::shared_ptr<scene::Scene> scene_
      = std::make_shared<scene::Scene>("Snapshot");
    EnvironmentSceneSnapshot snapshot_;
  };

} // namespace

NOLINT_TEST_F(EnvironmentSceneSnapshotTest,
  RestoresEditedSystemsAndExistenceWithoutReplacingUntouchedSystems)
{
  auto atmosphere = scene_->GetSkyAtmosphere();
  auto fog = scene_->GetFog();
  ASSERT_TRUE(atmosphere.Attach({
    .enabled = false,
    .planet_radius_m = 6200000.0F,
    .planet_anchor_position_ws = { 11.0F, 22.0F, 33.0F },
  }));
  ASSERT_TRUE(scene_->GetSkyLight().Attach({ .intensity_mul = 1.75F }));
  ASSERT_TRUE(fog.Attach({ .extinction_sigma_t_per_m = 0.037F }));
  ASSERT_TRUE(scene_->GetBackground().Attach());
  ASSERT_TRUE(scene_->GetPostProcessVolume().Attach());
  ASSERT_TRUE(scene_->GetVolumetricClouds().Attach());
  const auto original = scene_->GetEnvironment();
  const auto background = original->TryGetSystem<env::Background>();
  const auto post_process = original->TryGetSystem<env::PostProcessVolume>();
  const auto clouds = original->TryGetSystem<env::VolumetricClouds>();
  snapshot_.Capture(*scene_);

  ASSERT_TRUE(atmosphere.Set({ .planet_radius_m = 6300000.0F }));
  ASSERT_TRUE(fog.SetExtinctionSigmaTPerMeter(0.001F));
  ASSERT_TRUE(scene_->GetSkyLight().Detach());
  ASSERT_TRUE(scene_->GetSkySphere().Attach());
  ASSERT_TRUE(scene_->GetBackground().SetColorRgb({ 0.2F, 0.4F, 0.6F }));
  ASSERT_TRUE(
    scene_->GetPostProcessVolume().SetExposureSettings({ .manual_ev = 8.5F }));
  ASSERT_TRUE(scene_->GetVolumetricClouds().SetCoverage(0.73F));

  // Repeated restoration must preserve component existence and values.
  for (int i = 0; i < 2; ++i) {
    snapshot_.Restore(*scene_);
    const auto restored = scene_->GetEnvironment();
    ASSERT_NE(restored, nullptr);
    const auto restored_atmosphere
      = restored->TryGetSystem<env::SkyAtmosphere>();
    ASSERT_TRUE(restored_atmosphere);
    EXPECT_FALSE(restored_atmosphere->IsEnabled());
    EXPECT_FLOAT_EQ(restored_atmosphere->GetPlanetRadiusMeters(), 6200000.0F);
    EXPECT_EQ(restored_atmosphere->GetPlanetAnchorWorldPosition(),
      glm::vec3(11.0F, 22.0F, 33.0F));
    ASSERT_TRUE(restored->HasSystem<env::SkyLight>());
    EXPECT_FLOAT_EQ(
      restored->TryGetSystem<env::SkyLight>()->GetIntensityMul(), 1.75F);
    ASSERT_TRUE(restored->HasSystem<env::Fog>());
    EXPECT_FLOAT_EQ(
      restored->TryGetSystem<env::Fog>()->GetExtinctionSigmaTPerMeter(),
      0.037F);
    EXPECT_FALSE(restored->HasSystem<env::SkySphere>());
    EXPECT_EQ(restored->TryGetSystem<env::Background>(), background);
    EXPECT_EQ(background->GetColorRgb(), glm::vec3(0.2F, 0.4F, 0.6F));
    EXPECT_EQ(restored->TryGetSystem<env::PostProcessVolume>(), post_process);
    EXPECT_FLOAT_EQ(post_process->GetManualExposureEv(), 8.5F);
    EXPECT_EQ(restored->TryGetSystem<env::VolumetricClouds>(), clouds);
    EXPECT_FLOAT_EQ(clouds->GetCoverage(), 0.73F);
  }
}

NOLINT_TEST_F(EnvironmentSceneSnapshotTest,
  RestoresAbsentEnvironmentAndPreservesNewUntouchedSystems)
{
  snapshot_.Capture(*scene_);
  ASSERT_TRUE(scene_->GetSkyAtmosphere().Attach());
  ASSERT_TRUE(scene_->GetSkyLight().Attach());

  snapshot_.Restore(*scene_);
  EXPECT_FALSE(scene_->HasEnvironment());

  ASSERT_TRUE(scene_->GetSkyAtmosphere().Attach());
  ASSERT_TRUE(
    scene_->GetBackground().Attach({ .color_rgb = { 0.3F, 0.2F, 0.1F } }));

  snapshot_.Restore(*scene_);
  ASSERT_TRUE(scene_->HasEnvironment());
  EXPECT_FALSE(scene_->GetEnvironment()->HasSystem<env::SkyAtmosphere>());
  EXPECT_EQ(
    scene_->GetEnvironment()->TryGetSystem<env::Background>()->GetColorRgb(),
    glm::vec3(0.3F, 0.2F, 0.1F));
}

NOLINT_TEST_F(EnvironmentSceneSnapshotTest,
  RestoresDirectionalLightAndLocalRotationWithResolverNotification)
{
  auto parent = scene_->CreateNode("Parent");
  ASSERT_TRUE(parent.GetTransform().SetLocalRotation(
    glm::angleAxis(0.7F, glm::vec3(0.0F, 0.0F, 1.0F))));
  auto sun = scene_->CreateChildNode(parent, "Authored Sun");
  ASSERT_HAS_VALUE(sun);
  const auto original_rotation
    = glm::angleAxis(0.3F, glm::vec3(1.0F, 0.0F, 0.0F));
  ASSERT_TRUE(sun->GetTransform().SetLocalRotation(original_rotation));

  ASSERT_TRUE(sun->GetLight<scene::DirectionalLight>().Attach({
    .common = {
      .color_rgb = { 0.3F, 0.6F, 0.9F },
      .shadow = {
        .bias = 0.03F,
      },
    },
    .angular_size_radians = 0.013F,
    .intensity_lux = 4321.0F,
    .atmosphere_light_slot = scene::AtmosphereLightSlot::kPrimary,
  }));
  scene_->Update();
  scene_->SyncObservers();
  const auto before = scene_->GetDirectionalLightResolver().ResolvePrimarySun();
  ASSERT_HAS_VALUE(before);
  const auto original_direction = before->DirectionToLightWs();
  snapshot_.Capture(*scene_);

  ASSERT_TRUE(sun->GetLight<scene::DirectionalLight>().Replace({
    .common = {
      .affects_world = false,
    },
  }));
  ASSERT_TRUE(sun->GetTransform().SetLocalRotation(
    glm::angleAxis(1.2F, glm::vec3(0.0F, 1.0F, 0.0F))));
  ASSERT_TRUE(sun->GetTransform().SetLocalPosition({ 3.0F, 4.0F, 5.0F }));
  scene_->Update();
  scene_->SyncObservers();
  EXPECT_FALSE(scene_->GetDirectionalLightResolver().ResolvePrimarySun());

  snapshot_.Restore(*scene_);

  const auto restored = sun->GetLightAs<scene::DirectionalLight>();
  ASSERT_HAS_VALUE(restored);
  EXPECT_TRUE(restored->get().GetAtmosphereLightSlot()
    == scene::AtmosphereLightSlot::kPrimary);

  EXPECT_EQ(restored->get().GetAtmosphereLightSlot(),
    scene::AtmosphereLightSlot::kPrimary);
  EXPECT_FLOAT_EQ(restored->get().GetIntensityLux(), 4321.0F);
  EXPECT_FLOAT_EQ(restored->get().GetAngularSizeRadians(), 0.013F);
  EXPECT_FLOAT_EQ(restored->get().Common().shadow.bias, 0.03F);
  EXPECT_EQ(restored->get().Common().color_rgb, glm::vec3(0.3F, 0.6F, 0.9F));
  EXPECT_EQ(sun->GetTransform().GetLocalRotation(), original_rotation);
  EXPECT_EQ(
    sun->GetTransform().GetLocalPosition(), glm::vec3(3.0F, 4.0F, 5.0F));
  scene_->Update();
  const auto after = scene_->GetDirectionalLightResolver().ResolvePrimarySun();
  ASSERT_HAS_VALUE(after);
  EXPECT_LT(
    glm::length(after->DirectionToLightWs() - original_direction), 1e-5F);
}

NOLINT_TEST_F(EnvironmentSceneSnapshotTest,
  RestoresLocalFogComponentsWithoutRecreatingOrRemovingNodes)
{
  auto authored = scene_->CreateNode("Authored Fog");
  auto fog = authored.GetLocalFog();
  EXPECT_TRUE(fog.Attach({
    .radial_fog_extinction = 0.023F,
    .fog_albedo = { 0.2F, 0.4F, 0.6F },
    .sort_priority = 3,
  }));
  auto removed = scene_->CreateNode("Removed Fog");
  EXPECT_TRUE(
    removed.GetLocalFog().Attach({ .height_fog_extinction = 0.047F }));
  auto destroyed = scene_->CreateNode("Destroyed Fog");
  EXPECT_TRUE(destroyed.GetLocalFog().Attach());
  auto empty = scene_->CreateNode("Initially Empty");
  snapshot_.Capture(*scene_);

  fog.SetRadialFogExtinction(0.5F);
  fog.SetFogAlbedo({ 1.0F, 1.0F, 1.0F });
  fog.SetSortPriority(9);
  EXPECT_TRUE(removed.GetLocalFog().Detach());
  EXPECT_TRUE(empty.GetLocalFog().Attach());
  ASSERT_TRUE(scene_->DestroyNode(destroyed));
  auto added = scene_->CreateNode("Destroyed Fog");
  EXPECT_TRUE(added.GetLocalFog().Attach());
  const auto node_count = scene_->GetNodeCount();

  snapshot_.Restore(*scene_);

  const auto authored_impl2 = authored.GetImpl();
  ASSERT_HAS_VALUE(authored_impl2);
  const auto& restored
    = authored_impl2.value().get().GetComponent<env::LocalFogVolume>();
  EXPECT_FLOAT_EQ(restored.GetRadialFogExtinction(), 0.023F);
  EXPECT_EQ(restored.GetFogAlbedo(), glm::vec3(0.2F, 0.4F, 0.6F));
  EXPECT_EQ(restored.GetSortPriority(), 3);
  const auto removed_impl3 = removed.GetImpl();
  ASSERT_HAS_VALUE(removed_impl3);
  ASSERT_TRUE(removed_impl3.value().get().HasComponent<env::LocalFogVolume>());
  const auto removed_impl4 = removed.GetImpl();
  ASSERT_HAS_VALUE(removed_impl4);
  EXPECT_FLOAT_EQ(removed_impl4.value()
                    .get()
                    .GetComponent<env::LocalFogVolume>()
                    .GetHeightFogExtinction(),
    0.047F);
  const auto empty_impl2 = empty.GetImpl();
  ASSERT_HAS_VALUE(empty_impl2);
  EXPECT_FALSE(empty_impl2.value().get().HasComponent<env::LocalFogVolume>());
  const auto added_impl2 = added.GetImpl();
  ASSERT_HAS_VALUE(added_impl2);
  EXPECT_FALSE(added_impl2.value().get().HasComponent<env::LocalFogVolume>());
  EXPECT_EQ(scene_->GetNodeCount(), node_count);
  EXPECT_TRUE(added.IsAlive());
  EXPECT_FALSE(destroyed.IsAlive());
}

NOLINT_TEST_F(EnvironmentSceneSnapshotTest,
  DoesNotRestoreDestroyedDirectionalOntoReplacementNode)
{
  auto original = scene_->CreateNode("Sun");
  ASSERT_TRUE(original.GetLight<scene::DirectionalLight>().Attach());
  snapshot_.Capture(*scene_);
  ASSERT_TRUE(scene_->DestroyNode(original));
  auto replacement = scene_->CreateNode("Sun");

  snapshot_.Restore(*scene_);

  EXPECT_FALSE(replacement.GetLightAs<scene::DirectionalLight>());
  EXPECT_EQ(scene_->GetNodeCount(), 1U);
}

NOLINT_TEST_F(
  EnvironmentSceneSnapshotTest, SceneIdentityAndResetPreventStaleRestore)
{
  snapshot_.Capture(*scene_);
  auto other = std::make_shared<scene::Scene>("Other");
  ASSERT_TRUE(other->GetSkyAtmosphere().Attach());

  snapshot_.Restore(*other);
  EXPECT_TRUE(other->GetEnvironment()->HasSystem<env::SkyAtmosphere>());
  snapshot_.Capture(*other);
  ASSERT_TRUE(scene_->GetSkyLight().Attach());
  snapshot_.Restore(*scene_);
  EXPECT_TRUE(scene_->GetEnvironment()->HasSystem<env::SkyLight>());
  snapshot_.Reset();
  ASSERT_TRUE(other->GetSkyAtmosphere().Detach());
  snapshot_.Restore(*other);
  EXPECT_FALSE(other->HasEnvironment());
}

NOLINT_TEST_F(EnvironmentSceneSnapshotTest, SnapshotDoesNotKeepSourceSceneAlive)
{
  const std::weak_ptr<scene::Scene> lifetime = scene_;
  snapshot_.Capture(*scene_);
  scene_.reset();
  EXPECT_TRUE(lifetime.expired());
  auto other = std::make_shared<scene::Scene>("After Expiry");
  ASSERT_TRUE(other->GetFog().Attach());

  snapshot_.Restore(*other);

  EXPECT_TRUE(other->GetEnvironment()->HasSystem<env::Fog>());
}

} // namespace oxygen::examples::testing
