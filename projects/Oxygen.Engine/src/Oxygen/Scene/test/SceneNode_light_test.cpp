//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <limits>

#include "./SceneNode_test.h"
#include "./SceneTest.h"

#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::scene::DirectionalLight;
using oxygen::scene::DirectionalLightSettings;
using oxygen::scene::PointLight;
using oxygen::scene::PointLightSettings;
using oxygen::scene::SpotLight;
using oxygen::scene::SpotLightSettings;

using oxygen::scene::testing::Present;
using oxygen::scene::testing::SceneNodeTestBase;

namespace {

//------------------------------------------------------------------------------
// Light Component Tests
//------------------------------------------------------------------------------

class SceneNodeLightTest : public SceneNodeTestBase { };

//! Test that attaching a DirectionalLight works as expected.
NOLINT_TEST_F(SceneNodeLightTest, AttachLight_AttachesDirectionalLight)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  auto light = DirectionalLightSettings {};
  EXPECT_FALSE(node.HasLight());

  // Act
  const bool attached = node.GetLight<DirectionalLight>().Attach(light);

  // Assert
  EXPECT_TRUE(attached);
  EXPECT_TRUE(node.HasLight());
  const auto light_ref = node.GetLightAs<DirectionalLight>();
  ASSERT_HAS_VALUE(light_ref);
  EXPECT_TRUE(oxygen::Is<DirectionalLight>(light_ref->get()));
}

//! Test that attaching a PointLight works as expected.
NOLINT_TEST_F(SceneNodeLightTest, AttachLight_AttachesPointLight)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  auto light = PointLightSettings {};
  EXPECT_FALSE(node.HasLight());

  // Act
  const bool attached = node.GetLight<PointLight>().Attach(light);

  // Assert
  EXPECT_TRUE(attached);
  EXPECT_TRUE(node.HasLight());
  const auto light_ref = node.GetLightAs<PointLight>();
  ASSERT_HAS_VALUE(light_ref);
  EXPECT_TRUE(oxygen::Is<PointLight>(light_ref->get()));
}

//! Test that attaching a SpotLight works as expected.
NOLINT_TEST_F(SceneNodeLightTest, AttachLight_AttachesSpotLight)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  auto light = SpotLightSettings {};
  EXPECT_FALSE(node.HasLight());

  // Act
  const bool attached = node.GetLight<SpotLight>().Attach(light);

  // Assert
  EXPECT_TRUE(attached);
  EXPECT_TRUE(node.HasLight());
  const auto light_ref = node.GetLightAs<SpotLight>();
  ASSERT_HAS_VALUE(light_ref);
  EXPECT_TRUE(oxygen::Is<SpotLight>(light_ref->get()));
}

/*! Test that attaching a light fails if one already exists.
    Scenario: Attach a second light (even a different type). */
NOLINT_TEST_F(SceneNodeLightTest, AttachLight_FailsIfLightAlreadyExists)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  auto light1 = PointLightSettings {};
  auto light2 = DirectionalLightSettings {};

  EXPECT_TRUE(node.GetLight<PointLight>().Attach(light1));
  EXPECT_TRUE(node.HasLight());

  // Act
  const bool attached = node.GetLight<DirectionalLight>().Attach(light2);

  // Assert
  EXPECT_FALSE(attached);
}

//! Test that DetachLight removes the light component from the node.
NOLINT_TEST_F(SceneNodeLightTest, DetachLight_RemovesLightComponent)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  auto light = PointLightSettings {};
  EXPECT_TRUE(node.GetLight<PointLight>().Attach(light));
  EXPECT_TRUE(node.HasLight());

  // Act
  const bool detached = node.DetachLight();

  // Assert
  EXPECT_TRUE(detached);
  EXPECT_FALSE(node.HasLight());
  EXPECT_FALSE(node.GetLightAs<PointLight>().has_value());
}

//! Test that DetachLight returns false if no light is attached.
NOLINT_TEST_F(SceneNodeLightTest, DetachLight_NoLight_ReturnsFalse)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  EXPECT_FALSE(node.HasLight());

  // Act
  const bool detached = node.DetachLight();

  // Assert
  EXPECT_FALSE(detached);
}

/*! Test that ReplaceLight replaces an existing light.
    Scenario: Replace a light with another light type and verify new one. */
NOLINT_TEST_F(SceneNodeLightTest, ReplaceLight_ReplacesExistingLight)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  auto light1 = PointLightSettings {};
  auto light2 = DirectionalLightSettings {};

  EXPECT_TRUE(node.GetLight<PointLight>().Attach(light1));
  EXPECT_TRUE(node.HasLight());

  // Act
  const bool replaced = node.GetLight<DirectionalLight>().Replace(light2);

  // Assert
  EXPECT_TRUE(replaced);
  EXPECT_TRUE(node.HasLight());
  EXPECT_TRUE(node.GetLightAs<DirectionalLight>().has_value());
  EXPECT_FALSE(node.GetLightAs<PointLight>().has_value());
}

//! Test that ReplaceLight acts like Attach if no light is present.
NOLINT_TEST_F(SceneNodeLightTest, ReplaceLight_NoLight_ActsLikeAttach)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  auto light = SpotLightSettings {};
  EXPECT_FALSE(node.HasLight());

  // Act
  const bool replaced = node.GetLight<SpotLight>().Replace(light);

  // Assert
  EXPECT_TRUE(replaced);
  EXPECT_TRUE(node.HasLight());
  EXPECT_TRUE(node.GetLightAs<SpotLight>().has_value());
}

//! Test that GetLightAs returns nullopt if no light is attached.
NOLINT_TEST_F(SceneNodeLightTest, GetLightAs_ReturnsNulloptIfNoLight)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  EXPECT_FALSE(node.HasLight());

  // Act
  const auto light_ref = node.GetLightAs<PointLight>();

  // Assert
  EXPECT_FALSE(light_ref.has_value());
}

//! Test that GetLightAs returns nullopt on type mismatch.
NOLINT_TEST_F(SceneNodeLightTest, GetLightAs_ReturnsNullOptOnTypeMismatch)
{
  // Arrange
  auto node = scene_->CreateNode("LightNode");
  auto light = PointLightSettings {};
  ASSERT_TRUE(node.GetLight<PointLight>().Attach(light));

  // Act
  const auto light_ref = node.GetLightAs<DirectionalLight>();

  // Assert
  EXPECT_FALSE(light_ref.has_value());
}

NOLINT_TEST_F(
  SceneNodeLightTest, InvalidWholeCandidatePreservesLightAndMutationSequence)
{
  auto node = scene_->CreateNode("Atomic spot");
  ASSERT_TRUE(node.GetLight<SpotLight>().Attach());
  scene_->SyncObservers();
  const auto sequence = scene_->GetMutationDispatchCounters().drained_records;
  oxygen::scene::EditError error;
  auto light = Present(node.GetLightAs<SpotLight>()).get().GetSettings();
  light.range = 27.0F;
  light.inner_cone_angle_radians = 0.8F;
  light.outer_cone_angle_radians = 0.4F;
  light.common.color_rgb = { 0.2F, 0.3F, 0.4F };
  EXPECT_FALSE(node.GetLight<SpotLight>().Set(light, &error));
  EXPECT_EQ(error.field, "cone_angles");
  scene_->SyncObservers();
  EXPECT_EQ(scene_->GetMutationDispatchCounters().drained_records, sequence);
  const auto& accepted = Present(node.GetLightAs<SpotLight>()).get();
  EXPECT_EQ(accepted.GetRange(), 10.0F);
  EXPECT_EQ(accepted.Common().color_rgb, oxygen::Vec3(1.0F));
  light = Present(node.GetLightAs<SpotLight>()).get().GetSettings();
  light.range = 0.0F;
  light.inner_cone_angle_radians = 0.7F;
  light.outer_cone_angle_radians = 0.9F;
  ASSERT_TRUE(node.GetLight<SpotLight>().Set(light));
  EXPECT_EQ(Present(node.GetLightAs<SpotLight>()).get().GetRange(), 0.0F);
  EXPECT_EQ(
    Present(node.GetLightAs<SpotLight>()).get().GetInnerConeAngleRadians(),
    0.7F);
}

NOLINT_TEST_F(
  SceneNodeLightTest, InvalidReplacementDoesNotDetachAcceptedComponent)
{
  auto node = scene_->CreateNode("Accepted point");
  ASSERT_TRUE(node.GetLight<PointLight>().Attach());
  auto invalid = DirectionalLightSettings {};
  invalid.intensity_lux = std::numeric_limits<float>::infinity();
  EXPECT_FALSE(node.GetLight<DirectionalLight>().Replace(invalid));
  EXPECT_TRUE(node.GetLightAs<PointLight>());
  EXPECT_FALSE(node.GetLightAs<DirectionalLight>());
}

//! Edits lights, and says for each edit how often it was noted.
class SceneNodeLightEditTest : public SceneNodeLightTest {
protected:
  //! Another value is noted once, and the same one again is not.
  template <typename Set, typename Value>
  auto ExpectNoted(const Set& set, const Value& value) -> void
  {
    EXPECT_EQ(TimesNoted([&] -> bool { return set(value); }, true), 1U);
    EXPECT_EQ(TimesNoted([&] -> bool { return set(value); }, true), 0U);
  }

  template <typename Set, typename Value>
  auto ExpectRefused(const Set& set, const Value& value) -> void
  {
    EXPECT_EQ(TimesNoted([&] -> bool { return set(value); }, false), 0U);
  }

  template <typename Edit>
  auto TimesNoted(const Edit& edit, const bool accepted) -> std::uint64_t
  {
    scene_->Update();
    scene_->SyncObservers();
    const auto before
      = scene_->GetMutationDispatchCounters().light_records_coalesced_in;
    EXPECT_EQ(edit(), accepted);
    scene_->SyncObservers();
    return scene_->GetMutationDispatchCounters().light_records_coalesced_in
      - before;
  }

  //! What all kinds of light have.
  template <typename T> auto ExpectCommonNoted(T light) -> void
  {
    using oxygen::Vec3;
    using oxygen::scene::LightMobility;
    using oxygen::scene::ShadowSettings;
    constexpr auto kNoNumber = std::numeric_limits<float>::quiet_NaN();

    ExpectNoted(
      [&](const bool on) -> bool { return light.SetAffectsWorld(on); }, false);
    const auto color
      = [&](const Vec3& rgb) -> bool { return light.SetColor(rgb); };
    ExpectNoted(color, Vec3 { 1.0F, 0.6F, 0.2F });
    ExpectRefused(color, Vec3 { -1.0F, 0.0F, 0.0F });
    // Only one kind of mobility is supported, and a light has it already.
    EXPECT_EQ(
      TimesNoted(
        [&] -> bool { return light.SetMobility(LightMobility::kRealtime); },
        true),
      0U);
    ExpectRefused(
      [&](const LightMobility mobility) -> bool {
        return light.SetMobility(mobility);
      },
      LightMobility::kBaked);
    ExpectNoted(
      [&](const bool on) -> bool { return light.SetCastsShadows(on); }, true);
    const auto shadow = [&](const ShadowSettings& settings) -> bool {
      return light.SetShadow(settings);
    };
    ExpectNoted(shadow, ShadowSettings { .bias = 0.25F });
    ExpectRefused(shadow, ShadowSettings { .bias = kNoNumber });
    const auto exposure = [&](const float stops) -> bool {
      return light.SetExposureCompensationEv(stops);
    };
    ExpectNoted(exposure, 1.0F);
    ExpectRefused(exposure, kNoNumber);
  }

  //! What a point and a spot light have.
  template <typename T> auto ExpectLocalNoted(T light) -> void
  {
    ExpectCommonNoted(light);
    const auto range
      = [&](const float value) -> bool { return light.SetRange(value); };
    ExpectNoted(range, 5.0F);
    ExpectRefused(range, -1.0F);
    const auto radius
      = [&](const float value) -> bool { return light.SetSourceRadius(value); };
    ExpectNoted(radius, 0.5F);
    ExpectRefused(radius, -1.0F);
    const auto flux = [&](const float value) -> bool {
      return light.SetLuminousFluxLm(value);
    };
    ExpectNoted(flux, 50.0F);
    ExpectRefused(flux, -1.0F);
  }
};

NOLINT_TEST_F(SceneNodeLightEditTest, EachDifferenceOfAPointLightIsNoted)
{
  auto node = scene_->CreateNode("Bulb");
  ASSERT_TRUE(node.GetLight<PointLight>().Attach());
  ExpectLocalNoted(node.GetLight<PointLight>());
}

NOLINT_TEST_F(SceneNodeLightEditTest, EachDifferenceOfASpotLightIsNoted)
{
  auto node = scene_->CreateNode("Street lamp");
  auto lamp = node.GetLight<SpotLight>();
  ASSERT_TRUE(lamp.Attach());
  ExpectLocalNoted(lamp);
  const auto cone = [&](const oxygen::Vec2& angles) -> bool {
    return lamp.SetConeAnglesRadians(angles.x, angles.y);
  };
  ExpectNoted(cone, oxygen::Vec2 { 0.8F, 0.9F });
  ExpectRefused(cone, oxygen::Vec2 { 0.9F, 0.8F });
}

NOLINT_TEST_F(SceneNodeLightEditTest, EachDifferenceOfADirectionalLightIsNoted)
{
  using oxygen::Vec3;
  using oxygen::scene::AtmosphereLightSlot;
  using oxygen::scene::CascadedShadowSettings;

  auto moon = scene_->CreateNode("Moon");
  ASSERT_TRUE(moon.GetLight<DirectionalLight>().Attach(
    { .atmosphere_light_slot = AtmosphereLightSlot::kSecondary }));
  auto node = scene_->CreateNode("Sun");
  auto sun = node.GetLight<DirectionalLight>();
  ASSERT_TRUE(sun.Attach());
  ExpectCommonNoted(sun);

  const auto lux
    = [&](const float value) -> bool { return sun.SetIntensityLux(value); };
  ExpectNoted(lux, 42.0F);
  ExpectRefused(lux, -1.0F);
  const auto angle = [&](const float value) -> bool {
    return sun.SetAngularSizeRadians(value);
  };
  ExpectNoted(angle, 0.01F);
  ExpectRefused(angle, -1.0F);
  const auto slot = [&](const AtmosphereLightSlot value) -> bool {
    return sun.SetAtmosphereLightSlot(value);
  };
  ExpectNoted(slot, AtmosphereLightSlot::kPrimary);
  ExpectRefused(slot, AtmosphereLightSlot::kSecondary);
  ExpectNoted(
    [&](const bool on) -> bool {
      return sun.SetUsePerPixelAtmosphereTransmittance(on);
    },
    true);
  const auto scale = [&](const Vec3& rgb) -> bool {
    return sun.SetAtmosphereDiskLuminanceScale(rgb);
  };
  ExpectNoted(scale, Vec3 { 1.0F, 0.9F, 0.8F });
  ExpectRefused(scale, Vec3 { -1.0F, 0.0F, 0.0F });
  const auto cascades = [&](const CascadedShadowSettings& settings) -> bool {
    return sun.SetCascadedShadows(settings);
  };
  ExpectNoted(cascades, CascadedShadowSettings { .cascade_count = 2U });
  ExpectRefused(cascades, CascadedShadowSettings { .cascade_count = 9U });
}

//! A light that comes, is exchanged and goes is noted each time.
NOLINT_TEST_F(SceneNodeLightEditTest, LightThatComesOrGoesIsNoted)
{
  auto node = scene_->CreateNode("Street lamp");
  const auto lamp = SpotLightSettings { .range = 7.0F };
  const auto replace = [&](const SpotLightSettings& settings) -> bool {
    return node.GetLight<SpotLight>().Replace(settings);
  };
  const auto set = [&](const SpotLightSettings& settings) -> bool {
    return node.GetLight<SpotLight>().Set(settings);
  };
  const auto attach_bulb
    = [&] -> bool { return node.GetLight<PointLight>().Attach(); };
  const auto detach = [&] -> bool { return node.DetachLight(); };

  EXPECT_EQ(TimesNoted(attach_bulb, true), 1U);
  EXPECT_EQ(TimesNoted(attach_bulb, false), 0U);
  ExpectNoted(replace, lamp);
  ExpectNoted(set, SpotLightSettings { .range = 8.0F });
  ExpectRefused(replace, SpotLightSettings { .range = -1.0F });
  ExpectRefused(set, SpotLightSettings { .range = -1.0F });
  EXPECT_EQ(TimesNoted(detach, true), 1U);
  EXPECT_EQ(TimesNoted(detach, false), 0U);
}

//! Who asks why gets the answer, and nothing has changed.
NOLINT_TEST_F(SceneNodeLightTest, RefusedValueSaysWhy)
{
  auto node = scene_->CreateNode("Street lamp");
  oxygen::scene::EditError error;

  EXPECT_FALSE(node.GetLight<PointLight>().SetRange(5.0F, &error));
  EXPECT_EQ(error.field, "node");

  ASSERT_TRUE(node.GetLight<PointLight>().Attach({ .range = 5.0F }, &error));
  EXPECT_TRUE(error.field.empty());
  EXPECT_FALSE(node.GetLight<PointLight>().SetRange(-1.0F, &error));
  EXPECT_EQ(error.field, "range");
  EXPECT_EQ(Present(node.GetLightAs<PointLight>()).get().GetRange(), 5.0F);

  EXPECT_FALSE(node.GetLight<SpotLight>().Attach({}, &error));
  EXPECT_EQ(error.field, "type");
}

} // namespace
