//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <string>

#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>

#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Light/LightValidation.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/test/SceneTest.h>
#include <Oxygen/Testing/GTest.h>

namespace {
using oxygen::scene::AtmosphereLightSlot;
using oxygen::scene::DirectionalLight;
using oxygen::scene::DirectionalLightSettings;
using oxygen::scene::EditError;
using oxygen::scene::Scene;
using oxygen::scene::SceneNode;
using oxygen::scene::SceneNodeFlags;
using oxygen::scene::testing::Present;

class DirectionalLightResolverTest : public ::testing::Test {
protected:
  void SetUp() override
  {
    scene_ = std::make_shared<Scene>("Directional lights");
  }
  void Flush()
  {
    scene_->Update();
    scene_->SyncObservers();
  }
  auto Add(const std::string& name,
    AtmosphereLightSlot slot = AtmosphereLightSlot::kNone) -> SceneNode
  {
    auto node = scene_->CreateNode(name);
    auto light = DirectionalLightSettings {};
    light.atmosphere_light_slot = slot;
    EXPECT_TRUE(node.GetLight<DirectionalLight>().Attach(light));
    Flush();
    return node;
  }
  std::shared_ptr<Scene> scene_;
};

NOLINT_TEST_F(DirectionalLightResolverTest, EmptySceneHasNoAtmosphericSources)
{
  const auto& resolver = scene_->GetDirectionalLightResolver();
  EXPECT_TRUE(resolver.ResolveDirectionalLights().empty());
  EXPECT_FALSE(resolver.ResolvePrimarySun());
  EXPECT_FALSE(resolver.ResolveSecondarySun());
}

NOLINT_TEST_F(
  DirectionalLightResolverTest, UnassignedLightsNeverBecomeAnImplicitSun)
{
  Add("Sun");
  Add("Moon");
  Add("Fill");
  const auto& resolver = scene_->GetDirectionalLightResolver();
  EXPECT_EQ(resolver.ResolveDirectionalLights().size(), 3U);
  EXPECT_FALSE(resolver.ResolvePrimarySun());
  EXPECT_FALSE(resolver.ResolveSecondarySun());
}

NOLINT_TEST_F(
  DirectionalLightResolverTest, SecondaryRetainsItsSlotWithoutPrimary)
{
  const auto secondary = Add("Secondary", AtmosphereLightSlot::kSecondary);
  Add("Unassigned");
  const auto& resolver = scene_->GetDirectionalLightResolver();
  EXPECT_FALSE(resolver.ResolvePrimarySun());
  EXPECT_EQ(Present(resolver.ResolveSecondarySun()).NodeHandle(),
    secondary.GetHandle());
}

NOLINT_TEST_F(DirectionalLightResolverTest,
  BothAssignmentsRemainIndependentOfCollectionOrder)
{
  const auto secondary = Add("Secondary", AtmosphereLightSlot::kSecondary);
  Add("Fill");
  const auto primary = Add("Primary", AtmosphereLightSlot::kPrimary);
  const auto& slots
    = scene_->GetDirectionalLightResolver().ResolveAtmosphereLights();
  EXPECT_EQ(Present(slots.slots[0]).NodeHandle(), primary.GetHandle());
  EXPECT_EQ(Present(slots.slots[1]).NodeHandle(), secondary.GetHandle());
  EXPECT_EQ(slots.conflict_count, 0U);
}

NOLINT_TEST_F(
  DirectionalLightResolverTest, HiddenInactiveOwnerStillReservesItsSlot)
{
  auto owner = Add("Stored primary", AtmosphereLightSlot::kPrimary);
  owner.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false);
  ASSERT_TRUE(owner.GetLight<DirectionalLight>().SetAffectsWorld(false));
  Flush();
  EXPECT_FALSE(scene_->GetDirectionalLightResolver().ResolvePrimarySun());
  auto other = Add("Candidate");
  EditError error;
  auto candidate
    = Present(other.GetLightAs<DirectionalLight>()).get().GetSettings();
  candidate.intensity_lux = 123.0F;
  candidate.atmosphere_light_slot = AtmosphereLightSlot::kPrimary;
  EXPECT_FALSE(other.GetLight<DirectionalLight>().Set(candidate, &error));
  EXPECT_EQ(error.conflicting_node, owner.GetHandle());
  EXPECT_NE(error.message.find("Stored primary"), std::string::npos);
  const auto light = Present(other.GetLightAs<DirectionalLight>());
  EXPECT_EQ(light.get().GetIntensityLux(), 100000.0F);
  EXPECT_EQ(light.get().GetAtmosphereLightSlot(), AtmosphereLightSlot::kNone);
}

NOLINT_TEST_F(
  DirectionalLightResolverTest, VisibilityOnlyEditsInvalidateResolvedSources)
{
  auto primary = Add("Primary", AtmosphereLightSlot::kPrimary);
  auto& resolver = scene_->GetDirectionalLightResolver();
  ASSERT_TRUE(resolver.ResolvePrimarySun());
  primary.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false);
  Flush();
  EXPECT_FALSE(resolver.ResolvePrimarySun());
  primary.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, true);
  Flush();
  EXPECT_TRUE(resolver.ResolvePrimarySun());
}

NOLINT_TEST_F(
  DirectionalLightResolverTest, LocallyShownChildSurvivesHiddenParent)
{
  auto parent = scene_->CreateNode("Hidden parent");
  parent.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false);
  auto child = Present(scene_->CreateChildNode(parent, "Shown light"));
  child.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, true);
  auto light = DirectionalLightSettings {};
  light.atmosphere_light_slot = AtmosphereLightSlot::kPrimary;
  ASSERT_TRUE(child.GetLight<DirectionalLight>().Attach(light));
  Flush();
  const auto source = scene_->GetDirectionalLightResolver().ResolvePrimarySun();
  EXPECT_EQ(Present(source).NodeHandle(), child.GetHandle());
}

NOLINT_TEST_F(
  DirectionalLightResolverTest, AcceptedEditNotifiesAndDetachReleasesAssignment)
{
  auto primary = Add("Primary", AtmosphereLightSlot::kPrimary);
  auto light
    = Present(primary.GetLightAs<DirectionalLight>()).get().GetSettings();
  light.atmosphere_light_slot = AtmosphereLightSlot::kSecondary;
  light.common.exposure_compensation_ev = 1.0F;
  ASSERT_TRUE(primary.GetLight<DirectionalLight>().Set(light));
  Flush();
  auto& resolver = scene_->GetDirectionalLightResolver();
  EXPECT_FALSE(resolver.ResolvePrimarySun());
  EXPECT_EQ(Present(resolver.ResolveSecondarySun())
              .Light()
              .Common()
              .exposure_compensation_ev,
    1.0F);
  ASSERT_TRUE(primary.DetachLight());
  Add("Replacement", AtmosphereLightSlot::kSecondary);
  EXPECT_TRUE(resolver.ResolveSecondarySun());
}

//! The sun turns with its parents, whichever way it came to follow them.
NOLINT_TEST_F(DirectionalLightResolverTest, SunTurnsWhenItGetsAnotherParent)
{
  auto sun = Add("Sun", AtmosphereLightSlot::kPrimary);
  auto crane = scene_->CreateNode("Turned crane");
  const auto turn
    = glm::angleAxis(glm::radians(90.0F), glm::vec3 { 1.0F, 0.0F, 0.0F });
  ASSERT_TRUE(crane.GetTransform().SetLocalRotation(turn));
  Flush();
  const auto& resolver = scene_->GetDirectionalLightResolver();
  const auto direction = [&resolver] -> glm::vec3 {
    return Present(resolver.ResolvePrimarySun()).EmittedRayDirectionWs();
  };
  const auto before = direction();
  const auto turned = turn * before;
  ASSERT_LT(glm::dot(before, turned), 0.5F);

  ASSERT_TRUE(scene_->ReparentNode(sun, crane, false));
  Flush();
  EXPECT_NEAR(glm::dot(direction(), turned), 1.0F, 1.0e-5F);

  sun.GetFlags().SetLocalValue(SceneNodeFlags::kIgnoreParentTransform, true);
  scene_->Update();
  scene_->SyncObservers();
  EXPECT_NEAR(glm::dot(direction(), before), 1.0F, 1.0e-5F);

  sun.GetFlags().SetLocalValue(SceneNodeFlags::kIgnoreParentTransform, false);
  Flush();
  EXPECT_NEAR(glm::dot(direction(), turned), 1.0F, 1.0e-5F);

  ASSERT_TRUE(scene_->MakeNodeRoot(sun, false));
  Flush();
  EXPECT_NEAR(glm::dot(direction(), before), 1.0F, 1.0e-5F);
}
} // namespace
