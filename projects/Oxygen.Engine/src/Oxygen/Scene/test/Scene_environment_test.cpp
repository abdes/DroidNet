//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <limits>
#include <optional>
#include <type_traits>
#include <utility>

#include "./SceneTest.h"

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/Atmosphere.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/Background.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Environment/SkySphere.h>
#include <Oxygen/Scene/Environment/VolumetricClouds.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scene::testing {

namespace {

  using environment::Background;
  using environment::Fog;
  using environment::FogModel;
  using environment::PostProcessVolume;
  using environment::SkyAtmosphere;
  using environment::SkyAtmosphereTransformMode;
  using environment::SkyLight;
  using environment::SkyLightSource;
  using environment::SkySphere;
  using environment::SkySphereSource;
  using environment::VolumetricClouds;

  constexpr auto kNoNumber = std::numeric_limits<float>::quiet_NaN();

  // The environment that a scene gives out is only to read, and so are its
  // systems.
  template <typename T>
  concept CanBeAdded
    = requires(SceneEnvironment& to) { to.template AddComponent<T>(); };
  template <typename T>
  concept CanBeRemoved
    = requires(SceneEnvironment& from) { from.template RemoveComponent<T>(); };
  template <typename T>
  concept CanBeReplaced
    = requires(SceneEnvironment& in) { in.template ReplaceComponent<T, T>(); };
  template <typename T>
  concept CanBeSet
    = requires(T& system) { system.Set(typename T::Settings {}); };
  template <typename T>
  concept OnlyChangedByTheScene = EnvironmentSystemType<T> && !CanBeAdded<T>
    && !CanBeRemoved<T> && !CanBeReplaced<T> && !CanBeSet<T>
    && !std::is_copy_assignable_v<T> && !std::is_move_assignable_v<T>;
  static_assert(OnlyChangedByTheScene<Background>);
  static_assert(OnlyChangedByTheScene<Fog>);
  static_assert(OnlyChangedByTheScene<PostProcessVolume>);
  static_assert(OnlyChangedByTheScene<SkyAtmosphere>);
  static_assert(OnlyChangedByTheScene<SkyLight>);
  static_assert(OnlyChangedByTheScene<SkySphere>);
  static_assert(OnlyChangedByTheScene<VolumetricClouds>);
  static_assert(!std::is_move_assignable_v<SceneEnvironment>);
  static_assert(std::is_const_v<
    decltype(std::declval<Scene&>().GetEnvironment())::element_type>);

  class SceneEnvironmentTest : public SceneTest {
  protected:
    //! The revision that a system has after the next update.
    template <EnvironmentSystemType T> auto Updated() -> EnvironmentRevision
    {
      scene_->Update();
      return scene_->GetEnvironmentRevision<T>();
    }

    //! Sets a value, sets it again, and then one that is not valid. Only the
    //! first is a change, and it stays.
    template <typename Interface, typename Set, typename V>
    auto ExpectNotes(Interface& system, const Set set, const V& value,
      const std::type_identity_t<std::optional<V>>& invalid = std::nullopt)
      -> void
    {
      using System = Interface::Target;
      const auto before = Updated<System>();
      EXPECT_TRUE((system.*set)(value, nullptr));
      const auto after = Updated<System>();
      EXPECT_NE(after, before);

      const auto settings = system.GetSettings();
      EXPECT_TRUE((system.*set)(value, nullptr));
      if (invalid) {
        EXPECT_FALSE((system.*set)(*invalid, nullptr));
      }
      EXPECT_EQ(system.GetSettings(), settings);
      EXPECT_EQ(Updated<System>(), after);
    }
  };

} // namespace

NOLINT_TEST_F(SceneEnvironmentTest, SceneBeginsWithoutEnvironment)
{
  EXPECT_FALSE(scene_->HasEnvironment());
  EXPECT_EQ(scene_->GetEnvironment(), nullptr);
  EXPECT_EQ(Updated<Fog>(), EnvironmentRevision {});
}

//! A storm comes up, gets thicker, and is gone.
NOLINT_TEST_F(SceneEnvironmentTest, SystemComesIsExchangedAndGoes)
{
  auto fog = scene_->GetFog();
  EXPECT_FALSE(fog.SetMaxOpacity(0.5F)); // There is none yet.
  EXPECT_FALSE(fog.GetSettings().has_value());

  ASSERT_TRUE(fog.Attach({ .extinction_sigma_t_per_m = 0.01F }));
  const auto environment = scene_->GetEnvironment();
  ASSERT_NE(environment, nullptr);
  const auto system = environment->TryGetSystem<Fog>();
  ASSERT_NE(system, nullptr);
  EXPECT_EQ(system->GetExtinctionSigmaTPerMeter(), 0.01F);
  EXPECT_FALSE(environment->HasSystem<SkyLight>());
  const auto came = Updated<Fog>();
  EXPECT_NE(came, EnvironmentRevision {});

  auto error = EditError {};
  EXPECT_FALSE(fog.Attach({}, &error));
  EXPECT_EQ(error.field, "type");
  EXPECT_TRUE(fog.Ensure());
  EXPECT_EQ(Updated<Fog>(), came);

  EXPECT_TRUE(fog.Replace({ .extinction_sigma_t_per_m = 0.2F }));
  EXPECT_EQ(system->GetExtinctionSigmaTPerMeter(), 0.2F);
  const auto thicker = Updated<Fog>();
  EXPECT_NE(thicker, came);

  EXPECT_TRUE(fog.Detach());
  EXPECT_FALSE(fog.Detach());
  EXPECT_FALSE(scene_->HasEnvironment());
  EXPECT_EQ(scene_->GetEnvironment(), nullptr);
  // Whoever made something of the fog has to learn that it is gone.
  const auto gone = Updated<Fog>();
  EXPECT_NE(gone, thicker);

  EXPECT_TRUE(fog.Ensure());
  EXPECT_NE(Updated<Fog>(), gone);
}

//! Another exposure does not make the light of the sky anew.
NOLINT_TEST_F(SceneEnvironmentTest, EachSystemHasItsOwnRevision)
{
  ASSERT_TRUE(scene_->GetSkyAtmosphere().Attach());
  ASSERT_TRUE(scene_->GetPostProcessVolume().Attach());
  const auto sky = Updated<SkyAtmosphere>();
  const auto post = scene_->GetEnvironmentRevision<PostProcessVolume>();
  EXPECT_NE(sky, post);

  ASSERT_TRUE(scene_->GetPostProcessVolume().SetSaturation(0.5F));
  // It is counted by the update, and not before.
  EXPECT_EQ(scene_->GetEnvironmentRevision<PostProcessVolume>(), post);
  EXPECT_NE(Updated<PostProcessVolume>(), post);
  EXPECT_EQ(scene_->GetEnvironmentRevision<SkyAtmosphere>(), sky);
}

NOLINT_TEST_F(SceneEnvironmentTest, RefusedValueSaysWhy)
{
  auto error = EditError {};
  auto post = scene_->GetPostProcessVolume();
  EXPECT_FALSE(
    post.Attach({ .exposure = { .min_ev = 5.0F, .max_ev = 4.0F } }, &error));
  EXPECT_EQ(error.field, "exposure");
  EXPECT_FALSE(scene_->HasEnvironment());

  EXPECT_FALSE(scene_->GetFog().Attach({ .max_opacity = -1.0F }, &error));
  EXPECT_EQ(error.field, "max_opacity");

  // The scene cannot know the camera of a view, so this is valid here.
  EXPECT_TRUE(post.Attach(
    { .exposure = { .mode = engine::ExposureMode::kManualCamera } }));
}

NOLINT_TEST_F(SceneEnvironmentTest, AuthoringIntentIsExplicitAndTransient)
{
  EXPECT_EQ(scene_->GetEnvironmentAuthoringRevision(), 0U);
  ASSERT_TRUE(scene_->GetFog().Attach());
  scene_->Update();
  EXPECT_EQ(scene_->GetEnvironmentAuthoringRevision(), 0U);
  scene_->NotifyEnvironmentAuthoringChange();
  scene_->NotifyEnvironmentAuthoringChange();
  EXPECT_EQ(scene_->GetEnvironmentAuthoringRevision(), 2U);
}

NOLINT_TEST_F(SceneEnvironmentTest, FogModelFollowsFromItsSwitches)
{
  auto fog = scene_->GetFog();
  ASSERT_TRUE(fog.Attach({ .enable_height_fog = false }));
  const auto system = scene_->GetEnvironment()->TryGetSystem<Fog>();
  ASSERT_NE(system, nullptr);
  EXPECT_EQ(system->GetModel(), FogModel::kExponentialHeight);

  ASSERT_TRUE(fog.SetModel(FogModel::kVolumetric));
  EXPECT_EQ(system->GetModel(), FogModel::kVolumetric);
  EXPECT_TRUE(system->GetEnableHeightFog());
  EXPECT_TRUE(system->GetEnableVolumetricFog());

  ASSERT_TRUE(fog.SetEnableVolumetricFog(false));
  EXPECT_EQ(system->GetModel(), FogModel::kExponentialHeight);
}

NOLINT_TEST_F(SceneEnvironmentTest, EachValueOfTheBackgroundIsSetAndChecked)
{
  auto background = scene_->GetBackground();
  ASSERT_TRUE(background.Attach());
  ExpectNotes(background, &BackgroundInterface::SetEnabled, false);
  ExpectNotes(background, &BackgroundInterface::SetColorRgb, Vec3 { 0.25F },
    Vec3 { 2.0F });
}

NOLINT_TEST_F(SceneEnvironmentTest, EachValueOfTheFogIsSetAndChecked)
{
  auto fog = scene_->GetFog();
  ASSERT_TRUE(fog.Attach());
  ExpectNotes(fog, &FogInterface::SetEnabled, false);
  ExpectNotes(fog, &FogInterface::SetEnableHeightFog, false);
  ExpectNotes(fog, &FogInterface::SetEnableVolumetricFog, true);
  ExpectNotes(fog, &FogInterface::SetExtinctionSigmaTPerMeter, 0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetHeightFalloffPerMeter, 0.25F, kNoNumber);
  ExpectNotes(fog, &FogInterface::SetHeightOffsetMeters, 0.25F, kNoNumber);
  ExpectNotes(fog, &FogInterface::SetStartDistanceMeters, 0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetSecondFogDensity, 0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetSecondFogHeightFalloff, 0.25F, kNoNumber);
  ExpectNotes(fog, &FogInterface::SetSecondFogHeightOffset, 0.25F, kNoNumber);
  ExpectNotes(fog, &FogInterface::SetMaxOpacity, 0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetSingleScatteringAlbedoRgb, Vec3 { 0.25F },
    Vec3 { kNoNumber });
  ExpectNotes(fog, &FogInterface::SetFogInscatteringLuminance, Vec3 { 0.25F },
    Vec3 { kNoNumber });
  ExpectNotes(fog, &FogInterface::SetSkyAtmosphereAmbientContributionColorScale,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(fog, &FogInterface::SetInscatteringColorCubemapResource,
    content::ResourceKey { 7U });
  ExpectNotes(
    fog, &FogInterface::SetInscatteringColorCubemapAngle, 0.25F, kNoNumber);
  ExpectNotes(fog, &FogInterface::SetInscatteringTextureTint, Vec3 { 0.25F },
    Vec3 { kNoNumber });
  ExpectNotes(fog, &FogInterface::SetFullyDirectionalInscatteringColorDistance,
    0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetNonDirectionalInscatteringColorDistance,
    0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetDirectionalInscatteringLuminance,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(
    fog, &FogInterface::SetDirectionalInscatteringExponent, 0.25F, kNoNumber);
  ExpectNotes(
    fog, &FogInterface::SetDirectionalInscatteringStartDistance, 0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetEndDistanceMeters, 0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetFogCutoffDistanceMeters, 0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetAnisotropy, 0.25F, kNoNumber);
  ExpectNotes(fog, &FogInterface::SetVolumetricFogScatteringDistribution, 0.25F,
    kNoNumber);
  ExpectNotes(fog, &FogInterface::SetVolumetricFogAlbedo, Vec3 { 0.25F },
    Vec3 { kNoNumber });
  ExpectNotes(fog, &FogInterface::SetVolumetricFogEmissive, Vec3 { 0.25F },
    Vec3 { kNoNumber });
  ExpectNotes(
    fog, &FogInterface::SetVolumetricFogExtinctionScale, 0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetVolumetricFogDistance, 0.25F, -1.0F);
  ExpectNotes(fog, &FogInterface::SetVolumetricFogStartDistance, 0.25F, -1.0F);
  ExpectNotes(
    fog, &FogInterface::SetVolumetricFogNearFadeInDistance, 0.25F, -1.0F);
  ExpectNotes(fog,
    &FogInterface::SetVolumetricFogStaticLightingScatteringIntensity, 0.25F,
    -1.0F);
  ExpectNotes(
    fog, &FogInterface::SetOverrideLightColorsWithFogInscatteringColors, true);
  ExpectNotes(fog, &FogInterface::SetHoldout, true);
  ExpectNotes(fog, &FogInterface::SetRenderInMainPass, false);
  ExpectNotes(fog, &FogInterface::SetVisibleInReflectionCaptures, false);
  ExpectNotes(fog, &FogInterface::SetVisibleInRealTimeSkyCaptures, false);
  ExpectNotes(fog, &FogInterface::SetModel, FogModel::kExponentialHeight);
}

NOLINT_TEST_F(SceneEnvironmentTest, EachValueOfThePostProcessIsSetAndChecked)
{
  auto post = scene_->GetPostProcessVolume();
  ASSERT_TRUE(post.Attach());
  ExpectNotes(post, &PostProcessVolumeInterface::SetEnabled, false);
  ExpectNotes(post, &PostProcessVolumeInterface::SetToneMapper,
    engine::ToneMapper::kFilmic);
  ExpectNotes(post, &PostProcessVolumeInterface::SetExposureSettings,
    ExposureSettings { .min_ev = -4.0F },
    ExposureSettings { .min_ev = 5.0F, .max_ev = 4.0F });
  ExpectNotes(
    post, &PostProcessVolumeInterface::SetBloomIntensity, 0.25F, -1.0F);
  ExpectNotes(
    post, &PostProcessVolumeInterface::SetBloomThreshold, 0.25F, -1.0F);
  ExpectNotes(post, &PostProcessVolumeInterface::SetSaturation, 0.25F, -1.0F);
  ExpectNotes(post, &PostProcessVolumeInterface::SetContrast, 0.25F, -1.0F);
  ExpectNotes(
    post, &PostProcessVolumeInterface::SetVignetteIntensity, 0.25F, 2.0F);
  ExpectNotes(post, &PostProcessVolumeInterface::SetDisplayGamma, 0.25F, 0.0F);
}

NOLINT_TEST_F(SceneEnvironmentTest, EachValueOfTheSkyAtmosphereIsSetAndChecked)
{
  auto atmosphere = scene_->GetSkyAtmosphere();
  ASSERT_TRUE(atmosphere.Attach());
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetEnabled, false);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetTransformMode,
    SkyAtmosphereTransformMode::kPlanetTopAtComponentTransform);
  ExpectNotes(
    atmosphere, &SkyAtmosphereInterface::SetPlanetRadiusMeters, 0.25F, 0.0F);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetAtmosphereHeightMeters,
    0.25F, 0.0F);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetPlanetAnchorWorldPosition,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetGroundAlbedoRgb,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetRayleighScatteringRgb,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetRayleighScaleHeightMeters,
    0.25F, 0.0F);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetMieScatteringRgb,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetMieAbsorptionRgb,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(
    atmosphere, &SkyAtmosphereInterface::SetMieScaleHeightMeters, 0.25F, 0.0F);
  ExpectNotes(
    atmosphere, &SkyAtmosphereInterface::SetMieAnisotropy, 0.25F, kNoNumber);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetOzoneAbsorptionRgb,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetOzoneDensityProfile,
    engine::atmos::DensityProfile {},
    engine::atmos::DensityProfile {
      .layers = { engine::atmos::DensityLayer { .width_m = kNoNumber } },
    });
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetMultiScatteringFactor,
    0.25F, kNoNumber);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetSkyLuminanceFactorRgb,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(atmosphere,
    &SkyAtmosphereInterface::SetSkyAndAerialPerspectiveLuminanceFactorRgb,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetSunDiskEnabled, false);
  ExpectNotes(atmosphere,
    &SkyAtmosphereInterface::SetAerialPerspectiveDistanceScale, 0.25F,
    kNoNumber);
  ExpectNotes(atmosphere,
    &SkyAtmosphereInterface::SetAerialPerspectiveStartDepthMeters, 0.25F,
    -1.0F);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetAerialScatteringStrength,
    0.25F, kNoNumber);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetHeightFogContribution,
    0.25F, kNoNumber);
  ExpectNotes(
    atmosphere, &SkyAtmosphereInterface::SetTraceSampleCountScale, 0.25F, 0.0F);
  ExpectNotes(atmosphere,
    &SkyAtmosphereInterface::SetTransmittanceMinLightElevationDeg, 0.25F,
    kNoNumber);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetHoldout, true);
  ExpectNotes(atmosphere, &SkyAtmosphereInterface::SetRenderInMainPass, false);
}

NOLINT_TEST_F(SceneEnvironmentTest, EachValueOfTheSkyLightIsSetAndChecked)
{
  auto sky_light = scene_->GetSkyLight();
  ASSERT_TRUE(sky_light.Attach());
  ExpectNotes(sky_light, &SkyLightInterface::SetEnabled, false);
  ExpectNotes(sky_light, &SkyLightInterface::SetSource,
    SkyLightSource::kSpecifiedCubemap);
  ExpectNotes(sky_light, &SkyLightInterface::SetCubemapResource,
    content::ResourceKey { 7U });
  ExpectNotes(sky_light, &SkyLightInterface::SetIlluminanceLux, 0.25F, -1.0F);
  ExpectNotes(sky_light, &SkyLightInterface::SetIntensityMul, 0.25F, -1.0F);
  ExpectNotes(sky_light, &SkyLightInterface::SetTintRgb, Vec3 { 0.25F },
    Vec3 { kNoNumber });
  ExpectNotes(sky_light, &SkyLightInterface::SetDiffuseIntensity, 0.25F, -1.0F);
  ExpectNotes(
    sky_light, &SkyLightInterface::SetSpecularIntensity, 0.25F, -1.0F);
  ExpectNotes(sky_light, &SkyLightInterface::SetSourceCubemapAngleRadians,
    0.25F, kNoNumber);
  ExpectNotes(sky_light, &SkyLightInterface::SetLowerHemisphereColor,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(
    sky_light, &SkyLightInterface::SetLowerHemisphereIsSolidColor, false);
  ExpectNotes(
    sky_light, &SkyLightInterface::SetLowerHemisphereBlendAlpha, 0.25F, 2.0F);
  ExpectNotes(sky_light, &SkyLightInterface::SetVolumetricScatteringIntensity,
    0.25F, -1.0F);
  ExpectNotes(sky_light, &SkyLightInterface::SetAffectReflections, false);
}

NOLINT_TEST_F(SceneEnvironmentTest, EachValueOfTheSkySphereIsSetAndChecked)
{
  auto sky_sphere = scene_->GetSkySphere();
  ASSERT_TRUE(sky_sphere.Attach());
  ExpectNotes(sky_sphere, &SkySphereInterface::SetEnabled, false);
  ExpectNotes(
    sky_sphere, &SkySphereInterface::SetSource, SkySphereSource::kSolidColor);
  ExpectNotes(sky_sphere, &SkySphereInterface::SetCubemapResource,
    content::ResourceKey { 7U });
  ExpectNotes(sky_sphere, &SkySphereInterface::SetIlluminanceLux, 0.25F, -1.0F);
  ExpectNotes(sky_sphere, &SkySphereInterface::SetSolidColorRgb, Vec3 { 0.25F },
    Vec3 { kNoNumber });
  ExpectNotes(sky_sphere, &SkySphereInterface::SetIntensity, 0.25F, -1.0F);
  ExpectNotes(
    sky_sphere, &SkySphereInterface::SetRotationRadians, 0.25F, kNoNumber);
  ExpectNotes(sky_sphere, &SkySphereInterface::SetTintRgb, Vec3 { 0.25F },
    Vec3 { kNoNumber });
}

NOLINT_TEST_F(
  SceneEnvironmentTest, EachValueOfTheVolumetricCloudsIsSetAndChecked)
{
  auto clouds = scene_->GetVolumetricClouds();
  ASSERT_TRUE(clouds.Attach());
  ExpectNotes(clouds, &VolumetricCloudsInterface::SetEnabled, false);
  ExpectNotes(clouds, &VolumetricCloudsInterface::SetBaseAltitudeMeters, 0.25F,
    kNoNumber);
  ExpectNotes(
    clouds, &VolumetricCloudsInterface::SetLayerThicknessMeters, 0.25F, -1.0F);
  ExpectNotes(clouds, &VolumetricCloudsInterface::SetCoverage, 0.25F, 2.0F);
  ExpectNotes(clouds, &VolumetricCloudsInterface::SetExtinctionSigmaTPerMeter,
    0.25F, -1.0F);
  ExpectNotes(clouds, &VolumetricCloudsInterface::SetSingleScatteringAlbedoRgb,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(
    clouds, &VolumetricCloudsInterface::SetPhaseAnisotropy, 0.25F, kNoNumber);
  ExpectNotes(clouds, &VolumetricCloudsInterface::SetWindDirectionWs,
    Vec3 { 0.25F }, Vec3 { kNoNumber });
  ExpectNotes(
    clouds, &VolumetricCloudsInterface::SetWindSpeedMps, 0.25F, kNoNumber);
  ExpectNotes(
    clouds, &VolumetricCloudsInterface::SetShadowStrength, 0.25F, 2.0F);
}

} // namespace oxygen::scene::testing
