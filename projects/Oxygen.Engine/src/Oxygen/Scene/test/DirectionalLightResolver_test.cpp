//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <string>
#include <utility>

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
using oxygen::scene::LightValidationError;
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
    auto light = std::make_unique<DirectionalLight>();
    light->SetAtmosphereLightSlot(slot);
    EXPECT_TRUE(node.AttachLight(std::move(light)));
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
  ASSERT_TRUE(owner.EditLight<DirectionalLight>(
    [](auto& light) { light.Common().affects_world = false; }));
  Flush();
  EXPECT_FALSE(scene_->GetDirectionalLightResolver().ResolvePrimarySun());
  auto other = Add("Candidate");
  LightValidationError error;
  EXPECT_FALSE(other.EditLight<DirectionalLight>(
    [](auto& light) {
      light.SetIntensityLux(123.0F);
      light.SetAtmosphereLightSlot(AtmosphereLightSlot::kPrimary);
    },
    &error));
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
  auto light = std::make_unique<DirectionalLight>();
  light->SetAtmosphereLightSlot(AtmosphereLightSlot::kPrimary);
  ASSERT_TRUE(child.AttachLight(std::move(light)));
  Flush();
  const auto source = scene_->GetDirectionalLightResolver().ResolvePrimarySun();
  EXPECT_EQ(Present(source).NodeHandle(), child.GetHandle());
}

NOLINT_TEST_F(
  DirectionalLightResolverTest, AcceptedEditNotifiesAndDetachReleasesAssignment)
{
  auto primary = Add("Primary", AtmosphereLightSlot::kPrimary);
  ASSERT_TRUE(primary.EditLight<DirectionalLight>([](auto& light) {
    light.SetAtmosphereLightSlot(AtmosphereLightSlot::kSecondary);
    light.Common().exposure_compensation_ev = 1.0F;
  }));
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
} // namespace
